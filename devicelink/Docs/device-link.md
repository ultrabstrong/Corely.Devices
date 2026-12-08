# The Device Link

What a device and its API say to each other, and what an app needs to know about both. A product picks a header prefix (`X-Example` below) and the paths of its own API; everything else here is fixed.

## Identity

Each device makes an Ed25519 key pair once, on its first boot, from 32 random bytes, and keeps the 32 byte seed in a file (`identity.json`: `{"algorithm": "ed25519", "seed": "<base64>"}`). The private half never leaves the device. In pairing the device gives its public key (32 bytes, base64) to the app, the app registers it with the API, and the API keeps only that. Nothing secret crosses Bluetooth, and nothing the API stores can sign as a device. A wipe keeps the key: ownership moves with the device itself.

## Signed requests

Every request a device makes carries:

| Header | Value |
|--------|-------|
| `X-Example-Time` | the Unix seconds it was sent |
| `X-Example-Settings-Id` | the id of the settings the device runs (left out before it has any) |
| `X-Example-Firmware` | the firmware version the device runs |
| `X-Example-Signature` | base64 of the Ed25519 signature, under the device's key, of the SHA-256 of the message below |

```
<method>\n<path and query>\n<time>\n<settings id>\n<firmware>\n<body bytes>
```

with an empty line for a version header left out and no body bytes for a `GET`. The versions are signed so nobody in between can make a device look up to date. The API verifies the bytes it received, before parsing them, and refuses a time more than 300 seconds from its own, so a captured request cannot be sent to another path, as another method, or again once the window has passed. A refused request is `401`.

Every answer carries `X-Example-Settings-Id` (the settings the API holds for the device) and, when the device should run other firmware, `X-Example-Firmware` (the version it should run). The versions travel both ways in the same two headers, so no body changes shape for them.

## Versions

A firmware version is `major.minor.patch` followed by the build: `1.2.3+abc1234.1a2b3c` is 1.2.3 built from commit `abc1234` with content hash `1a2b3c`. Only the number before `+` is compared, as three integers of at most 9 digits; anything else (an older unnumbered build, a missing header) counts as 0.0.0. Two different builds never share a number.

The API holds three minimums, the oldest version each link still supports:

| Minimum | Checked by | Below it |
|---------|------------|----------|
| `minimum_firmware` | the API, on every signed request | the API answers as usual and announces the latest release whatever the device's automatic update setting says |
| `minimum_app` | the app, at start | the app asks to be updated and goes no further |
| `minimum_firmware_for_app` | the app, from the device's `hello` | pairing goes on; once online the app starts the device's update |

`GET /api/v1/versions` answers them to anyone, without signing in, with the latest published firmware: `minimum_firmware`, `minimum_app`, `minimum_firmware_for_app`, `latest_firmware`.

## Firmware updates

The API serves one release at a time at `/firmware/` on its own host: `manifest.json` (`version`, `files`, each with `path`, `size` and `sha256`, and `signature`) and the files it lists. It announces a version to a device when:

- **someone started an update** for that device: that version, until the device's own header says it runs it;
- **the published release is newer** than what the device runs, and either automatic updates are on for it or it runs below `minimum_firmware`. A release is never announced to a device running the same or a newer number, so an automatic update never goes backwards.

After an answer announcing a version it does not run, the device fetches `https://<the API's host>/firmware/manifest.json` over verified HTTPS, refuses it unless its version is the one announced, newer than its own, and signed by the release key built into the firmware (Ed25519 over the SHA-256 of the manifest's text: the version, then one line per file of path, size and hash), then downloads, checks and installs it, and keeps it only once it has proved itself. The signing and checking of manifests is Corely.MicroPython's `corely.update`.

## Upgrade path (frozen)

Getting onto the right version never depends on versions. **New fields and new messages may be added. What is listed here never changes meaning and never goes away**, and every side ignores fields it does not know.

1. The setup messages and their fields ([setup protocol](setup-protocol.md), Frozen messages). Refusing an API address outside a product's allowed hosts does not change a message: a refusal is the usual `ok` false with `error`.
2. The signed request: the four headers, the message format and the signature, and the two answer headers.
3. The release: `/firmware/manifest.json` with `version`, `files` (`path`, `size`, `sha256`) and `signature`. A release key changes only through a release signed by the old one.
4. `GET /api/v1/versions` and its four fields.

Raising a minimum never stops a device from reporting or fetching an update; it only makes the update compulsory. `conformance/cases.json` records each of these, and every implementation's tests replay it.
