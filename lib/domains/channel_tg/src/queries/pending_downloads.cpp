/** @file pending_downloads.cpp The download slot table: register before the download is asked for, answer once from
    the update that completes it, expire on the deadline, fail on stop */

#include "queries/pending_downloads.hpp"

#include <aw/tpl/threading/detail/pool_scheduling.hpp>

#include <fmt/core.h>

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::channel_tg {

namespace {

namespace tasks_detail = aw::tpl::threading::detail;

} // namespace

PendingDownloads::Wait::State::State(core::FileId download_file_id, core::TraceId download_trace,
                                     std::chrono::steady_clock::time_point download_deadline)
    : file_id(download_file_id),
      trace_id(std::move(download_trace)),
      deadline(download_deadline) {}

PendingDownloads::Wait PendingDownloads::open(core::FileId file_id, core::TraceId trace_id,
                                              std::chrono::steady_clock::time_point deadline) {
    std::shared_ptr<State> state;
    {
        std::scoped_lock lock(mutex_);
        state = std::make_shared<State>(file_id, std::move(trace_id), deadline);
        /* Registered before the request goes out, so a completion that beats the suspension is stored, not lost. */
        slots_[file_id].push_back(state);
    }
    return Wait{std::move(state)};
}

bool PendingDownloads::Wait::await_suspend(std::coroutine_handle<> waiting) {
    std::scoped_lock lock(state_->mutex);
    if (state_->answered) return false;
    state_->waiting = waiting;
    return true;
}

PendingDownloads::Answer PendingDownloads::Wait::await_resume() {
    std::scoped_lock lock(state_->mutex);
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — set with `answered` in answer_with, under this mutex
    return std::move(*state_->answer);
}

std::vector<std::shared_ptr<PendingDownloads::State>> PendingDownloads::take(core::FileId file_id, bool started_only) {
    std::vector<std::shared_ptr<State>> taken;
    std::scoped_lock lock(mutex_);
    const auto it = slots_.find(file_id);
    if (it == slots_.end()) return taken;
    auto& waiting = it->second;
    for (auto slot = waiting.begin(); slot != waiting.end();) {
        if (started_only && !(*slot)->started) {
            ++slot;
            continue;
        }
        taken.push_back(std::move(*slot));
        slot = waiting.erase(slot);
    }
    if (waiting.empty()) slots_.erase(it);
    return taken;
}

void PendingDownloads::on_file(core::FileId file_id, bool active, bool completed, const std::string& path) {
    /* The one answer: TDLib wrote the file and says where. A completion without a path is not one: the path is what the
       caller reads, so the slot waits for the description that has it. */
    if (completed && !path.empty()) {
        for (const auto& state : take(file_id, /*started_only=*/false))
            answer_with(*state, std::string{path});
        return;
    }
    if (active) {
        std::scoped_lock lock(mutex_);
        if (const auto it = slots_.find(file_id); it != slots_.end()) {
            for (const auto& state : it->second)
                state->started = true;
        }
        return;
    }
    /* Stopped without finishing. Only a slot that saw the download running can read that as its own failure: an update
       about a file nobody is downloading yet describes TDLib's cache, not this request. */
    for (const auto& state : take(file_id, /*started_only=*/true)) {
        answer_with(*state, std::unexpected(core::Error{core::ErrorCode::media_download_fail,
                                                        "the download of the file ended without it"}));
    }
}

void PendingDownloads::drop(const Wait& wait) {
    std::scoped_lock lock(mutex_);
    const auto it = slots_.find(wait.state_->file_id);
    if (it == slots_.end()) return;
    auto& waiting = it->second;
    std::erase(waiting, wait.state_);
    if (waiting.empty()) slots_.erase(it);
}

void PendingDownloads::expire(std::chrono::steady_clock::time_point now) {
    std::vector<std::shared_ptr<State>> expired;
    {
        std::scoped_lock lock(mutex_);
        for (auto it = slots_.begin(); it != slots_.end();) {
            auto& waiting = it->second;
            for (auto slot = waiting.begin(); slot != waiting.end();) {
                if ((*slot)->deadline > now) {
                    ++slot;
                    continue;
                }
                expired.push_back(std::move(*slot));
                slot = waiting.erase(slot);
            }
            if (waiting.empty()) {
                it = slots_.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const auto& state : expired) {
        answer_with(*state, std::unexpected(core::Error{
                                core::ErrorCode::media_download_fail,
                                fmt::format("the download of file_id={} was not completed before its deadline",
                                            state->file_id)}));
    }
}

void PendingDownloads::fail_all(core::ErrorCode code, std::string_view reason) {
    std::vector<std::shared_ptr<State>> waiting;
    {
        std::scoped_lock lock(mutex_);
        for (const auto& entry : slots_) {
            waiting.insert(waiting.end(), entry.second.begin(), entry.second.end());
        }
        slots_.clear();
    }
    for (const auto& state : waiting) {
        answer_with(*state, std::unexpected(
                                core::Error{code, fmt::format("download of file_id={} — {}", state->file_id, reason)}));
    }
}

void PendingDownloads::answer_with(State& state, Answer answer) {
    /* Stamped here, so every failure the coroutine reads names the turn that asked even when the update was refused far
       from it. */
    if (!answer && answer.error().trace_id.empty()) answer.error().trace_id = state.trace_id;

    std::coroutine_handle<> waiting;
    {
        std::scoped_lock lock(state.mutex);
        if (state.answered) return;
        state.answered = true;
        state.answer.emplace(std::move(answer));
        waiting = state.waiting;
    }
    /* A null handle means the coroutine has not suspended yet: it reads the answer in await_resume instead. From the
       receive thread this lands on the pool, where the coroutine runs — never on the receive thread itself. */
    if (waiting) tasks_detail::schedule_on_pool(waiting);
}

} // namespace aw::smlq_sfw::channel_tg
