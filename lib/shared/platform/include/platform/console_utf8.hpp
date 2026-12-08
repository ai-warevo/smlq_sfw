/** @file console_utf8.hpp enable_utf8_console */

#ifndef PLATFORM_CONSOLE_UTF8_HPP
#define PLATFORM_CONSOLE_UTF8_HPP

namespace aw::smlq_sfw::platform {

/* Makes the console accept and print UTF-8. Needed on Windows, whose console starts in a legacy code page; a
 * no-op on POSIX, where the terminal encoding is inherited from the environment. */
void enable_utf8_console() noexcept;

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_CONSOLE_UTF8_HPP
