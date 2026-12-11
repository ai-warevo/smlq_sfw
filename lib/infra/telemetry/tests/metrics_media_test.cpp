/** @file metrics_media_test.cpp The media family and the two clients behind it: every series exists at zero before
    the first media arrives, and an event moves exactly its series. */

#include "telemetry/metrics.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>

namespace core = aw::smlq_sfw::core;
namespace tel = aw::smlq_sfw::telemetry;

namespace {

bool has(const std::string& text, const std::string& needle) {
    return text.contains(needle);
}

} // namespace

TEST_CASE("telemetry: media, hearing and seeing are counted by kind and outcome", "[telemetry][metrics]") {
    auto created = tel::Telemetry::create("127.0.0.1:0");
    REQUIRE(created.has_value());
    auto& telemetry = **created;

    SECTION("every series exists at zero before the first media arrives") {
        const auto text = telemetry.render();
        /* The media family: every kind and both outcomes exist before the first media arrives. */
        REQUIRE(has(text, R"(media_received_total{kind="voice",status="accepted"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="photo",status="dropped"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="unknown",status="accepted"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="sticker",status="dropped"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="video_note",status="accepted"} 0)"));
        /* The hearing path's own two: all three outcomes exist at zero, so a dashboard does not come alive with the
           first failed transcription. */
        REQUIRE(has(text, R"(transcription_requests_total{status="ok"} 0)"));
        REQUIRE(has(text, R"(transcription_requests_total{status="error"} 0)"));
        REQUIRE(has(text, R"(transcription_requests_total{status="timeout"} 0)"));
        REQUIRE(has(text, "transcription_latency_seconds_count 0"));
        /* The seeing path's pair, likewise at zero before the first image. */
        REQUIRE(has(text, R"(vision_requests_total{status="ok"} 0)"));
        REQUIRE(has(text, R"(vision_requests_total{status="error"} 0)"));
        REQUIRE(has(text, R"(vision_requests_total{status="timeout"} 0)"));
        REQUIRE(has(text, "vision_latency_seconds_count 0"));
    }

    /* The media family answers "how much media arrived, and how much of it was answered": the labels are the kind a
       message carried and the filter's own answer, never a file id, a path or a duration. */
    SECTION("media is counted by the kind it carried and the filter's answer") {
        telemetry.media_received(core::channel::MediaKind::voice, core::MediaStatus::accepted);
        telemetry.media_received(core::channel::MediaKind::photo, core::MediaStatus::dropped);
        telemetry.media_received(core::channel::MediaKind::photo, core::MediaStatus::dropped);
        telemetry.media_received(core::channel::MediaKind::sticker, core::MediaStatus::accepted);
        telemetry.media_received(core::channel::MediaKind::video_note, core::MediaStatus::dropped);
        const auto text = telemetry.render();
        REQUIRE(has(text, R"(media_received_total{kind="voice",status="accepted"} 1)"));
        REQUIRE(has(text, R"(media_received_total{kind="photo",status="dropped"} 2)"));
        REQUIRE(has(text, R"(media_received_total{kind="voice",status="dropped"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="document",status="accepted"} 0)"));
        REQUIRE(has(text, R"(media_received_total{kind="sticker",status="accepted"} 1)"));
        REQUIRE(has(text, R"(media_received_total{kind="video_note",status="dropped"} 1)"));
        REQUIRE(has(text, R"(media_received_total{kind="video_note",status="accepted"} 0)"));
    }

    /* A transcription is the hearing path's one network call, and a failed one leaves no reply behind: the counters
       are how an unavailable or a slow speech service is noticed at all. A cache hit makes no call and moves none. */
    SECTION("a transcription moves its counter and its latency under the outcome it had") {
        telemetry.transcription_request(core::TranscriptionStatus::ok);
        telemetry.transcription_request(core::TranscriptionStatus::error);
        telemetry.transcription_request(core::TranscriptionStatus::timeout);
        telemetry.observe_transcription_latency(std::chrono::milliseconds(1500));
        const auto text = telemetry.render();
        REQUIRE(has(text, R"(transcription_requests_total{status="ok"} 1)"));
        REQUIRE(has(text, R"(transcription_requests_total{status="error"} 1)"));
        REQUIRE(has(text, R"(transcription_requests_total{status="timeout"} 1)"));
        REQUIRE(has(text, "transcription_latency_seconds_count 1"));
        /* The histogram resolves the adapter's 20-second deadline, so a cut call is the last bucket and not +Inf. */
        REQUIRE(has(text, R"(transcription_latency_seconds_bucket{le="20"} 1)"));
        REQUIRE(has(text, R"(transcription_latency_seconds_bucket{le="1"} 0)"));
    }

    /* A description is the seeing path's one network call, on the reply's critical path: the counters are how an
       unavailable projector or a slow one is noticed. */
    SECTION("a description moves its counter and its latency under the outcome it had") {
        telemetry.vision_request(core::VisionStatus::ok);
        telemetry.vision_request(core::VisionStatus::error);
        telemetry.vision_request(core::VisionStatus::timeout);
        telemetry.observe_vision_latency(std::chrono::milliseconds(2500));
        const auto text = telemetry.render();
        REQUIRE(has(text, R"(vision_requests_total{status="ok"} 1)"));
        REQUIRE(has(text, R"(vision_requests_total{status="error"} 1)"));
        REQUIRE(has(text, R"(vision_requests_total{status="timeout"} 1)"));
        REQUIRE(has(text, "vision_latency_seconds_count 1"));
        /* The histogram resolves the adapter's 30-second deadline, so a cut call is the last bucket and not +Inf. */
        REQUIRE(has(text, R"(vision_latency_seconds_bucket{le="30"} 1)"));
        REQUIRE(has(text, R"(vision_latency_seconds_bucket{le="1"} 0)"));
    }
}
