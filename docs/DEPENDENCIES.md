# Dependency licenses

This file records the licenses of software used to build or distribute `smlq_sfw`. The project license in the root [`LICENSE`](../LICENSE) applies only to original `smlq_sfw` code. It does not relicense dependencies.

Versions below follow [`conan/conanfile.py`](../conan/conanfile.py), the pinned TDLib recipe, or the generated Conan lockfile. Recheck this table when a dependency version or recipe changes.

## Current dependencies

| Dependency | Version | License | Role and obligations |
|---|---:|---|---|
| `aw_tpl` | floating `[*]` | MIT | First-party coroutine and task library. Preserve its MIT notice when redistributing source or bundled copies. |
| `aw_tobus` | floating `[*]` | MIT | First-party event-bus library. Preserve its MIT notice when redistributing source or bundled copies. |
| TDLib | 1.8.71 | BSL-1.0 | Telegram client library. Its Business Source License terms apply to TDLib independently of this project’s MIT license; review the change date, additional use grant, and conversion terms before commercial redistribution. |
| fmt | 12.1.0 | MIT with permissive compiled-object exception | Formatting library. Retain the license and exception text when distributing source or notices. |
| spdlog | 1.17.0 | MIT | Logging library. Preserve the copyright and permission notice. |
| Catch2 | 3.16.1 | Boost Software License 1.0 | Test framework. It is normally a build-time dependency and is not part of the runtime image; retain its license when distributing the test dependency. |
| nlohmann-json | 3.12.0 | MIT | JSON library. Preserve the copyright and permission notice. |
| prometheus-cpp | 1.3.0 | MIT | Metrics library. Preserve the copyright and permission notice. |
| ctre | 3.11.0 | Apache-2.0 | Compile-time regular-expression library. Preserve its Apache license and any required NOTICE text when distributing it. |
| zlib | 1.3.1 | Zlib | TDLib/other transitive compression dependency. Preserve the zlib notice and do not misrepresent the origin of modified versions. |
| SQLite | 3.49.1 | Public domain (Unlicense) | The conversation database behind `core::IMemoryStore` (`infra/storage`). A separate copy from TDLib's own: its bundled SQLite is built with the `tdsqlite3_` symbol prefix, so the two never collide at link time. Preserve the SQLite blessing/notice in source or distribution documentation. |
| libcurl | 8.23.0 | curl (MIT-style) | The one HTTP transport (`infra/http`), behind `core::llm::ILLMClient` (`infra/llm`) and `core::media::ITranscriber` (`infra/speech`). Every other protocol is compiled out through the recipe's `with_*` options — on the autotools builds, which is every Linux preset and the release binary; the recipe's CMake path (`msvc-debug`) ignores those options, so a Windows binary carries the full protocol set. Preserve the copyright notice and permission statement. |
| OpenSSL | 3.3.2 | Apache-2.0 | TLS dependency (TDLib and libcurl). Pinned as a direct requirement so libcurl's `openssl/[>=3 <4]` range resolves to the one copy TDLib links. Preserve the Apache license and any upstream NOTICE material in redistributed binaries or source bundles. |
| civetweb | 1.16 | MIT | HTTP server dependency used by the metrics stack. Preserve its MIT notice. |
| CMake | 4.5.1 | BSD-3-Clause | Conan build requirement, not a runtime dependency. Its license applies to the build tool, not to `smlq_sfw` binaries. |
| libcurl's build toolchain: libtool 2.4.7, automake 1.16.5, autoconf 2.71, m4 1.4.19, gnu-config cci.20210814, pkgconf 2.5.1, meson 1.12.1, ninja 1.13.2 | as the lock pins | GPL-2.0-or-later / GPL-3.0 (the GNU four), ISC (pkgconf), Apache-2.0 (meson, ninja) | Conan `build_requires` of libcurl's recipe, which builds it with `configure` on every non-MSVC platform and offers no CMake switch ([ARCHITECTURE § What is pinned](ARCHITECTURE.md#build-and-test)). Build-time only, downloaded prebuilt, never linked into `smlq_sfw` — the same class as the compiler, so the GPL ones impose nothing on the binary. The Ninja this project builds with is the system's, not this one. |

The exact dependency graph can include additional transitive packages selected by Conan. Treat the generated lockfile as the authoritative version inventory and check each newly introduced package before release.

## Planned dependencies

These are not current project dependencies until they are added to Conan and CMake.

| Dependency | Planned license | Integration note |
|---|---|---|
| libopus, libogg | BSD-3-Clause | In-process OGG/Opus encoding for voice messages ([Voice](../todo/mvp_voice.md)). Preserve the copyright notice and the license text, and confirm both packages' source notices when they enter the lockfile. |

## License policy

MIT is suitable for original `smlq_sfw` code because it is permissive and compatible with the permissive dependencies used here. It does not override TDLib’s BSL-1.0, Catch2’s Boost Software License terms, OpenSSL’s Apache-2.0 terms, libcurl’s distinct curl license, or any other dependency license.

When adding a dependency:

1. record its SPDX identifier or authoritative license name and version here;
2. inspect the full dependency closure, including optional TLS, compression, and database components;
3. confirm whether source notices or a `NOTICE` file must ship with the binary distribution;
4. update Conan and the lockfile together;
5. check whether the dependency changes the project’s redistribution or commercial-use constraints.

## Upstream references

- [TDLib license](https://github.com/tdlib/td/blob/master/LICENSE_1_0.txt)
- [curl license](https://curl.se/docs/copyright.html)
- [SQLite copyright and public-domain dedication](https://www.sqlite.org/copyright.html)
- [fmt license](https://github.com/fmtlib/fmt/blob/12.1.0/LICENSE)
- [spdlog license](https://github.com/gabime/spdlog/blob/v1.x/LICENSE)
- [nlohmann-json license](https://github.com/nlohmann/json/blob/v3.12.0/LICENSE.MIT)
- [prometheus-cpp license](https://github.com/jupp0r/prometheus-cpp/blob/v1.3.0/LICENSE)
- [Catch2 license](https://github.com/catchorg/Catch2/blob/devel/LICENSE.txt)
