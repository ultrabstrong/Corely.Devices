# Signatures and Verified HTTPS

`Ed25519SignatureProvider` signs and verifies with Ed25519; `TrustedRoots` and `VerifiedHttps` make HTTPS requests that check the server's certificate against roots the device carries.

## Features
- **Ed25519 on the stock firmware**: micropython-lib has no Ed25519 and the stock firmware has no SHA-512, so both are here, checked against RFC 8032 and `hashlib`
- **Fast repeat signing**: the provider keeps the last private key expanded, so each further signature is one scalar multiplication
- **Roots shipped with the firmware**: one DER file per root, loaded once into one TLS context, as phones and browsers do
- **Host name checked**: a certificate for another name or from an untrusted signer is refused
- **Non-blocking**: requests go through `aiohttp`

## Signing

```python
from corely.signature import Ed25519SignatureProvider

provider = Ed25519SignatureProvider()
public, private = provider.create_keys()       # 32 bytes each; keep private on the device
signature = provider.sign(message, private)    # 64 bytes
provider.verify(message, signature, public)    # True or False, never raises
```

Sign a SHA-256 digest rather than a long message: the SHA-512 inside Ed25519 is pure Python, so a 32 byte digest keeps it to one block.

## Verified HTTPS

```python
from corely.tls import TrustedRoots, VerifiedHttps

https = VerifiedHttps(TrustedRoots("certs", extra="extra-root.der"))
status, headers, body = await https("POST", "https://api.example.com/x", b"{}", {"Content-Type": "application/json"})
await https.fetch("https://api.example.com/big.bin", sink)    # sink(chunk) for each piece
```

- `TrustedRoots(folder, extra=None)` loads every `.der` file in the folder, then the extra file if there is one; a missing extra is skipped.
- Plain `http://` is refused with `TlsError`; `fetch` raises `HttpStatusError` (with `.status`) for anything but 200. Both are `OSError`s, so `Updater` reports them as `UpdateError`.
- **Redirects are never followed.** micropython-lib's `aiohttp` follows a 301, 302 or 303 by itself, sending the same method, body and headers to the new address, even a plain `http://` one. `VerifiedHttps` stops that second connection before it is made, and treats any 3xx answer as `HttpStatusError`, for requests and fetches alike.
- `https.fetch` fits `Updater`'s `fetch` argument.

## Measured on a Pico 2 W

| Step | Time |
|------|------|
| Expanding a private key (once) | 0.8 s |
| Signing | 1.1 s |
| Verifying | 1.1 s |
| A request with its TLS handshake | about 2.3 s |

Signing leaves big integers behind: run `gc.collect()` after signing and before opening a TLS connection, or the handshake can fail with `ENOMEM`.

## Notes
- The stock `RPI_PICO2_W` MicroPython 1.27 build has no Bluetooth pairing (`ble.config(bond=..., le_secure=...)` is refused, `gap_pair` is absent), so a Bluetooth link to the board is unencrypted unless the firmware is built with pairing enabled or the messages are encrypted.
- `create_keys()` uses `os.urandom`, the hardware random source on the device.
