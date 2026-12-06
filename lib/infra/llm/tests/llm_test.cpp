#include "llm/http_worker.hpp"
#include "llm/llama_client.hpp"

#include "response_validator.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace cllm = aw::smlq_sfw::core::llm;
namespace tel = aw::smlq_sfw::telemetry;
using aw::tpl::threading::tasks::Task;
using aw::tpl::threading::tasks::TaskGroup;
namespace aw::smlq_sfw::infra::llm {
namespace {

/* Runs `task` to completion without touching its value. The retry policy is asserted through what the scripted
   transport saw — the call count — and the value mapping is validate_completion()'s, tested directly below, so no
   test reads a Task's result across threads. That is deliberate: the Conan-built dependencies carry no sanitizer
   instrumentation (their profile has no -fsanitize=thread), so ThreadSanitizer cannot see the release store
   inside tpl's finish() and reports every cross-thread Task::result() or co_await fast path as a race; the rest
   of the suite passes because it reads Task values on the completing thread. Once the sanitizer presets reach the
   dependency builds, result() here would be the shorter shape. */
void settle(Task<std::expected<cllm::GenerateResponse, core::Error>> task) {
    TaskGroup group;
    co_spawn(group, std::move(task), [](std::exception_ptr) {});
    group.wait();
}

/* The transport, scripted: every call pops the next reply, so a retry sequence is a list and not a timer. */
class FakeTransport final : public IHttpTransport {
public:
    std::deque<std::expected<HttpResponse, core::Error>> replies;
    std::vector<std::string> urls;
    std::vector<std::string> bodies;
    std::atomic<int> calls{0};

