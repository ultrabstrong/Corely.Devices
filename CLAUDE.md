# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Part of the Corely suite: reusable code for small connected devices. `c/` holds the portable C components and their platform ports, `micropython/` is Corely.MicroPython, and `devicelink/` is the device link protocol with its .NET, MicroPython and Dart implementations. `rig/` drives real boards over Bluetooth (`rig/README.md`). `micropython/CLAUDE.md` and `devicelink/CLAUDE.md` hold the rules for those folders; this file holds the rules for the repository and for the C code.

Corely is reserved for reusable packages: product code and product names stay out of it.

## Releasing

One tag releases one package, `<PackageId>-v<Version>`, and the tag's version must equal the package's own:

| Package | Version in | Workflow |
|---|---|---|
| `Corely.MicroPython` | `micropython/package.json` and `micropython/corely/__init__.py` | `micropython-release.yml` |
| `Corely.DeviceLink`, `Corely.DeviceLink.MicroPython`, `Corely.DeviceLink.Dart` | as `devicelink/CLAUDE.md` lists | `devicelink-release.yml` |
| `Corely.Devices.C` | `c/VERSION` | `c-release.yml` |

- Tags are pushed only with the owner's say-so, one at a time, each release run finished before the next. Tag an explicit commit SHA that is already on the remote.
- The nuget.org Trusted Publishing policy for `Corely.DeviceLink` names this repository and `devicelink-release.yml`; renaming that file breaks publishing until the policy is changed on nuget.org.
- `mip` installs from this repository at a tag, so it stays public.

## The C code

`./scripts/check.ps1` runs every check in the `scripts/docker/host` image; CI runs the same script. `./scripts/check_ports.ps1` builds the core with ESP-IDF and the Pico SDK. Run both before committing C.

**Layers.** `scripts/check_layers.py` enforces them.
- The core (`c/src`, `c/include`, `c/port/include`, `devicelink/c`) includes only `stdint.h`, `stdbool.h`, `stddef.h`, `string.h` (the `mem` functions only), `limits.h`, `corely/` headers and vendored third party headers. `c/src/fmt/fmt.c` alone may also include `stdio.h` and `stdarg.h`, for `vsnprintf`; `fmt.h` and `c/src/log/log.c` may include `stdarg.h`, for `corely_fmt_cut_v` and `log`'s printf style message.
- A port (`c/ports/<platform>`) includes its SDK and `corely/port/`, never another port and never an application.
- No SDK header ever reaches the core.

**Standard.** BARR-C:2018 except section 2.2 (comment content, which the no comments rule replaces) and with 100 character lines; we never claim full compliance. `.clang-format` holds the layout: 4 spaces, Allman braces, braces always.

**Names.** Public functions `corely_<component>_<verb>`, types `corely_<name>_t`, constants and macros `CORELY_<NAME>`, include guards `CORELY_<COMPONENT>_H`, static functions without a prefix, verb first.

**Objects.** A component is a struct the caller owns, filled by an `init` from a `const` config. No hidden globals in the core.

**Errors.** Every function that can fail returns `corely_status_t`, marked `CORELY_MUST_CHECK`, with results through out parameters. Input from outside is checked and answered with a status, never asserted on.

**Memory.** No `malloc`, `calloc`, `realloc` or `free` in the core: `scripts/check_banned.py` scans the source and runs `nm` over the built archive. Every buffer is a static array whose size is a named constant. Byte data travels as `corely_bytes_t`. Never `strcpy`, `strcat`, `sprintf`, `strtok`, `atoi` or `gets`; formatting goes through `corely_fmt`.

**Numbers and time.** Fixed width types. Monotonic time is `uint32_t` milliseconds compared through `corely_ms_since`. No `double`; `float` only in sensor maths.

**Compiler flags.** `sources.cmake` holds them, with `-Werror`, and lists every core source by name (no globs, since ESP-IDF reads it in script mode); `scripts/check_sources.py` fails when the list and `c/src` disagree. Vendored code under `c/third_party/` builds with its own warnings, keeps its comments, and gets a row in `c/third_party/README.md`.

**Tests.** Unity, host first, with hand written fakes of each port; AddressSanitizer and UndefinedBehaviorSanitizer on every host run. Test names read `test_<function>_<expected>_for_<input>`. Every public function has a test (`scripts/check_public_tests.py`), line coverage of the core stays at or above 90% (`scripts/check_coverage.py`), and every parser of outside input gets a libFuzzer target in `c/fuzz/`, its seed corpus kept in `c/fuzz/corpus/<target>/`. `json` is also checked against Python's `json` on thousands of generated inputs (`scripts/json_differential.py`); ours refuses what RFC 8259 or UTF-8 refuse, including the lone surrogates, NaN and Infinity that Python takes. No test reads the wall clock.

**clang-tidy** runs bugprone, clang-analyzer, misc, performance and `readability-function-size` (60 lines, 4 levels). One check is off, for a stated reason: `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` asks for the Annex K `_s` functions, which neither newlib nor glibc provides, and bounds are checked before every `memcpy` instead.

## Conventions

- No comments, anywhere, in any language (`.claude/rules/no-comments.md`); `scripts/no_comments.py` finds any and CI runs it.
- No dashes as punctuation in anything written: use a colon, a comma, parentheses or a new sentence.
- Plans live in each package's `Plans/{New,InProgress,Completed}/`; a plan moves to `Completed/` in the push that ships it.
