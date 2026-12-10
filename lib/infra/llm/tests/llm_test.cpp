/** @file llm_test.cpp scripted transport: request shape, every retry path, every malformed shape, the cap */

#include "llm/http_worker.hpp"
#include "llm/llama_client.hpp"

#include "core/trace_id.hpp"
#include "response_body_cap.hpp"
#include "response_validator.hpp"
#include "transport_fake.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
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

/* The content object with one image action whose prompt is `prompt`: the shape that exercises the prompt limit. */
std::string with_prompt(std::string prompt) {
    return nlohmann::json{
        {"reply", "hi"},
        {"actions", nlohmann::json::array({nlohmann::json{{"kind", "image"}, {"prompt", std::move(prompt)}}})}}
        .dump();
}

/* The content object with reply `reply` and no actions: the shape that exercises the reply limit. */
std::string with_reply(std::string reply) {
    return nlohmann::json{{"reply", std::move(reply)}, {"actions", nlohmann::json::array()}}.dump();
}

LlamaClientOptions options() {
    LlamaClientOptions o;
    o.endpoint = "http://llama-server-cpu:6969";
    o.model = "gemma-test";
    /* The backoff is real time; keep the test instant. */
    o.retry_delays = {std::chrono::milliseconds{1}, std::chrono::milliseconds{1}};
    return o;
}

/* The trace every request carries, from the source the convention names — not a hand-built string. */
core::TraceId trace() {
    return core::SequentialTraceIdSource::for_index(0x0123456789abcdef);
}

cllm::GenerateRequest request() {
    cllm::GenerateRequest r;
    r.trace_id = trace();
    r.messages = {{"system", "you are a test"}, {"user", "hello"}};
    return r;
}

/* One worker call, awaited from a coroutine: the awaiter's refusal is only reachable through co_await, so the test
   drives it the way LlamaClient does. Pointers, not references: a coroutine's frame outlives its parameters, and the
   guideline that forbids a reference there is right — a pointer makes the ownership the caller's, visibly. */
Task<int> runs_on(HttpWorker* worker, std::atomic<bool>* ran) {
    co_return co_await worker->run([ran] {
        ran->store(true);
        return 7;
    });
}

} // namespace

/* The request is the LLM reply contract: the model, the messages in order, the sampling, and the reply schema
   under response_format. Compared field by field so a drift from docs/ARCHITECTURE.md § Event Flow fails here. */