    std::expected<HttpResponse, core::Error> post(std::string url, std::string body, std::chrono::milliseconds,
                                                  std::chrono::milliseconds, core::TraceId) override {
        ++calls;
        urls.push_back(std::move(url));
        bodies.push_back(std::move(body));
        auto reply = std::move(replies.front());
        replies.pop_front();
        return reply;
    }
};

/* An OpenAI-compatible completion envelope around `content`, the way llama.cpp writes it. */
std::string envelope(std::string content, std::string finish_reason = "stop", std::int64_t status = 200) {
    nlohmann::json body = {{"choices",
                            {{{"finish_reason", std::move(finish_reason)},
                              {"index", 0},
                              {"message", {{"role", "assistant"}, {"content", std::move(content)}}}}}},
                           {"model", "/models/x.gguf"},
                           {"usage", {{"prompt_tokens", 7}, {"completion_tokens", 3}, {"total_tokens", 10}}}};
    return HttpResponse{status, body.dump()}.body;
}

HttpResponse ok(std::string content) {
    return {200, envelope(std::move(content))};
}

LlamaClientOptions options() {
    LlamaClientOptions o;
    o.endpoint = "http://llama-server-cpu:6969";
    o.model = "gemma-test";
    /* The backoff is real time; keep the test instant. */
    o.retry_delays = {std::chrono::milliseconds{1}, std::chrono::milliseconds{1}};
    return o;
}

constexpr std::string_view kTrace = "0123456789abcdef";

cllm::GenerateRequest request() {
    cllm::GenerateRequest r;
    r.trace_id = std::string{kTrace};
    r.messages = {{"system", "you are a test"}, {"user", "hello"}};
    return r;
}

} // namespace

/* The request is the plan's contract: the model, the messages in order, the sampling, and the reply schema under
   response_format. Compared field by field so a drift from todo/mvp_alpha2.md § LLM response schema fails here. */
TEST_CASE("llm: the request carries the model, the messages, the sampling and the reply schema", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(ok(R"({"reply":"Hi","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    REQUIRE(transport->calls.load() == 1);
    REQUIRE(transport->urls.front() == "http://llama-server-cpu:6969/v1/chat/completions");
    const auto body = nlohmann::json::parse(transport->bodies.front());
    REQUIRE(body.at("model") == "gemma-test");
    REQUIRE(body.at("temperature") == 0.7);
    REQUIRE(body.at("top_p") == 0.9);
    REQUIRE(body.at("max_tokens") == 1024);
    REQUIRE(body.at("stream") == false);
    REQUIRE(body.at("messages").size() == 2);
    REQUIRE(body.at("messages").at(0) == nlohmann::json{{"role", "system"}, {"content", "you are a test"}});
    REQUIRE(body.at("messages").at(1) == nlohmann::json{{"role", "user"}, {"content", "hello"}});
    const auto& schema = body.at("response_format").at("json_schema").at("schema");
    REQUIRE(body.at("response_format").at("type") == "json_schema");
    REQUIRE(schema.at("type") == "object");
    REQUIRE(schema.at("additionalProperties") == false);
    REQUIRE(schema.at("required") == nlohmann::json{"reply", "actions"});
    REQUIRE(schema.at("properties").at("reply") ==
            nlohmann::json{{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}});
    REQUIRE(schema.at("properties").at("actions").at("maxItems") == 4);
    REQUIRE(schema.at("properties").at("actions").at("items").at("properties").at("kind").at("enum") ==
            nlohmann::json{"none", "image", "voice"});
}

/* The reply is the parsed content, with the usage the handler logs. */
TEST_CASE("llm: a valid completion becomes the reply, its actions and its token counts", "[llm]") {
    auto result = validate_completion(ok(R"({"reply":"Привет!","actions":[{"kind":"image","prompt":"a cat"}]})"),
                                      std::string{kTrace});
    REQUIRE(result);
    CHECK(result->reply == "Привет!");
    REQUIRE(result->actions.size() == 1);
    CHECK(result->actions.front().kind == cllm::ActionKind::image);
    CHECK(result->actions.front().prompt == "a cat");
    CHECK(result->prompt_tokens == 7);
    CHECK(result->completion_tokens == 3);
}

TEST_CASE("llm: 500 is retried twice and then reported as unavailable", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 3);
    CHECK(validate_completion(HttpResponse{500, ""}, std::string{kTrace}).error().code ==
          core::ErrorCode::llm_unavailable);
}

TEST_CASE("llm: 429 is retried twice and then reported as rate limited", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    for (int i = 0; i < 3; ++i)
        transport->replies.emplace_back(HttpResponse{429, ""});
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 3);
    CHECK(validate_completion(HttpResponse{429, ""}, std::string{kTrace}).error().code ==
          core::ErrorCode::llm_rate_limited);
}

TEST_CASE("llm: a 500 followed by a success stops retrying", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(HttpResponse{503, ""});
    transport->replies.emplace_back(ok(R"({"reply":"recovered","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 2);
    /* The second reply is the one the client ends on, and it is a valid reply. */
    CHECK(validate_completion(ok(R"({"reply":"recovered","actions":[]})"), std::string{kTrace})->reply == "recovered");
}

/* A timeout is not retried: a second 45-second wait is a worse answer than the first. Neither is a 4xx other
   than 408/429 — a bad request is the client's bug, and repeating it is not a fix. */
TEST_CASE("llm: a timeout is reported at once and never retried", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(
        std::unexpected(core::Error(core::ErrorCode::llm_timeout, "curl: timeout", std::string{kTrace})));
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 1);
}

TEST_CASE("llm: a connect failure is retried like a 5xx", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(
        std::unexpected(core::Error(core::ErrorCode::llm_unavailable, "curl: reset", std::string{kTrace})));
    transport->replies.emplace_back(ok(R"({"reply":"second try","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 2);
    /* The retry sends the same request: the body is built once, before the loop. */
    REQUIRE(transport->bodies.size() == 2);
    CHECK(transport->bodies.at(0) == transport->bodies.at(1));
}

TEST_CASE("llm: a 400 is reported at once as an invalid response and never retried", "[llm]") {
    auto transport = std::make_shared<FakeTransport>();
    transport->replies.emplace_back(HttpResponse{400, R"({"error":{"code":400}})"});
    LlamaClient client(transport, options(), 1);
    settle(client.generate(request(), {}));
    CHECK(transport->calls.load() == 1);
    CHECK(validate_completion(HttpResponse{400, ""}, std::string{kTrace}).error().code ==
          core::ErrorCode::llm_invalid_response);
}

/* Every shape the live server was seen to produce when something went wrong. Each is a stable error code, never
   an exception and never a half-built reply. */
TEST_CASE("llm: malformed and empty completions are invalid responses", "[llm]") {
    struct Shape {
        const char* name;
        HttpResponse response;
    };
    const std::vector<Shape> shapes = {
        /* A valid prefix cut mid-string: the connection or the body ended early. */
        {"truncated body", {200, R"json({"choices":[{"message":{"content":"{\"reply\":\"hi")json"}},
        {"not an object", ok("just prose, no JSON")},
        {"empty string content", ok("")},
        {"missing actions", ok(R"({"reply":"hi"})")},
        {"extra key", ok(R"({"reply":"hi","actions":[],"extra":1})")},
        {"empty reply", ok(R"({"reply":"","actions":[]}")},
        {"unknown kind", ok(R"({"reply":"hi","actions":[{"kind":"dance"}]})")},
        {"too many actions",
         ok(R"({"reply":"hi","actions":[{"kind":"none"},{"kind":"none"},{"kind":"none"},{"kind":"none"},{"kind":"none"}]})")},
        {"cut by max_tokens, empty content", {200, envelope("", "length")}},
        {"no choices", {200, R"({"choices":[]})"}},
        {"not JSON at all", {200, "<html>oops</html>"}},
    };
    for (const auto& shape : shapes) {
        auto result = validate_completion(shape.response, std::string{kTrace});
        INFO("shape: " << shape.name);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == core::ErrorCode::llm_invalid_response);
    }
}

/* A no-action reply is `actions: []` on the wire, the shape the model actually emits; it is valid. */
TEST_CASE("llm: an empty actions list is a valid reply", "[llm]") {
    auto result = validate_completion(ok("{\n  \"reply\": \"Привет!\",\n  \"actions\": []\n}"), std::string{kTrace});
    REQUIRE(result);
    CHECK(result->reply == "Привет!");
    CHECK(result->actions.empty());
}

/* The concurrency cap is the number of worker threads: a third request waits until one of two finishes. */
TEST_CASE("llm: the worker runs at most `concurrency` calls at once and the rest wait their turn", "[llm]") {
    class GateTransport final : public IHttpTransport {
    public:
        std::atomic<int> in_flight{0};
        std::atomic<int> peak{0};
        std::atomic<int> released{0};

        std::expected<HttpResponse, core::Error> post(std::string, std::string, std::chrono::milliseconds,
                                                      std::chrono::milliseconds, core::TraceId) override {
            const auto now = ++in_flight;
            int expected = peak.load();
            while (now > expected && !peak.compare_exchange_weak(expected, now)) {
            }
            /* Hold the thread until the test has seen the peak, then answer. */
            while (released.load() == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            --in_flight;
            return HttpResponse{200, envelope(R"({"reply":"ok","actions":[]})")};
        }
    };
    auto transport = std::make_shared<GateTransport>();
    LlamaClient client(transport, options(), 2);
    std::vector<aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>> tasks;
    tasks.reserve(3);
    /* The process's first log, as in production (runtime.cpp logs on main before any pool work). Without it this
       is the one test whose first two log calls land on two pool workers at once, and ThreadSanitizer reports
       spdlog's registry singleton under construction while the other worker locks its mutex: the magic static's
       __cxa_guard_release lives in the uninstrumented Conan build of spdlog, so TSan cannot see the edge. */
    tel::Info("llm test: warm-up");
    for (int i = 0; i < 3; ++i)
        tasks.push_back(client.generate(request(), {}));
    /* Give the three coroutines time to reach the worker: only two can be inside the transport. */
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    CHECK(transport->peak.load() == 2);
    transport->released.store(1);
    for (auto task : tasks)
        settle(std::move(task)); /* a copy of the handle: the vector's element stays */
    CHECK(transport->peak.load() == 2);
}

} // namespace aw::smlq_sfw::infra::llm
