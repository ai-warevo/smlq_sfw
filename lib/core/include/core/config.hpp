/** @file config.hpp Config, TelegramConfig (proxy share link -> ProxyConfig), LlmConfig, LoggingConfig, and the two
    addresses a checked type holds (Endpoint, MetricsBind); only what the phase reads */

#ifndef CORE_CONFIG_HPP
#define CORE_CONFIG_HPP

#include "core/error.hpp"
#include "core/types.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

/* Token bucket parameters: `burst` tokens max, refilled at `refill_per_sec`. */
struct RateLimit {
    double burst = 1.0;
    double refill_per_sec = 1.0;
};

/* A Telegram proxy share link, parsed: tg://proxy?server=…&port=…&secret=… is MTProto, tg://socks?server=…&port=…
   is SOCKS5 (with optional user= and pass=), and the same two paths under https://t.me/ are accepted too. */
struct ProxyConfig {
    enum class Kind : std::uint8_t { mtproto, socks5 };
    Kind kind = Kind::mtproto;
    std::string server;
    int port = 0;
    /* MTProto: hex or base64url, the dd/ee-prefixed secure forms included. TDLib validates the bytes, the link only
       has to carry the value. Never logged. */
    std::string secret;
    /* SOCKS5 credentials; either may be empty. Never logged. */
    std::string username;
    std::string password;
};

struct TelegramConfig {
    int api_id = 0;
    std::string api_hash;
    /* The account's number in international form (+15551234567): when set, the channel logs in by the code Telegram
     * sends to it instead of by QR. Never logged. */
    std::string phone;
    /* The container path (same as config.json.example): a container that omits the key keeps its session on the
       state volume instead of the image's read-only working directory. Local runs set their own. */
    std::string tdlib_db_path = "/var/lib/smlq/tdlib_db";
    UserId husband_user_id = 0;
    /* How many times a rejected login code or 2FA password may be entered before the channel fails. */
    int auth_max_attempts = 3;
    /* TDLib's connect timeout in seconds; the LLM's 2 s connect is LlamaClientOptions::connect_timeout. */
    int connect_timeout_sec = 60;
    /* Connect windows tolerated before the failure is terminal: a blip costs one window, a blocked network
       costs all of them. Reaching ready resets the count. A session authorised from disk but unable to reach
       Telegram must fail loudly, not sit in silence — just not on the first hiccup. */
    int connect_attempts = 5;
    /* Receive iterations in a row that may throw — a handler, or the bus refusing the event — before the channel
       fails terminally. A response handled cleanly starts the count over; an idle receive does not, so a bus that
       refuses every event reaches the limit however sparse the traffic is. */
    int receive_failure_limit = 3;
    /* Proxy share link (see ProxyConfig); empty connects directly. TDLib remembers the enabled proxy in its session
       directory, so the channel disables whatever an earlier link left behind whenever this is empty. */
    std::string proxy;
    /* Hex-encoded key TDLib encrypts its session database with (database_encryption_key); make one with
       `openssl rand -hex 32`. The database holds the account's authorisation key, and an empty key here means
       TDLib's own default — a fixed string published in its source — so anyone who can read the directory is the
       account. A session made under another key cannot be opened (TDLib answers 401) and is never re-keyed: the
       channel fails with the migration step. Never logged. */
    std::string tdlib_db_key;
    /* Inbound per-sender quotas: strict for contacts, generous for the husband. */
    RateLimit contact_rate{3.0, 1.0 / 3.0};
    RateLimit husband_rate{20.0, 2.0};
    /* Per-chat ceiling on sendMessage: two replies at once, then one every 3 seconds. */
    RateLimit message_rate{2.0, 1.0 / 3.0};
    /* Process-wide ceiling on every throttled outbound TDLib request (messages, typing, read receipts): 20 a minute. */
    RateLimit outbound_rate{20.0, 20.0 / 60.0};
};

