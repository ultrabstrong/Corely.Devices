# The Setup Protocol

What an app and a device say over Bluetooth while the device is in setup mode. The device advertises with the Nordic UART service (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`); the app writes to RX and subscribes to TX, which sends indications: the phone confirms each piece before the next leaves, so a long answer never overruns the board's Bluetooth stack. Each message is one JSON object on one line ending in a newline; a phone may split it across writes and the device reassembles it. One write carries at most 512 bytes (`RX_MAX_BYTES`), and so does one line. A line ends only at its newline, however long its writes take to arrive; a longer line is cut to 512 bytes, so it reads as garbled and is answered as one. An answer to a message too garbled to read has no `op`, and the app takes it as the answer to its oldest waiting message. The device answers every message with one line:

```json
{"op": "<the op>", "ok": true, ...}
{"op": "<the op>", "ok": false, "error": "what was wrong"}
```

## Request ids

An app may number its messages: `"id"`, a whole number from 1 to 255 that it counts up and wraps. The device puts the same `id` in the answer, and the app matches answers by it, so an answer that arrives late is never taken for the answer to a later message. With an `id`:

- `hello` adds `"link": 2`, the version of this protocol the device speaks. A device that answers without `link` speaks version 1 and matches nothing by id.
- A refusal adds `code`, one of `locked`, `button_only`, `ending`, `unknown_op`, `bad_message` or `refused` (any other error). The app decides what to say from the code; `error` is for the log.
- The same `id` and `op` again on the same connection gets the same answer, without doing the work a second time. An app that lost an answer to a dropped write sends the message again unchanged.

Messages without an `id` are answered exactly as before (`request_ids` in the conformance cases).

An app tells three kinds of failure apart and treats them differently. A **lost link** (the connection drops, or a write fails) fails every waiting message at once; the app connects again and starts over with `hello`. A **silent device** (no answer in time) is the same, after the timeout. A **refusal** (`ok: false`) is the device's answer and is never retried as it stands. Only a refusal ever says the device said no.

## Frozen messages

| `op` | The app sends | The device answers with |
|------|---------------|-------------------------|
| `hello` | nothing more | `mac`, `public_key`, `algorithm`, `fw`, `board`, `paired`, `settings_id` |
| `networks` | nothing more | `networks`: up to 12 found when setup mode began, strongest first, each `ssid`, `rssi` (dBm) and `open`; hidden networks, WiFi Direct ones (`DIRECT-`) and appliance hotspots (`[`) left out |
| `wifi` | `ssid` (1 to 32 characters), `password` (up to 63) | nothing more; held, not saved, until the device has reported with it |
| `device_url` | `url`, starting `https://` | nothing more; a trailing `/` is added when missing. The device takes only its product's own API hosts: the URL's host and port, compared without case, must be exactly one on its list, and a device with an empty list takes none |
| `connect` | nothing more | `online`: `step`, `reason`, `error`; the device goes online now while the phone stays connected |
| `status` | nothing more | `wifi`, `ip`, `paired`, `settings_id`, `last_report`, `online` |
| `check_in` | nothing more | `started`: whether a report began now; refused on a device that cannot report yet |
| `done` | nothing more | nothing more; the device leaves setup mode |
| `cancel` | nothing more | nothing more; the device drops what it was holding and leaves setup mode |

A product adds its own messages beside these (live readings, its settings document, its log). Setup is never refused for an old firmware: an old device is set up, gets online, and is then updated.

## A paged log

A product that keeps a log hands it over a page at a time, so no answer is longer than `max_reply`:

| `op` | The app sends | The device answers with |
|------|---------------|-------------------------|
| `log` | `lines` (1 to 60; 30 if left out), `before` (left out for the newest page) | `lines`: up to that many, as many as fit, oldest first; `next`: what to send as `before` for the page before this one, or null when there is nothing older |

`before` means nothing to the app: it sends back the `next` it was given. A line written while the app reads moves no page, and a page whose lines the device has since dropped answers no lines and a null `next`. A line too long for a page is cut. A device that answers without `next` does not page, and its answer is all there is (`log_pages` in the conformance cases).

## Setup mode

Setup mode ends at:

- `done` or `cancel`;
- a minute with no message and no phone connected;
- 3 minutes with no message while a phone stays connected: long enough to switch apps for a password, short enough that a connection the device never saw close cannot hold it open for long;
- 10 minutes in all.

From then until the device has dropped the phone, about half a second, every message answers `setup mode is ending` (`ending_error`), so nothing can be staged or unlocked while it closes.

A locked connection that has not shown a pass within 30 seconds (`locked_connection_s`) is dropped, so a phone that only looks cannot keep the owner out.

An app with its link open says something, `status` will do, every 20 seconds while it runs. The numbers are `setup_timing_s` in the conformance cases. Nothing is committed until it works: `wifi` and `device_url` are saved only once the device has reported with them.

## Nearby passes

A paired device can also listen without its button being held, **locked**: it answers `hello`, `nearby`, `done` and `cancel`, and every other message with the error `needs a nearby pass`. A locked `hello` adds `challenge`, 16 random bytes as 32 lowercase hex digits, new at every `hello`.

The app takes the challenge to the product's API, which checks that the signed in account owns the device and answers with a pass: `mac`, `challenge`, `expires` (Unix seconds, at most 600 seconds ahead) and `signature`, Ed25519 over the SHA-256 of the UTF-8 message `nearby\n{mac, lowercase}\n{challenge}\n{expires}`, Base64-encoded, as device requests are signed. The app sends it as `{"op": "nearby", "pass": {...}}`.

The device checks, in this order, that it knows its owner's key and the time, that the pass names its own MAC, that it carries the challenge this device gave last, that it has not expired, that it lasts no longer than 600 seconds, and that the owner's key signed it, and answers each failure with its own error (`nearby_pass` in the conformance cases). A pass that checks out unlocks this connection for every message, except those the product keeps for its button (`kept_from_pass` in MicroPython, such as `wifi` and `device_url`), which answer `this needs the button held on the device` (`kept_from_pass_error`); its challenge is spent. When that connection drops, the device locks again at once, before it advertises again, and drops anything the connection staged: the next phone brings its own pass.

The owner's key is the product's choice: the device learns its public half from the API, over verified HTTPS, in the `{prefix}-Nearby-Key` answer header (`nearby_key_header`). `NearbyPass.Sign` in .NET makes a pass, `check_nearby_pass` in MicroPython checks one, and `SetupClient.nearby` in Dart sends one.

## Sealed sessions

Link 3 seals the conversation. The app sends `hello` with an `id` and `share`, a fresh X25519 public key for this connection: 32 bytes in Base64. The device answers with `"link": 3`, `max_request` (512) and `max_reply` (1024), the most plaintext it takes in a request and sends in an answer, its own fresh `share`, a `challenge` (the same 16 random bytes a locked `hello` gives, which also serves a nearby pass), and `session`: Ed25519 by the device's key over the SHA-256 of the UTF-8 message `session\n{challenge}\n{app share}\n{device share}`, the shares in Base64 as sent, itself in Base64. The app checks `session` against the device's public key it got from the product's API for this MAC, never against the `public_key` in the answer, and drops the connection if it does not check out: there is no trust on first use.

Both sides then take BLAKE2b-512, unkeyed, of the X25519 shared secret followed by the 32 byte SHA-256 of that message. The first 32 bytes are the key for what the app sends, the last 32 for what the device sends, so the two directions never seal under one key. A share whose shared secret is all zeros is refused (`share is not usable`), and so is a malformed share or a share without an `id` (`refused_hello` under `sealed` in the conformance cases).

Every later line, both ways, is sealed: the Base64 of an 8 byte big-endian counter, the ChaCha20-Poly1305 (RFC 8439) ciphertext of the JSON line without its newline, and the 16 byte tag, then a newline. The nonce is four zero bytes then the counter, and there is no associated data. Each direction counts from 1 and only up. A side that reads a line that does not open, or whose counter is not above the last it accepted, drops the connection without answering. A sealed request holds at most `max_request` bytes of plaintext, so its line is at most 717 bytes with the newline; an answer holds at most `max_reply`, at most 1,401 bytes. An unsealed line stays at 512 bytes. A `hello` inside a sealed session answers as any `hello` and opens no new session. Since every sealed `hello` carries a `challenge`, it no longer says the device is locked: the app asks `status`, which a locked device refuses with the code `locked`.

An app without `share` gets the unsealed protocol exactly as before, so an old app still sets up a new device. An app that seals never sends WiFi or anything else private to a device that answers without a session it can check. The conformance cases pin the keys, shares, signature, both derived keys and sealed lines in each direction, and every line a receiver drops (`sealed`); `scripts/sealed_cases.mjs` makes them with Node's own cryptography, independent of every implementation it checks.

## Security

Setup mode from the button is a trust boundary of its own. It starts only from a button held on the device, lasts a few minutes, and accepts the first phone that connects; nothing on the link proves who that phone is. Without a sealed session the messages travel unencrypted (the device key does not: only its public half is sent). Two things narrow what a stranger in range could do: the WiFi and API address are held until a report has gone through with them, and a device takes no API address outside the hosts its product lists, so the list is never optional.

A sealed session keeps what crosses the link private and unchanged, and the signed shares prove to the app that it speaks to the device the API knows, not to something in between. It does not prove who the phone is: the button, and on a locked device the pass, still decide that. There is no Bluetooth link layer pairing; a device with no screen or keypad could only do Just Works, which stops no active attacker.

A locked device trusts only a pass. The challenge ties a pass to one connection, so a pass read off the link is useless on any other, and only the API, for the owner's signed in account, makes one.
