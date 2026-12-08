# The device link as its own library

**Status:** released as Corely.DeviceLink 1.0.0, Corely.DeviceLink.MicroPython 1.0.0 and Corely.DeviceLink.Dart 1.0.0. Bellwether's adoption is tracked in Bellwether's own plans.

## Why

Bellwether built signed device requests, versions in both directions, signed updates, minimum versions and a frozen Bluetooth setup protocol across its firmware, API and app. None of that is about sensors. Lifting it out now, while Bellwether is the one consumer, means the second product starts from a library instead of tearing the first apart. The rule that keeps it honest: only what Bellwether already uses goes in.

## Layout

| Path | Holds |
|------|-------|
| `Docs/` | the spec (`device-link.md`, `setup-protocol.md`), conformance, one page per implementation |
| `conformance/cases.json` | the cases every implementation replays |
| `Corely.DeviceLink/`, `Corely.DeviceLink.UnitTests/`, `Corely.DeviceLink.slnx` | the .NET package and its tests |
| `micropython/devicelink/`, `micropython/tests/`, `micropython/package.json`, `micropython/deps.json` | the MicroPython package, its tests, its `mip` manifest, its pinned Corely.MicroPython |
| `dart/` | the Dart package and its tests |
| `scripts/` | release and version checks, the MicroPython build, fetching pinned dependencies, the comment check |

## Packages

| Package | Contents | Published as |
|---------|----------|--------------|
| `Corely.DeviceLink` 1.0.0 | Ed25519 as a Corely.Security provider, device keys, headers, the signed message and request, version numbers and minimums, the versions answer, the release folder, the announcement rule | NuGet, Trusted Publishing, tag `Corely.DeviceLink-v1.0.0` |
| `Corely.DeviceLink.MicroPython` 1.0.0 | `devicelink.identity`, `devicelink.request`, `devicelink.setup`; depends on Corely.MicroPython 1.3.0 for Ed25519, signed manifests and Bluetooth | GitHub release with src and mpy zips, tag `Corely.DeviceLink.MicroPython-v1.0.0` |
| `Corely.DeviceLink.Dart` 1.0.0 | the setup client and its answers, version numbers and the versions answer | GitHub release; git dependency on `dart/` at tag `Corely.DeviceLink.Dart-v1.0.0` |

Signed manifests stay in Corely.MicroPython (`corely.update`), which already does them on the device and in release tools; this library documents them and pins their path and fields.

## Testing

Each implementation runs `conformance/cases.json` in CI: the MicroPython device answers every frozen setup message exactly and signs every recorded request exactly; the .NET side builds and verifies every recorded request, reads every version and makes every recorded announcement; the Dart client sends every frozen request and reads every answer. CI has one job per language plus the comment check and the version report.

## Bellwether adopts it

After the three releases:

1. **API** (`domain/`, `web/`): add `Corely.DeviceLink` to `Directory.Packages.props` and the domain project. Delete Bellwether's `Ed25519SignatureProvider.cs`, `DeviceKeys.cs`, `FirmwareReleases.cs` and `VersionNumber` (keep `MinimumVersions` as Bellwether's values in a `Corely.DeviceLink.Versions.MinimumVersions`), and use the library's types. `DeviceLinkService` builds a `SignedRequest`, uses `SentAt` and `Message`, and `FirmwareAnnouncement.For`. The endpoints read headers through `DeviceLinkHeaders("X-Bellwether")`. The versions endpoint answers `VersionsAnswer.From`.
2. **App** (`mobile/`): depend on `corely_device_link` through git at its tag. `version.dart` keeps `appVersion` and re-exports the library's version functions; `setup_client.dart` wraps the library's `SetupClient`, turning `SetupException` into Bellwether's `Result`, and keeps Bellwether's own messages (`reading`, `log`, `settings`, `get_settings`).
3. **Firmware**: vendor Corely.MicroPython 1.3.0 and Corely.DeviceLink.MicroPython 1.0.0 the way Corely is vendored today. `identity.py` becomes the library's `Identity` plus `read_mac`; `api.py` signs through `signed_headers` and reads answers through `answer_versions`, keeping Bellwether's report body; `setup.py` keeps only Bellwether's messages in a subclass of the library's `SetupProtocol`, and `SetupMode` comes from the library.
4. Everything stays byte identical on the wire: Bellwether's `Docs/contract-cases/upgrade-path.json` is unchanged and still passes, alongside its own tests.

## Precedents

| From | Taken |
|------|-------|
| Corely.IAM | the solution and projects at the repository root (`.slnx`), `<Version>` in each csproj, one tag per package `<PackageId>-v<Version>` and one tag pattern (`Corely.DeviceLink*-v*`) in `release.yml`, `release-package.sh` and `check-package-versions.sh`, NuGet Trusted Publishing from `release.yml`, `RebuildAndTest.ps1` running test projects one at a time after a memory check, `.claude/settings.json` and `.claude/rules/no-comments.md`, the Plans folders and the rule that a plan moves to Completed in the push that ships it, the Docs index template, the GitHub settings: public, MIT, secret scanning with push protection, vulnerability alerts, rebase merges off, the `master` ruleset (no deletion or force push, pull requests with one code owner approval, admin bypass) and the `release-tags` ruleset |
| Corely.Security | `.editorconfig`, `.csharpierrc.json`, `global.json` (Microsoft.Testing.Platform), `.config/dotnet-tools.json`, the test project's packages, `CONTRIBUTING.md`, the LICENSE |
| Corely.MicroPython | the MicroPython package shape (`devicelink/`, `tests/` with a harness, `package.json` for `mip`, `__version__`), mpy-cross compile check, release zips, `.gitattributes` |
| Bellwether | the comment check (`scripts/no_comments.py`), the coverage rule test, the conformance fixture idea |

Deliberate departures:

- **Three languages under one roof.** The .NET part sits at the root as in Corely.IAM; the MicroPython and Dart parts each live in their own folder (`micropython/`, `dart/`), since a repository has one root.
- **A comment check in CI.** The other Corely repositories rely on the Claude rule alone; with three languages in one repository a check that every language passes is cheaper than reviewing for it.
- **Corely.MicroPython comes from a pinned tag** (`micropython/deps.json`, fetched by `scripts/deps.py`) rather than being vendored, because this repository only needs it for tests and `mip` resolves it for boards.
- **Dart is not published to pub.dev.** There is no Dart precedent in the suite; a git dependency at a tag keeps the release in this repository, as `mip` does for MicroPython.
- **No `Directory.Packages.props`.** Corely.IAM has none; DocsToData's central package management is an application's choice.

## As built

- `SetupProtocol` requires `allowed_hosts`: `device_url` refuses an API address whose host and port, compared without case, are not on the list, and an empty list refuses every one (security review: fail closed). The spec names setup mode as the trust boundary until an account signed pass and encrypted Bluetooth.

## Owner actions

- nuget.org: a Trusted Publishing policy for repository `ultrabstrong/Corely.DeviceLink`, workflow `release.yml`, package scope `Corely.DeviceLink*`, as for the other Corely packages. Until it exists the NuGet push fails.
