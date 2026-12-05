/* The CLI bootstrap: the one place that knows about argv, the process-wide logger and the exit status. */

#include "app/app.hpp"

#include "app/cli.hpp"
#include "app/config_loader.hpp"
#include "app/runtime.hpp"
#include "channel_tg/tg_channel.hpp"
#include "telemetry/logger.hpp"

#include <exception>
#include <fmt/core.h>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app {

int run(int /*argc*/, std::span<char*> argv) {
    /* --version / --help need neither the logger nor a config: answer and leave before anything is initialised. */
    if (auto text = cli_text(argv)) {
        fmt::print("{}\n", *text);
        return kExitOk;
    }
    int code = kExitFatal;
    try {
        telemetry::Logger::Init("smlq_sfw");
        auto cfg = load_config(argv);
        if (!cfg) {
            tel::Critical("app: config error [{}]: {}", cfg.error().code_name(), cfg.error().message);
            code = kExitConfig;
        } else {
            code = run_with_signals(*cfg, channel_tg::create_channel);
        }
    } catch (const std::exception& e) {
        tel::Critical("app: fatal error: {}", e.what());
    } catch (...) {
        tel::Critical("app: fatal error: non-std exception");
    }
    tel::Logger::Shutdown();
    return code;
}

} // namespace aw::smlq_sfw::app
