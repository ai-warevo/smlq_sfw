/** @file tdlib_leak_probe.cpp Guard: TDLib is an implementation detail of channel_tg. Compiling this against the
    app and brain interfaces is the test that their include paths carry no TDLib; a leaked path trips the `#error`
    here, in the build and in clang-tidy. */
#if __has_include(<td/telegram/td_api.h>)
#error "TDLib headers are reachable from app/brain: keep Td::TdStatic in channel_tg's PRIVATE_DEPS"
#endif

int main() {
    return 0;
}
