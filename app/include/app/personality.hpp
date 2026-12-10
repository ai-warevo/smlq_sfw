/** @file personality.hpp approve_personality and the profile-file bounds — `--approve-personality`'s command */

#ifndef APP_PERSONALITY_HPP
#define APP_PERSONALITY_HPP

#include "core/config/config.hpp"

#include <cstddef>
#include <string>

namespace aw::smlq_sfw::app {

/* The bounds an operator's profile file is checked against. A file past the first is refused before it is read whole;
   the persona and each example are prose, and a text past its bound is a setting mistake, not a style. The prompt
   budget cuts the section anyway, so the bounds are generous and only catch an accident. Pinned by
   test_approve_personality.cpp and docs/MEMORY.md § Personality. */
inline constexpr std::size_t kMaxProfileFileBytes = std::size_t{64} * 1024;
inline constexpr std::size_t kMaxProfilePromptBytes = std::size_t{8} * 1024;
inline constexpr std::size_t kMaxProfileExampleBytes = 2000U;

/**
 * `--approve-personality <path>`: reads the JSON profile, validates it, redacts it and appends it as the next version
 * of the store at `config.storage.path`, then logs one record naming the version, the example count and how many
 * items the redaction removed — never the text. The approval is the only writer of a profile: the running bot reads
 * versions and has no path back.
 *
 * Returns the process exit code: `kExitOk` when the version is stored, `kExitConfig` for a file or profile the
 * operator got wrong (`config_read_fail`, `config_parse_fail`, `config_invalid`), `kExitFatal` when the database
 * cannot be opened, read or written.
 */
[[nodiscard]] int approve_personality(const core::Config& config, const std::string& path);

} // namespace aw::smlq_sfw::app

#endif // APP_PERSONALITY_HPP
