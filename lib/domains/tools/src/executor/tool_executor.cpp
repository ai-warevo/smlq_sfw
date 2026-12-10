/** @file tool_executor.cpp ToolExecutor — registration, the catalog read, and one call's bounded execution; the
    domain's factory */

#include "executor/tool_executor.hpp"

#include "validate/arguments.hpp"

#include "telemetry/logger.hpp"
#include "tools/tool_executor.hpp"

#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/when_any.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::tools {

namespace {

namespace tasks = aw::tpl::threading::tasks;
namespace threading = aw::tpl::threading;

/* How much of a result the model is shown. The cap sits on the one execution path rather than in each provider, so a
   tool added later inherits it and no provider has to know the number. */
constexpr std::size_t kMaxResultBytes = std::size_t{8} * 1024;

bool is_continuation(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U;
}

/* The result cut to the cap at a code point boundary: the model reads a shorter answer rather than a broken string,
   the same rule the prompt builder's cuts follow. */
std::string_view capped(std::string_view content) {
    if (content.size() <= kMaxResultBytes) return content;
    std::size_t cut = kMaxResultBytes;
    while (cut > 0 && is_continuation(content.at(cut)))
        --cut;
    return content.substr(0, cut);
}

/* The caller's cancellation and the call's deadline as one signal for the provider, dropped when the call ends: the
   turn's token lives as long as the run, so one callback per call would accumulate. */
class DeadlineLink {
public:
    DeadlineLink(threading::CancellationToken cancel, std::shared_ptr<threading::CancellationTokenSource> deadline)
        : cancel_(std::move(cancel)),
          deadline_(std::move(deadline)),
          registration_(cancel_.register_callback([deadline = deadline_] { deadline->cancel(); })) {}
    ~DeadlineLink() {
        if (registration_ != 0) std::ignore = cancel_.unregister_callback(registration_);
    }
    DeadlineLink(const DeadlineLink&) = delete;
    DeadlineLink& operator=(const DeadlineLink&) = delete;
    DeadlineLink(DeadlineLink&&) = delete;
    DeadlineLink& operator=(DeadlineLink&&) = delete;

private:
    threading::CancellationToken cancel_;
    std::shared_ptr<threading::CancellationTokenSource> deadline_;
    std::uint64_t registration_{0};
};

/* The wait the provider is raced against: sleeping on the call's own token ends it at the deadline and at the caller's
   cancellation alike, and the executor reads which of the two it was from the tokens afterwards. A cancelled sleep
   completes this task with an exception, which is still a completion: the race only compares identity, so nothing
   reads the failure and neither token's reason is lost. */
tasks::Task<void> deadline_wait(std::chrono::milliseconds timeout, threading::CancellationToken token) {
    co_await tasks::async_sleep(timeout, token);
    co_return;
}

/* One failed call, and its one log line: the trace, the tool and the code — never the arguments or the result. */
std::expected<core::ToolResult, core::Error> refuse(core::Error error, std::string_view tool) {
    tel::Error("tools: call failed trace_id={} tool={} code={}: {}", error.trace_id, tool, error.code_name(),
               error.message);
    return std::unexpected(std::move(error));
}

} // namespace

ToolExecutor::ToolExecutor(std::shared_ptr<core::ITelemetry> telemetry)
    : telemetry_(std::move(telemetry)) {}

void ToolExecutor::add_provider(std::unique_ptr<IToolProvider> provider) {
    registry_.add(providers_.size(), provider->specs());
    providers_.push_back(std::move(provider));
}

core::ToolCatalog ToolExecutor::list_tools(core::TraceId) const {
    return registry_.catalog();
}

tasks::Task<std::expected<core::ToolResult, core::Error>> ToolExecutor::execute(core::ToolInvocation invocation,
                                                                                threading::CancellationToken cancel) {
    const auto trace = invocation.trace_id;
    const auto tool = invocation.call.name;
    /* Read before the invocation moves into the provider: the executor stamps the id its answer must carry back. */
    const auto call_id = invocation.call.id;
    const auto timeout = invocation.timeout;

    const auto owner = registry_.owner_of(tool);
    if (!owner) {
        co_return refuse(core::Error{core::ErrorCode::tool_unknown, "no such tool is registered", trace}, tool);
    }
    auto arguments = parse_arguments(trace, invocation.call.arguments_json);
    if (!arguments) {
        co_return refuse(std::move(arguments.error()), tool);
    }

    auto deadline = std::make_shared<threading::CancellationTokenSource>(timeout);
    const DeadlineLink link{cancel, deadline};
    auto work = providers_.at(*owner)->execute(std::move(invocation), std::move(*arguments), deadline->token());
    auto waited = deadline_wait(timeout, deadline->token());
    /* ponytail: a hung provider outlives its call — a timer-only token cancelling the loser is the thorough form. */
    const auto finished = co_await tasks::when_any(work, waited);
    if (finished == waited) {
        /* The timer ended the wait first. A cancelled turn is not a slow tool: the code says which one happened, and
           the loop drops either instead of showing it to a model that is no longer there. */
        if (cancel.is_cancellation_requested()) {
            co_return refuse(core::Error{core::ErrorCode::tool_unavailable, "the turn was cancelled", trace}, tool);
        }
        co_return refuse(core::Error{core::ErrorCode::tool_timeout, "the tool did not answer in time", trace}, tool);
    }
    /* The provider answered, so the timer has nothing left to wait for. Its state is read first: cancelling the
       shared deadline is also how the pending sleep is dropped, and a token cancelled here reads "expired" afterwards. */
    const auto deadline_fired = deadline->token().is_cancellation_requested();
    deadline->cancel();
    std::expected<core::ToolResult, core::Error> answered =
        std::unexpected(core::Error{core::ErrorCode::tool_unavailable, "the tool could not run", trace});
    try {
        answered = co_await work;
    } catch (...) {
        /* A provider that throws is a tool that failed, never a turn that failed: the code below names which bound
           cut it, and the provider's own text never reaches the log. */
        if (cancel.is_cancellation_requested()) {
            answered = std::unexpected(core::Error{core::ErrorCode::tool_unavailable, "the turn was cancelled", trace});
        } else if (deadline_fired) {
            answered =
                std::unexpected(core::Error{core::ErrorCode::tool_timeout, "the tool did not answer in time", trace});
        }
    }
    if (!answered) {
        co_return refuse(std::move(answered.error()), tool);
    }
    answered->call_id = call_id;
    answered->content = std::string{capped(answered->content)};
    tel::Debug("tools: call ok trace_id={} tool={} bytes={}", trace, tool, answered->content.size());
    co_return answered;
}

std::shared_ptr<core::IToolExecutor> create_tool_executor(std::shared_ptr<core::ITelemetry> telemetry) {
    /* The one place a concrete provider may be named: a build's provider set is added here with the phase that ships
       it, and nothing above this factory names one. */
    return std::make_shared<ToolExecutor>(std::move(telemetry));
}

} // namespace aw::smlq_sfw::tools
