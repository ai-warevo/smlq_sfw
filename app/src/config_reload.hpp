/** @file config_reload.hpp ConfigPromptSource, the reloadable `llm.system_prompt`, and ConfigReloader, the one
    watcher thread that re-reads the edited config file and applies the part of it that can be swapped in flight */

#ifndef APP_CONFIG_RELOAD_HPP
#define APP_CONFIG_RELOAD_HPP

#include "brain/prompt_source.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "platform/file_watch.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace aw::smlq_sfw::app {

/* `llm.system_prompt` as the reply path reads it: one text behind a mutex, because the reload thread replaces it
   while a reply's lane reads it. `current()` answers a copy, so the prompt a generation is building from can never
   be freed under it. */
class ConfigPromptSource final : public brain::IPromptSource {
public:
    /* The prompt the run started with — `llm.system_prompt` from the validated config. */
    explicit ConfigPromptSource(std::string prompt);

    [[nodiscard]] std::string current() const override;

    /* Replaces the prompt every later generation is built on. */
    void set(std::string prompt);

private:
    mutable std::mutex mutex_;
    std::string prompt_;
};

/* One thread watching the config file the run loaded. An editor's save is several filesystem events, so a change
   only starts the debounce: the file is re-read after a whole quiet window, and applied only after the same
   `core::load_config_file` the start-up used accepted it. The reloadable set is deliberately small — the system prompt
   and the log level — and every other changed key is named once in the log as restart-only, because a setting with no
   safe apply path must not look applied.

   The watch is on the file's directory, so an editor that writes a temporary file and renames it over the config —
   the atomic replace most editors make — is seen as a change of the name rather than the end of the watch. A watch
   that cannot be made at all is one Error and no thread: the run goes on with every setting restart-only. */
class ConfigReloader {
public:
    /* `path` is the file the run loaded and `current` the configuration the graph was built from, which is what a
       replacement is diffed against and a copy of which this object owns (and wipes) until it is replaced;
       `prompt` is the app's reloadable `llm.system_prompt`. The other reloadable key, `logging.level`, is applied
       through the process logger, which this class already logs to. */
    ConfigReloader(std::filesystem::path path, std::shared_ptr<ConfigPromptSource> prompt,
                   std::shared_ptr<core::ITelemetry> telemetry, core::Config current);
    ~ConfigReloader();
    ConfigReloader(const ConfigReloader&) = delete;
    ConfigReloader& operator=(const ConfigReloader&) = delete;

    /* Makes the watch and starts the thread; a watch that fails is one Error and nothing to stop. */
    void start();
    /* Asks the thread to stop and joins it, so no reload runs after this returns. Idempotent; the wait is bounded
       by one poll window, because the thread never sleeps on anything else. */
    void stop() noexcept;

    /* Re-reads `path`, validates it and applies what the reloadable set allows, answering the outcome the metric
       counts. The thread calls it once per debounced change; a test calls it directly. */
    core::ReloadResult reload();

private:
    void run();
    /* One poll window's events: empty when a broken watch could not be replaced, which ends the thread anyway. */
    [[nodiscard]] std::vector<platform::FileEvent> poll_events();
    /* A broken watch means the watched directory went away (a rename of the whole directory, an unmount): a watch on
       the path is the only way to keep reloading, and false ends the thread when even that fails. */
    [[nodiscard]] bool rebuild_watch();

    std::filesystem::path path_;
    std::shared_ptr<ConfigPromptSource> prompt_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    /* The last accepted configuration: the baseline a replacement is diffed against, and the copy whose secrets are
       wiped when the reloader dies. */
    core::Config current_;
    std::optional<platform::FileWatch> watch_;
    std::thread thread_;
    std::atomic<bool> stop_requested_{false};
};

} // namespace aw::smlq_sfw::app

#endif // APP_CONFIG_RELOAD_HPP
