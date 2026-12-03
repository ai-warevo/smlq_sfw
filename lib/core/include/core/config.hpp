#ifndef CORE_CONFIG_HPP
#define CORE_CONFIG_HPP

#include "core/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core {

struct ChannelConfig {
    std::string kind; // "telegram", "discord", etc.
    std::string name;
    bool enabled = true;
};

struct TelegramConfig : ChannelConfig {
    int api_id = 0;
    std::string api_hash;
    std::string phone;
    std::string tdlib_db_path = "data/tdlib_db";
    UserId husband_user_id = 0;
    std::vector<ChatId> allowed_chats;
};

struct LLMConfig {
    std::string endpoint = "http://localhost:6969";
    int timeout_ms = 45000;
    std::string model = "qwen3-vl-8b";
};

struct TTSConfig {
    std::string endpoint = "http://localhost:5002";
    int timeout_ms = 10000;
    std::string voice = "default";
};

struct ImageConfig {
    std::string endpoint = "http://localhost:7860";
    int timeout_ms = 60000;
};

struct StorageConfig {
    std::string path = "db_data/memory.sqlite3";
    bool enable_wal = true;
};

struct Config {
    TelegramConfig telegram;
    LLMConfig llm;
    TTSConfig tts;
    ImageConfig image;
    StorageConfig storage;
    bool telemetry_enabled = true;
    std::string metrics_bind = "127.0.0.1:9090";
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_HPP