TEST_CASE("llm: the request carries the model, the messages, the sampling and the reply schema", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(ok(R"({"reply":"Hi","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    REQUIRE(client.generate(request(), {}).result());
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

/* Pins the numbers docs/ARCHITECTURE.md § Event Flow states: "a 2 s connect and a 45 s total deadline per attempt,
   and at most two retries — after 250 ms, then 1 s" and "`max_tokens 1024`". Change both, in one commit. */
TEST_CASE("llm: the documented deadlines and retries are the defaults", "[llm]") {
    const LlamaClientOptions defaults;
    REQUIRE(defaults.connect_timeout == std::chrono::milliseconds{2'000});
    REQUIRE(defaults.total_timeout == std::chrono::milliseconds{45'000});
    REQUIRE(defaults.retry_delays == std::array{std::chrono::milliseconds{250}, std::chrono::milliseconds{1'000}});
    REQUIRE(defaults.max_tokens == 1024);
}

TEST_CASE("llm: a valid completion becomes the reply, its actions and its token counts", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(ok(R"({"reply":"Привет!","actions":[{"kind":"image","prompt":"a cat"}]})"));
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE(result);
    CHECK(result->reply == "Привет!");
    REQUIRE(result->actions.size() == 1);
    CHECK(result->actions.front().kind == cllm::ActionKind::image);
    CHECK(result->actions.front().prompt == "a cat");
    CHECK(result->prompt_tokens == 7);
    CHECK(result->completion_tokens == 3);
}

TEST_CASE("llm: 500 is retried twice and then reported as unavailable", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    transport->replies.emplace_back(HttpResponse{500, R"({"error":{"code":500}})"});
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == core::ErrorCode::llm_unavailable);
    CHECK(transport->calls.load() == 3);
}

TEST_CASE("llm: 429 is retried twice and then reported as rate limited", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    for (int i = 0; i < 3; ++i)
        transport->replies.emplace_back(HttpResponse{429, ""});
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == core::ErrorCode::llm_rate_limited);
    CHECK(transport->calls.load() == 3);
}

TEST_CASE("llm: a 500 followed by a success stops retrying", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(HttpResponse{503, ""});
    transport->replies.emplace_back(ok(R"({"reply":"recovered","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE(result);
    CHECK(result->reply == "recovered");
    CHECK(transport->calls.load() == 2);
}

TEST_CASE("llm: a timeout is reported at once and never retried", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(
        std::unexpected(core::Error(core::ErrorCode::llm_timeout, "curl: timeout", trace())));
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == core::ErrorCode::llm_timeout);
    CHECK(transport->calls.load() == 1);
}

TEST_CASE("llm: a connect failure is retried like a 5xx", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(
        std::unexpected(core::Error(core::ErrorCode::llm_unavailable, "curl: reset", trace())));
    transport->replies.emplace_back(ok(R"({"reply":"second try","actions":[]})"));
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE(result);
    CHECK(result->reply == "second try");
    CHECK(transport->calls.load() == 2);
    /* The retry sends the same request: the body is built once, before the loop. */
    REQUIRE(transport->bodies.size() == 2);
    CHECK(transport->bodies.at(0) == transport->bodies.at(1));
}

TEST_CASE("llm: a 400 is reported at once as an invalid response and never retried", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(HttpResponse{400, R"({"error":{"code":400}})"});
    LlamaClient client(transport, options(), 1);
    auto result = client.generate(request(), {}).result();
    REQUIRE_FALSE(result);
    CHECK(result.error().code == core::ErrorCode::llm_invalid_response);
    CHECK(transport->calls.load() == 1);
}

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
        {"a key the schema does not have", ok(R"({"reply":"hi","actions":[{"kind":"image","other":"x"}]})")},
        {"reply over 4096 characters", ok(with_reply(std::string(4097, 'a')))},
        {"action prompt over 512 characters", ok(with_prompt(std::string(513, 'a')))},
        {"too many actions",
         ok(R"({"reply":"hi","actions":[{"kind":"none"},{"kind":"none"},{"kind":"none"},{"kind":"none"},{"kind":"none"}]})")},
        {"cut by max_tokens, empty content", {200, envelope("", "length")}},
        {"no choices", {200, R"({"choices":[]})"}},
        {"not JSON at all", {200, "<html>oops</html>"}},
    };
    for (const auto& shape : shapes) {
        auto result = validate_completion(shape.response, trace());
        INFO("shape: " << shape.name);
        REQUIRE_FALSE(result);
        CHECK(result.error().code == core::ErrorCode::llm_invalid_response);
    }
}

/* A no-action reply is `actions: []` on the wire, the shape the model actually emits; it is valid. */
TEST_CASE("llm: an empty actions list is a valid reply", "[llm]") {
    auto result = validate_completion(ok("{\n  \"reply\": \"Привет!\",\n  \"actions\": []\n}"), trace());
    REQUIRE(result);
    CHECK(result->reply == "Привет!");
    CHECK(result->actions.empty());
}

/* The limits are the schema's, in characters: 300 Cyrillic characters are 600 bytes and well inside 512. And a
   null on the wire is a missing field, not a rejection — nlohmann's value() throws on it, and an exception out
   of the validator would leave the question without even the fallback. */
TEST_CASE("llm: limits count characters as the schema does, and a null field is a missing one", "[llm]") {
    std::string cyrillic;
    for (int i = 0; i < 300; ++i)
        cyrillic += "я";
    REQUIRE(cyrillic.size() == 600);
    auto accepted = validate_completion(ok(with_prompt(cyrillic)), trace());
    REQUIRE(accepted);
    CHECK(accepted->actions.front().prompt == cyrillic);
    auto at_limit = validate_completion(ok(with_reply(std::string(4096, 'a'))), trace());
    REQUIRE(at_limit);
    CHECK(at_limit->reply.size() == 4096);

    auto nulls = nlohmann::json::parse(envelope(R"({"reply":"hi","actions":[]})"));
    nulls.at("choices").at(0).at("finish_reason") = nullptr;
    nulls.at("usage") = {{"prompt_tokens", nullptr}, {"completion_tokens", 3}};
    auto tolerates = validate_completion({200, nulls.dump()}, trace());
    REQUIRE(tolerates);
    CHECK(tolerates->reply == "hi");
    CHECK(tolerates->prompt_tokens == 0);
    CHECK(tolerates->completion_tokens == 3);
}

/* Pins the ceiling docs/ARCHITECTURE.md § Event Flow states: "the body is capped at 1 MiB after transparent
   decompression". It is enforced by a short write — the only failure signal libcurl takes from a write callback,
   which it turns into CURLE_WRITE_ERROR and the transport into llm_unavailable. "At" is allowed: the cap is on the
   size, not on the chunk that reaches it. Change both, in one commit. */
TEST_CASE("llm: the response body ceiling accepts what fits and refuses what crosses it", "[llm]") {
    REQUIRE(kMaxResponseBodyBytes == std::size_t{1} << 20);
    constexpr std::size_t limit = 8;
    std::string body;
    CHECK(append_capped(body, "12345", 5, limit) == 5); /* under */
    CHECK(body == "12345");
    CHECK(append_capped(body, "678", 3, limit) == 3); /* exactly at */
    CHECK(body == "12345678");
    CHECK(append_capped(body, "9", 1, limit) == 0); /* over: refused whole, not truncated */
    CHECK(body == "12345678");
}

/* The usage block is the server's word, and it must not be able to throw the reply away. nlohmann's
   get<int32_t>() static_casts, so an oversized count silently arrives negative — int64's maximum reads as -1 — and
   the log and the metric would report it as fact. Clamped, and a negative count reads as zero. */
TEST_CASE("llm: an oversized usage block is clamped and the reply still arrives", "[llm]") {
    auto envelope_with_usage = [](std::int64_t prompt, std::uint64_t completion) {
        auto body = nlohmann::json::parse(envelope(R"({"reply":"hi","actions":[]})"));
        body.at("usage") = {{"prompt_tokens", prompt}, {"completion_tokens", completion}, {"total_tokens", 10}};
        return HttpResponse{200, body.dump()};
    };
    constexpr auto kMaxCount = std::numeric_limits<std::int32_t>::max();
    auto result = validate_completion(
        envelope_with_usage(std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::uint64_t>::max()),
        trace());
    REQUIRE(result);
    CHECK(result->reply == "hi");
    CHECK(result->prompt_tokens == kMaxCount);
    CHECK(result->completion_tokens == kMaxCount);
    /* Negative is the same refusal: the metrics take a count, not a signed artefact of a bad response. */
    auto negative = validate_completion(envelope_with_usage(-5, 3), trace());
    REQUIRE(negative);
    CHECK(negative->prompt_tokens == 0);
    CHECK(negative->completion_tokens == 3);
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
       spdlog's registry singleton under construction while the other worker locks its mutex: the sanitizer presets
       instrument aw::tpl and aw::tobus (conan/profiles/gcc-15-tsan), but spdlog is a ConanCenter recipe and stays
       uninstrumented, so the magic static's __cxa_guard_release is invisible to TSan. */
    tel::Info("llm test: warm-up");
    for (int i = 0; i < 3; ++i)
        tasks.push_back(client.generate(request(), {}));
    /* Wait for the worker to fill — two inside the transport, the third queued — rather than for a fixed time a
       loaded runner can miss. The cap itself is asserted after the join: a third entry would leave the peak at 3. */
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (transport->in_flight.load() < 2 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    CHECK(transport->in_flight.load() == 2);
    transport->released.store(1);
    /* Joined without reading the values: this test asserts the cap through the transport. Waiting here is the one
       path ThreadSanitizer cannot verify on GCC: main blocks in Task::result() on libstdc++'s futex-based
       std::binary_semaphore, and TSan does not see the wake as a happens-before edge, so the cross-thread read of
       the result is reported as a race although finish() ran exactly once (DEVELOPMENT, Warnings and sanitizers).
       The nine single-task cases above take the same path and pass; three concurrent completions are what expose it. */
    for (auto& task : tasks) {
        TaskGroup group;
        co_spawn(group, std::move(task), [](std::exception_ptr) {});
        group.wait();
    }
    CHECK(transport->peak.load() == 2);
}

/* A stopped worker has no thread left to read its queue: accepting the job would suspend the coroutine for good,
   holding its frame and whatever the request owned until the process exits. It is failed instead, and stop() itself
   stays safe to call twice — the destructor is always the second caller. */
TEST_CASE("llm: a call made after the worker stopped fails instead of waiting forever", "[llm]") {
    HttpWorker worker(1);
    worker.stop();
    worker.stop();
    std::atomic<bool> ran{false};
    std::exception_ptr error;
    std::string what;
    TaskGroup group;
    /* The message is read on the pool thread the exception arrived on: the refcount that keeps the exception object
       alive lives in libstdc++, which the sanitizer does not instrument, so a rethrow on main after the pool released
       its last copy is reported as a race on the exception object (DEVELOPMENT, Warnings and sanitizers). */
    co_spawn(group, runs_on(&worker, &ran), [&error, &what](std::exception_ptr failure) {
        error = failure;
        try {
            std::rethrow_exception(failure);
        } catch (const std::exception& e) {
            what = e.what();
        }
    });
    group.wait();
    CHECK_FALSE(ran.load());
    REQUIRE(error != nullptr);
    CHECK(what.contains("stopped"));
}

/* The proposal's request: its own schema name and three bounded numbers, the caller's output reserve instead of the
   reply's, and no tools — a mood request is the schema and the burst, nothing else. */
TEST_CASE("llm: a mood request carries the mood schema and narrows the output reserve", "[llm]") {
    auto transport = std::make_shared<testing::ScriptedTransport>();
    transport->replies.emplace_back(ok(R"({"valence_delta": 0.1, "arousal_delta": 0.0, "energy_delta": 0.0})"));
    LlamaClient client(transport, options(), 1);
    auto mood = request();
    mood.response_schema = cllm::ResponseSchema::mood;
    mood.bound = cllm::GenerateBound{std::chrono::milliseconds{10'000}, 0, 64};
    auto result = client.generate(mood, {}).result();
    REQUIRE(result);
    /* A schema answer is text, never a reply: the two shapes do not mix. */
    CHECK(result->text == R"({"valence_delta": 0.1, "arousal_delta": 0.0, "energy_delta": 0.0})");
    CHECK(result->reply.empty());

    const auto body = nlohmann::json::parse(transport->bodies.front());
    REQUIRE(body.at("max_tokens") == 64);
    REQUIRE(body.at("response_format").at("type") == "json_schema");
    REQUIRE(body.at("response_format").at("json_schema").at("name") == "mood");
    const auto& schema = body.at("response_format").at("json_schema").at("schema");
    CHECK(schema.at("type") == "object");
    CHECK(schema.at("additionalProperties") == false);
    CHECK(schema.at("required") == nlohmann::json{"valence_delta", "arousal_delta", "energy_delta"});
    const auto component = nlohmann::json{{"type", "number"}, {"minimum", -1}, {"maximum", 1}};
    CHECK(schema.at("properties").at("valence_delta") == component);
    CHECK(schema.at("properties").at("arousal_delta") == component);
    CHECK(schema.at("properties").at("energy_delta") == component);
    /* No tools: the request body has the seven keys of the completion contract and nothing a tool loop would add. */
    CHECK(body.size() == 7);
}

} // namespace aw::smlq_sfw::infra::llm
