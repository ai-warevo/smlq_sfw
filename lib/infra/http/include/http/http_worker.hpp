/** @file http_worker.hpp HttpWorker: the threads a blocking call runs on, resuming the coroutine on the pool */

#ifndef INFRA_HTTP_HTTP_WORKER_HPP
#define INFRA_HTTP_HTTP_WORKER_HPP

/* The threads a blocking HTTP call runs on. aw::tpl's pool runs the channel, the bus and every handler; a curl
   that waits 45 seconds on one of its workers would hold a coroutine's thread hostage. So the worker owns
   `size` threads, hands each call to one of them, and resumes the awaiting coroutine on the pool when the call
   returns. `size` is the calling client's concurrency cap — the LLM's two replies
   (docs/LLM.md § Deadlines and retries), the transcriber's one note — and a call beyond it waits its turn.

   The worker is joined by stop() (and by its destructor): a request still running at shutdown finishes first,
   bounded by the transport's own total timeout, so no thread outlives the client that made it. A call that arrives
   after the stop is refused with an error instead of being queued for a thread that will never read it. */

#include <aw/tpl/threading/detail/pool_scheduling.hpp>

#include <condition_variable>
#include <coroutine>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::infra::http {

class HttpWorker {
public:
    explicit HttpWorker(std::size_t size) {
        if (size == 0) throw std::invalid_argument("HttpWorker: size must be positive");
        threads_.reserve(size);
        for (std::size_t i = 0; i < size; ++i)
            threads_.emplace_back([this] { loop(); });
    }

    HttpWorker(const HttpWorker&) = delete;
    HttpWorker& operator=(const HttpWorker&) = delete;

    ~HttpWorker() { stop(); }

    /* Idempotent, and the destructor is its second caller. Work already accepted still runs — a queued job is a
       coroutine someone is awaiting — but a call that arrives afterwards is refused instead of joining a queue no
       thread will read again. */
    void stop() {
        {
            std::scoped_lock lock(mutex_);
            stopping_ = true;
        }
        ready_.notify_all();
        for (auto& thread : threads_) {
            if (thread.joinable()) thread.join();
        }
    }

    /* `co_await worker.run(fn)`: `fn` runs on a worker thread, the coroutine resumes on the aw::tpl pool with
       `fn`'s value or rethrows what `fn` threw. The coroutine frame holds the awaiter, so `fn` lives as long as
       the suspension. */
    template <typename Func>
        requires std::invocable<Func>
    [[nodiscard]] auto run(Func fn) {
        return Awaiter<Func>{*this, std::move(fn)};
    }

private:
    template <typename Func>
    struct State {
        explicit State(Func fn)
            : work(std::move(fn)) {}
        Func work;
        std::invoke_result_t<Func> result{};
        std::exception_ptr error;
    };

    struct Job {
        std::function<void()> run;
        std::coroutine_handle<> resume;
    };

    template <typename Func>
    struct Awaiter {
        using Result = std::invoke_result_t<Func>;

        Awaiter(HttpWorker& worker, Func fn)
            : worker_(worker),
              state_(std::make_shared<State<Func>>(std::move(fn))) {}

        [[nodiscard]] bool await_ready() const noexcept { return false; }

        void await_suspend(std::coroutine_handle<> continuation) {
            /* The job holds its own reference; whether the coroutine is destroyed while suspended (cancellation)
               or not, the state lives until the thread is done with it. The thread writes `result`/`error` and
               only then schedules the resume, so the awaiting coroutine never sees a half-written state. */
            Job job{[state = state_]() {
                        try {
                            state->result = std::move(state->work)();
                        } catch (...) {
                            state->error = std::current_exception();
                        }
                    },
                    continuation};
            if (!worker_.push(std::move(job))) {
                /* stop() has been called, so this call will never run: fail it here, on the pool, rather than leave
                   the coroutine suspended on a queue no thread reads again. */
                state_->error = std::make_exception_ptr(std::runtime_error("HttpWorker: the worker has stopped"));
                aw::tpl::threading::detail::schedule_on_pool(continuation);
            }
        }

        Result await_resume() {
            if (state_->error) std::rethrow_exception(state_->error);
            return std::move(state_->result);
        }

        HttpWorker& worker_;
        std::shared_ptr<State<Func>> state_;
    };

    /* Returns false once stop() began: the job would otherwise wait in a queue no thread reads again. Accepted
       work is never refused. */
    [[nodiscard]] bool push(Job job) {
        std::scoped_lock lock(mutex_);
        if (stopping_) return false;
        queue_.push_back(std::move(job));
        /* Signalled under the lock on purpose: the waiter's happens-before edge is this mutex's release, so a
           wake sent after the unlock is an access ThreadSanitizer cannot order against the destructor's
           condition_variable destruction — reported as a race whenever the coroutine resumes on another pool
           thread than the one that pushed it, which is exactly what a loaded runner does. */
        ready_.notify_one();
        return true;
    }

    void loop() {
        while (true) {
            Job job;
            {
                std::unique_lock lock(mutex_);
                ready_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
                if (queue_.empty()) return; /* stopping, and nothing left to run */
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            job.run();
            /* From a non-pool thread this lands on the global pool: where the channel and handlers run. */
            aw::tpl::threading::detail::schedule_on_pool(job.resume);
        }
    }

    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Job> queue_;
    bool stopping_ = false;
};

} // namespace aw::smlq_sfw::infra::http

#endif // INFRA_HTTP_HTTP_WORKER_HPP
