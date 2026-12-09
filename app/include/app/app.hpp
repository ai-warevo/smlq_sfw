/** @file app.hpp int run(std::span<char*> argv) — the CLI bootstrap, nothing else */

#ifndef APP_APP_HPP
#define APP_APP_HPP

#include <span>

namespace aw::smlq_sfw::app {

/* The CLI bootstrap and the whole process lifecycle: answers --version/--help before anything is initialised,
   initialises the logger, loads the config file, runs the configured graph under the signal adapter and maps the
   outcome to the README's exit codes. A host that is not this CLI wants app/runtime.hpp instead. */
int run(std::span<char*> argv);

} // namespace aw::smlq_sfw::app

#endif // APP_APP_HPP
