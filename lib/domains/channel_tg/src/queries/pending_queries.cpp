/** @file pending_queries.cpp The slot table: register before send, answer once, expire on the deadline, fail on stop */

#include "queries/pending_queries.hpp"

#include <aw/tpl/threading/detail/pool_scheduling.hpp>

#include <fmt/core.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::channel_tg {

namespace {

namespace tasks_detail = aw::tpl::threading::detail;

} // namespace

PendingQueries::Wait::State::State(std::uint64_t slot_id, RequestKind request_kind, core::TraceId request_trace,
                                   std::chrono::steady_clock::time_point request_deadline)
    : slot(slot_id),
      kind(request_kind),
      trace_id(std::move(request_trace)),
      deadline(request_deadline) {}

PendingQueries::Wait PendingQueries::open(RequestKind kind, core::TraceId trace_id,
                                          std::chrono::steady_clock::time_point deadline) {
    std::shared_ptr<State> state;
    {
        std::scoped_lock lock(mutex_);
        state = std::make_shared<State>(next_slot_++, kind, std::move(trace_id), deadline);
        /* Registered before it is returned, so the send that follows can name a slot the receive thread already
           knows: an answer that beats the suspension is stored, not lost. */
        slots_.emplace(state->slot, state);
    }
    return Wait{std::move(state)};
}

bool PendingQueries::Wait::await_suspend(std::coroutine_handle<> waiting) {
    std::scoped_lock lock(state_->mutex);
    if (state_->answered) return false;
    state_->waiting = waiting;
    return true;
}

PendingQueries::Answer PendingQueries::Wait::await_resume() {
    std::scoped_lock lock(state_->mutex);
    /* answered is set together with the answer, under this lock: a coroutine only ever resumes after answer_with
       stored one. */
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — set with `answered` in answer_with, under this mutex
    return std::move(*state_->answer);
}

void PendingQueries::settle(std::uint64_t slot, Answer answer) {
    std::shared_ptr<State> state;
    {
        std::scoped_lock lock(mutex_);
        const auto it = slots_.find(slot);
        if (it == slots_.end()) return;
        state = std::move(it->second);
        slots_.erase(it);
    }
    answer_with(*state, std::move(answer));
}

void PendingQueries::drop(std::uint64_t slot) {
    std::scoped_lock lock(mutex_);
    slots_.erase(slot);
}

void PendingQueries::expire(std::chrono::steady_clock::time_point now) {
    std::vector<std::shared_ptr<State>> expired;
    {
        std::scoped_lock lock(mutex_);
        for (auto it = slots_.begin(); it != slots_.end();) {
            if (it->second->deadline > now) {
                ++it;
                continue;
            }
            expired.push_back(std::move(it->second));
            it = slots_.erase(it);
        }
    }
    for (const auto& state : expired) {
        answer_with(*state, std::unexpected(core::Error{
                                core::ErrorCode::channel_query_fail,
                                fmt::format("{} was not answered before its deadline", request_name(state->kind))}));
    }
}

void PendingQueries::fail_all(core::ErrorCode code, std::string_view reason) {
    std::vector<std::shared_ptr<State>> waiting;
    {
        std::scoped_lock lock(mutex_);
        waiting.reserve(slots_.size());
        for (const auto& [slot, state] : slots_)
            waiting.push_back(state);
        slots_.clear();
    }
    for (const auto& state : waiting) {
        answer_with(*state,
                    std::unexpected(core::Error{code, fmt::format("{} — {}", request_name(state->kind), reason)}));
    }
}

void PendingQueries::answer_with(State& state, Answer answer) {
    /* Stamped here, so every failure the coroutine reads names the turn that asked even when the answer was refused
       far from it. */
    if (!answer && answer.error().trace_id.empty()) answer.error().trace_id = state.trace_id;

    std::coroutine_handle<> waiting;
    {
        std::scoped_lock lock(state.mutex);
        if (state.answered) return;
        state.answered = true;
        state.answer.emplace(std::move(answer));
        waiting = state.waiting;
    }
    /* A null handle means the coroutine has not suspended yet: it reads the answer in await_resume instead, which is
       why the send goes out only after the slot exists. From the receive thread this lands on the pool, where the
       turn runs — never on the receive thread a coroutine must not continue on. */
    if (waiting) tasks_detail::schedule_on_pool(waiting);
}

} // namespace aw::smlq_sfw::channel_tg