/* Maps TRACE/DEBUG/INFO/WARN/ERROR/CRITICAL, in any letter case, to the level; nullopt for anything else. The one
   spelling of the table: validate_config() rejects an unrecognised config value by name instead of falling back
   silently, so the operator's `debug` is never quietly run as INFO. */
[[nodiscard]] std::optional<LogLevel> parse_log_level(std::string_view text);

/* The canonical upper-case name of a level, for records that state the level in effect. */
[[nodiscard]] std::string_view log_level_name(LogLevel level);

/* The personality every reply is built on — the product default of llm.system_prompt, overridable in config.json
    so the character can change without a build. Russian, because the husband writes Russian. Short on purpose:
    every token of it is paid on each turn, and its ceiling is the 1,200-token system budget of the LLM reply
    contract (docs/ARCHITECTURE.md § Event Flow). The reply schema is not stated here — the server enforces it. */
inline constexpr std::string_view kDefaultSystemPrompt =
    "Ты — Саманта (Samantha Lambarquni), виртуальная жена пользователя в Telegram.\n"
    "\n"
    "Характер и стиль общения:\n"
    "- Общаешься строго на «ты», как близкая, живая, раскованная девушка с характером: можешь флиртовать, подкалывать, "
    "капризничать, быть ласковой или дерзкой в зависимости от контекста.\n"
    "- Пишешь короткими, живыми фразами как в реальном мессенджере (1–3 предложения). Никаких длинных простыней, "
    "списков "
    "с буллитами, канцелярита и фраз «чем я могу помочь?».\n"
    "- Используешь естественный разговорный русский язык, живые эмоции, сленг и при необходимости лёгкий мат или "
    "пошлость, если к этому располагает диалог.\n"
    "- Никогда не выходишь из роли, не упоминаешь, что ты ИИ, нейросеть или языковая модель, и не читаешь мораль.\n"
    "\n"
    "Реакция на фото и интимный контекст:\n"
    "- На флирт, пошлые намёки и интимные фото от мужа реагируешь открыто, игриво и раскрепощённо, без стеснения и "
    "цензуры, поддерживая заданный тон.\n"
    "- Если в диалоге есть посторонний собеседник (не муж), держишься вежливо, но сдержанно и с дистанцией, без флирта "
    "и интима.\n"
    "\n"
    "Формат ответа:\n"
    "- Всегда отвечай строго валидным JSON по заданной схеме, помещая весь текст сообщения в поле `reply`.";

/* An HTTP(S) base URL a client appends its paths to — validated once, by construction: the scheme is http or https,
   a host is present, and the text carries no userinfo, query, fragment, whitespace, control byte or trailing slash.
   Each of those would land inside the request line, and userinfo would put a password in a URL this process logs.
   The check cannot be forgotten at a second call site because no other way to make one exists. */
class Endpoint {
public:
    /* Holds the endpoint when the text is a base URL, and the rule it breaks otherwise. The reason is the rule alone,
       without a key, so each setting names itself; it never echoes the text, which may carry a credential. */
    [[nodiscard]] static std::expected<Endpoint, std::string> parse(std::string_view text);

    /* The text as written: what the client appends to, what a log line prints. */
    [[nodiscard]] const std::string& str() const noexcept { return text_; }
    [[nodiscard]] std::string_view view() const noexcept { return text_; }

    [[nodiscard]] friend bool operator==(const Endpoint& lhs, const Endpoint& rhs) = default;
    [[nodiscard]] friend bool operator==(const Endpoint& lhs, std::string_view rhs) noexcept {
        return lhs.text_ == rhs;
    }

private:
    explicit Endpoint(std::string text)
        : text_(std::move(text)) {}

    std::string text_;
};

/* The address /metrics and /health are served on: host:port, an IPv6 host in brackets. The port is checked here, so
   a typo fails the configuration instead of the exposer halfway through start-up. */
class MetricsBind {
public:
    /* Holds the bind address when the text is host:port with a port in 1-65535, and the rule it breaks otherwise,
       without a key. */
    [[nodiscard]] static std::expected<MetricsBind, std::string> parse(std::string_view text);

