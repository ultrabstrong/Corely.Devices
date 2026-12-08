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

## Security

Setup mode from the button is a trust boundary of its own. It starts only from a button held on the device, lasts a few minutes, and accepts the first phone that connects; nothing on the link proves who that phone is, and on a device without Bluetooth pairing the messages travel unencrypted (the device key does not: only its public half is sent). Two things narrow what a stranger in range could do: the WiFi and API address are held until a report has gone through with them, and a device takes no API address outside the hosts its product lists, so the list is never optional.

A locked device trusts only a pass. The challenge ties a pass to one connection, so a pass read off an unencrypted link is useless on any other, and only the API, for the owner's signed in account, makes one. Encrypted Bluetooth is the next step.
