# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Part of the Corely suite. The device link protocol in one repository: the spec in `Docs/`, the shared conformance cases in `conformance/cases.json`, and three implementations that must stay in step: `Corely.DeviceLink` (.NET, for the API), `micropython/devicelink` (for the device) and `dart/` (for the app). See `README.md` for what it does and `Docs/index.md` for usage.

Only what a product already uses goes in. Product specifics (readings, alerts, a product's settings document, sensors) stay in the product.

## Build and test

```powershell
.\RebuildAndTest.ps1
```

Formats with CSharpier, rebuilds, runs the .NET tests one project at a time after waiting for 2 GB of free memory, fetches the pinned Corely.MicroPython into `.deps/` and runs the MicroPython tests, compiles them with mpy-cross, checks `micropython/package.json`, runs `dart analyze` and `dart test`, and checks for comments. Run it before committing. Dart comes with Flutter; put its `bin` on `PATH` first.

## The conformance cases

A change to the device link starts in `conformance/cases.json`, then each implementation follows. The frozen upgrade path (`Docs/device-link.md`) never changes: a case may be added, never changed or removed. The signatures in it are real Ed25519 signatures from the seed in the file.

## Releasing

One tag releases one package: `<PackageId>-v<Version>`, where the version is exactly the package's own:

| Package | Version in | Released to |
|---------|------------|-------------|
| `Corely.DeviceLink` | `<Version>` in `Corely.DeviceLink/Corely.DeviceLink.csproj` | nuget.org through Trusted Publishing (OIDC) |
| `Corely.DeviceLink.MicroPython` | `version` in `micropython/package.json` (and `__version__`) | a GitHub release with the source and compiled zips; `mip` installs from the tag |
| `Corely.DeviceLink.Dart` | `version` in `dart/pubspec.yaml` | a GitHub release; apps depend on the tag through git |

```powershell
git tag Corely.DeviceLink-v1.0.0 <sha>
git push origin Corely.DeviceLink-v1.0.0
```

- `devicelink-release.yml` (in the repository's `.github/workflows/`) fails unless the tag names one of them and its version equals the package's, then tests and publishes that one. A version already on nuget.org fails the push rather than being skipped.
- Tags are pushed only with the owner's say-so, one at a time, each release run finished before the next.
- Before tagging, `Plans/InProgress/` is empty: a plan there is finished or moved back to `Plans/New/` first.
- `scripts/check-package-versions.sh` runs in CI and reports any package changed since its own last tag without a version bump. It never fails the build.
- The nuget.org Trusted Publishing policy is bound to Corely.Devices and `devicelink-release.yml`; renaming the file breaks publishing until the policy is updated.

## Conventions

- No comments, anywhere, in any language (the repository's `.claude/rules/no-comments.md`); the repository's `scripts/no_comments.py` finds any and CI runs it.
- No dashes as punctuation in anything written.
- Every public function has a test (the MicroPython coverage test enforces it there).
- The MicroPython code follows Corely.MicroPython's device rules: asyncio, nothing blocks the loop, no CPython only methods (`int.bit_length`, `bytes.hex`, `bytes.fromhex`), long lived objects made before heavy work.

### Plans

Implementation plans live in `Plans/`. When the work ships, its plan moves to `Plans/Completed/` in the same push, with a status line saying what was released and an "As built" section for anything that turned out differently.

## Documentation

`Docs/` describes how the current version works, in the house style of the Corely libraries: a short orienting paragraph, then examples or a table. No version numbers of this library, no references to `Plans/`, no dashes as punctuation.
