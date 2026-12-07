# Over-the-Air Updates

`Updater` fetches a release over WiFi, checks every byte against its manifest, and stages it for the next boot.

## Features
- **Verified**: each file's size and SHA-256 are checked; one mismatch discards the whole download
- **Never half installed**: nothing is ready until `stage()` marks it so
- **Space checked first**: refuses a release that would not fit
- **Non-blocking**: downloads through `aiohttp`, so the event loop keeps running

## Usage

```python
updater = Updater("http://192.168.1.20:8000", current_version)
manifest = await updater.check()          # None if up to date
if manifest:
    await updater.download(manifest)      # UpdateError on any mismatch
    updater.stage(manifest)               # installed on the next boot
```

## Releases

A release is a folder of files laid out as they sit on the device, plus `manifest.json`:

```json
{"version": "1.4.0",
 "files": [{"path": "lib/corely/led.py", "size": 5120, "sha256": "..."}]}
```

Paths outside the filesystem (absolute, or containing `..`) fail the manifest check.

## Signed Releases

Give `Updater` the release key's public half and `check()` refuses any manifest it did not sign, before a single file is fetched:

```python
from corely.tls import TrustedRoots, VerifiedHttps

https = VerifiedHttps(TrustedRoots("certs"))
updater = Updater("https://releases.example.com", current_version,
	fetch=https.fetch, public_key=RELEASE_KEY)    # 32 bytes, or 64 hex characters
```

The signature is Ed25519 over the SHA-256 of the manifest's text: the version, then one line of `path size sha256` per file. It sits in the manifest as `"signature"`, 128 hex characters. A release tool signs on the host with the same module:

```python
from corely.update import sign_manifest

manifest["signature"] = sign_manifest(manifest, private_key)
```

The signed text is unambiguous because the manifest check holds every release, signed or not, to a plain form: a version and paths with no spaces or control characters, each hash exactly 64 lowercase hex characters, and each size a non-negative integer. No field can carry a line break or a separator, so one text means one manifest.

With a key, `check()` also refuses any release that is not strictly newer than the running version by `is_newer` (an unnumbered running version counts as `0.0.0`), so an old signed release cannot be served to roll a device back. There is no way to turn this off.

`is_signed(manifest, public_key)` checks one without an `Updater`. Signing makes the release trusted whoever serves it; the private key stays on the machine that publishes releases, and a new key reaches devices in a release signed by the old one.

## Version Numbers

`version_number("1.4.0+abc.123")` reads the `major.minor.patch` before any `+` as a tuple, and anything malformed as `(0, 0, 0)`. `is_newer(version, than)` compares those numbers, so `1.10.0` is newer than `1.9.9` and two builds of one number are equal.

## Installing and Rolling Back

```mermaid
sequenceDiagram
    participant Host as Release host
    participant Up as Updater
    participant Flash
    participant Boot as App boot code
    Up->>Host: GET manifest.json
    Host-->>Up: version, sizes, hashes
    loop each file
        Up->>Host: GET file
        Up->>Flash: write to staging, hash checked
    end
    Up->>Flash: stage() marks it ready
    Note over Up,Boot: reboot
    Boot->>Flash: swap staged files in, keep the old
    Note over Boot: on trial until a boot stays up
    Boot->>Flash: confirm, or restore the old
```

`Updater` stops at staging. Swapping the files in at boot, and rolling back a version that will not stay up, belong to the app, in code its releases never replace: an update must not be able to break its own way back. Install by renaming rather than copying, so a power cut mid install can resume.

## Whole Image Updates

A board that runs a frozen firmware image updates the whole image at once, into a spare slot, rather than file by file. The release is a manifest with exactly one file, the raw image, signed and versioned as above.

```python
manifest = await updater.check()
if manifest:
	await updater.download_image(manifest, slot)
```

`slot` is whatever the chip offers for the spare image: an object with a `size` and two methods, `write(offset, block)` and `read(offset, buffer)`. `download_image` streams the image into it in blocks of 4 KB (erase sized, the last one padded with `0xFF`), hashing as it goes, then reads the slot back and hashes it again, giving the event loop a turn after every block. It raises `UpdateError`, and nothing else, for a release that is not one file, an empty image, an image whose padded last block would not fit the slot (checked before anything is fetched), a body that does not match the manifest (a body longer than it says is refused before its extra bytes reach the slot), a slot that fails to write or read (the message names the slot, not the network), or a slot that does not read back as written. Booting the new image on trial, and keeping or rolling it back, belong to the chip's own boot code and the app, as with files.

## Notes
- **Plain HTTP checks integrity, not origin.** Anyone who can answer for the address can serve a matching manifest. A hosted release needs a signature, HTTPS with the certificate checked ([Signatures and Verified HTTPS](security.md)), or both.
- `UpdateError` covers an unreachable server, a bad manifest, a mismatched file and a full disk.
- `fetch` and `free_bytes` are injectable, for tests or another transport.