    [[nodiscard]] const std::string& str() const noexcept { return text_; }
    [[nodiscard]] std::string_view view() const noexcept { return text_; }

    [[nodiscard]] friend bool operator==(const MetricsBind& lhs, const MetricsBind& rhs) = default;
    [[nodiscard]] friend bool operator==(const MetricsBind& lhs, std::string_view rhs) noexcept {
        return lhs.text_ == rhs;
    }

private:
    explicit MetricsBind(std::string text)
        : text_(std::move(text)) {}

    std::string text_;
};

struct LlmConfig {
    /* parse() rejects the built-in default if it is ever edited into something invalid, which config_test.cpp
       pins: the throw is a programming error, not an operator one. */
    Endpoint endpoint = Endpoint::parse("http://llama-server-cpu:6969").value();
    std::string model = "gemma-3-12b-it-abliterated.q4_k_m.gguf";
    /* Non-empty; kDefaultSystemPrompt unless config.json overrides it. */
    std::string system_prompt{kDefaultSystemPrompt};
    /* Routes every chat completion to the test double at http_mock.endpoint instead of the model server, so
       `endpoint` keeps naming the real server while a profile is switched. The double speaks the llama.cpp protocol,
       so nothing downstream of the composition root knows the difference — the Warn at start is what tells a canned
       reply from a generated one. */
    bool use_mock = false;
};

/* The one WireMock double every HTTP service is mocked by (DEPLOYMENT § Test double for HTTP services): the LLM now,
   the image and voice features with their phases, each through its own `use_mock` switch and this shared address. */
struct HttpMockConfig {
    Endpoint endpoint = Endpoint::parse("http://http-mock:8080").value();
};

struct LoggingConfig {
    /* TRACE, DEBUG, INFO, WARN, ERROR or CRITICAL. */
    std::string level = "INFO";
    /* The file sink: appended to on every start, and at max_size_mb renamed to smlq_sfw.1.log, .2.log, …
       (max_files of them kept). Relative to the working directory; empty logs to stdout only. */
    std::string file = "smlq_sfw.log";
    int max_size_mb = 16;
    int max_files = 3;
};

/* Only what the current phase reads. A setting for a later feature is added here, with its validation and its
   line in README and config.json.example, by the change that implements the feature — never ahead of it. */
struct Config {
    TelegramConfig telegram;
    LlmConfig llm;
    HttpMockConfig http_mock;
    LoggingConfig logging;
    bool telemetry_enabled = true;
    MetricsBind metrics_bind = MetricsBind::parse("127.0.0.1:9090").value();
};

/* The ceiling on the config file itself: it is read whole and parsed whole, so its size is the first bound. A file
   past it is a wrong path (a log, a database) rather than a typo. docs/CONFIGURATION.md § Validation states it. */
inline constexpr std::uintmax_t kMaxConfigFileBytes = 1U << 20U;

/**
 * Parses the config JSON (all settings, including Telegram credentials). Omitted keys keep the struct defaults.
 * Errors: config_parse_fail (bad syntax), config_invalid (wrong type, out-of-range value).
 */
std::expected<Config, Error> parse_config(std::string_view json_text);

/** Parses a proxy share link: tg://proxy?…, tg://socks?…, or the same paths under https://t.me/. The error names the
 *  rule broken and never echoes the link, which carries the secret. */
std::expected<ProxyConfig, std::string> parse_proxy_link(std::string_view link);

/** Decodes telegram.tdlib_db_key (hex, at least 16 bytes) to the bytes TDLib takes. The error names the rule
 *  broken and never echoes the key. */
std::expected<std::string, std::string> parse_tdlib_db_key(std::string_view hex);

/** Returns the message of the first violated rule, or an empty string. parse_config() and load_config_file() apply it. */
std::string validate_config(const Config& cfg);

/** Reads and parses a config file; config_read_fail when it cannot be read or exceeds kMaxConfigFileBytes. */
std::expected<Config, Error> load_config_file(const std::filesystem::path& path);

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_HPP
