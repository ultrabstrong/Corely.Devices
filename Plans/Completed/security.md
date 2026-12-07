# Signatures, signed updates and verified HTTPS

Status: released as 1.2.0 (`Corely.MicroPython-v1.2.0`): `corely.signature`, signed `corely.update` releases and `corely.tls`. 1.3.0 added whole image updates on top.

A product built on Corely needed releases a device can trust whoever serves them, HTTPS checked against roots the device carries, and a signing key per device. Each was written there first and is generic, so it moves here.

## What it adds

1. `corely.signature`: `Ed25519SignatureProvider` (`create_keys`, `public_key`, `sign`, `verify`) and a pure Python `sha512`, since micropython-lib has no Ed25519 and the stock firmware no SHA-512. Named after Corely.Security's signature providers; bytes in and out, no key stores or base64, which a microcontroller does not need. Keeps the last private key expanded so repeat signing costs one scalar multiplication. Checked against RFC 8032 and `hashlib`, and a source scan forbids what MicroPython lacks (`int.bit_length`, `bytes.hex`, `bytes.fromhex`, keyword `to_bytes`/`from_bytes`). The first device run found `bit_length` missing.
2. `corely.update`: `Updater(public_key=...)` refuses an unsigned or wrongly signed manifest in `check()`, before any download. `manifest_text`, `manifest_digest`, `sign_manifest` (host side release tools), `is_signed`, `version_number` and `is_newer`.
3. `corely.tls`: `TrustedRoots` (one DER per root, one `load_verify_locations(cadata=...)` call each, since a PEM bundle and concatenated DER both fail on the device) and `VerifiedHttps` (request and chunked fetch). `TlsError` and `HttpStatusError` are `OSError`s so `Updater` reports them as `UpdateError`.

## From the security review

- A signed `Updater` refuses any release not strictly newer than the running version, so an old signed release cannot roll a device back.
- The manifest check holds every field to a plain form (no spaces or control characters in the version or paths, lowercase 64 character hashes, non-negative integer sizes), so the signed text has one reading.
- `VerifiedHttps` never follows a redirect: micropython-lib's `aiohttp` follows 301 to 303 itself, resending method, body and headers, even to plain HTTP. The second connection is stopped before it is made and any 3xx is an error.

## Measured on a Pico 2 W

Ed25519 key expansion 0.8 s, sign 1.1 s, verify 1.1 s; a TLS request about 2.3 s. Signing then TLS without `gc.collect()` between failed with `ENOMEM`. The certificate check refuses a wrong host name and an untrusted signer.

## Left

- Release 1.2.0 (tag on the owner's say-so), then move this plan to Completed.
