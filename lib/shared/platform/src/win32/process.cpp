/** @file process.cpp The Win32 half of run_command: CreateProcessW with each argument quoted by the CRT parser's
    rule and a bare program resolved through PATH, never through cmd; the exit status comes from
    GetExitCodeProcess. */

#include "platform/process.hpp"

#include <windows.h>

#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::platform {
namespace {

/* Quotes one argument for a CreateProcess command line using the rule the CRT's argv parser (and
   CommandLineToArgvW) reverses: backslashes are literal unless they run into a quote, and a quote doubles
   them. No shell is involved, so this is the only quoting there is. */
std::wstring quote_argument(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;

    std::wstring quoted;
    quoted.reserve(arg.size() + 2);
    quoted.push_back(L'"');
    size_t backslashes = 0;
    for (const wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }
        if (c == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
        } else {
            quoted.append(backslashes, L'\\');
        }
        backslashes = 0;
        quoted.push_back(c);
    }
    quoted.append(backslashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

/* UTF-8 → UTF-16, the only encoding the Win32 API takes. nullopt when the bytes are not valid UTF-8 or the length
   does not fit the API's int length: an argument that cannot be converted must fail the launch, never reach the
   child as a replacement character. */
std::optional<std::wstring> to_wide(std::string_view utf8) {
    if (utf8.empty()) return std::wstring{};
    if (utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return std::nullopt;
    const int source_size = static_cast<int>(utf8.size());
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), source_size, nullptr, 0);
    if (needed <= 0) return std::nullopt;
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), source_size, wide.data(),
                            static_cast<int>(wide.size())) != needed) {
        return std::nullopt;
    }
    return wide;
}

} // namespace

int run_command(std::initializer_list<std::string_view> argv) noexcept {
    try {
        if (argv.size() == 0) return -1;

        /* Build the command line with CRT-compatible quoting (quote_argument) so the child's argv parser reverses
         * it exactly. argv[0] stays as given: CreateProcess resolves a bare name through the application directory,
         * cwd, system dirs and PATH, like posix_spawnp. */
        std::wstring command_line;
        for (const auto arg : argv) {
            const auto wide = to_wide(arg);
            if (!wide) return -1;
            if (!command_line.empty()) command_line.push_back(L' ');
            command_line += quote_argument(*wide);
        }

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        /* bInheritHandles = TRUE and no STARTF_USESTDHANDLES: the child shares this console, so the QR code
         * reaches the operator's terminal exactly as on POSIX. */
        PROCESS_INFORMATION process{};
        const BOOL ok = CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                                       &startup, &process);
        if (!ok) return -1;

        /* ponytail: no timeout, so a hung child blocks the caller — add one if run_command ever launches a daemon. */
        if (WaitForSingleObject(process.hProcess, INFINITE) != WAIT_OBJECT_0) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return -1;
        }
        DWORD exit_code = static_cast<DWORD>(-1);
        const BOOL got = GetExitCodeProcess(process.hProcess, &exit_code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return got ? static_cast<int>(exit_code) : -1;
    } catch (...) {
        /* Building the command line allocates. The contract is a negative exit code and noexcept, so an allocation
           failure is reported as -1 rather than terminating the process; the caller logs the failure. */
        return -1;
    }
}

} // namespace aw::smlq_sfw::platform
