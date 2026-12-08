# Bluetooth

A Nordic UART Service in both roles, built on `aioble`. `BleUartPeripheral` advertises and serves a phone or another board; `BleUartCentral` connects out to a peripheral.

## Features
- **Off the shelf apps**: the Nordic UART UUIDs are what nRF Connect and Serial Bluetooth Terminal recognise
- **States as Actions**: advertising and connected each drive an Action
- **Whole lines**: writes split by a small MTU are joined back into lines
- **Confirmed sending**: `send()` queues; each piece goes out as an indication the phone confirms before the next
- **A fresh start per connection**: nothing queued, half received or written by an earlier phone reaches the next one
- **A stuck stack is noticed**: an indication that times out ends the connection, and two in a row call `on_stuck`

## Usage

```python
peripheral = BleUartPeripheral(
    name="Pico",
    on_line=lambda line: peripheral.send("Echo: " + line + "\n"),
    advertising_action=onboard.blinking(500),
    connected_action=onboard.steady(),
)
asyncio.create_task(peripheral.run())
```

`on_write` receives each write's bytes as they arrive; `on_line` receives text lines without their endings. A line ends at a newline or a pause (`line_pause_ms`), because terminal apps differ on sending one. A pause never cuts a line while writes are still waiting to be read. A protocol whose lines always end in a newline passes `line_pause_ms=None`, so a slow line is never cut in two. A line longer than `max_line_bytes` (1024 by default) is cut to that length and still ends at its newline or pause; the bytes past the limit are dropped as they arrive, so a peer that never ends a line cannot use up the board's memory.

`send()` returns `False` when nothing is connected, or when the reply would take more than 16 KB of queue, which ends the connection instead.

## Why indications

The board's Bluetooth stack gives no signal when a notification has left, so a long reply sent as notifications fills its buffers. On the Pico W, BTstack then copies every further piece to the heap with no limit, keeps them after the phone has gone, and stops sending after the next connection (micropython#12801). On the ESP32, NimBLE drops a piece it has no room for without saying so. An indication is confirmed by the phone, so `send()` has one piece in flight at a time and the stack never queues blind. The cost is speed: about one piece every two connection intervals, a few KB a second, which is plenty for messages.

## A stuck stack

An exception inside aioble's Bluetooth handler switches Bluetooth off until the board restarts, with only a printed message. `guard_irq(on_error)` wraps the handler so the exception reaches `on_error` instead:

```python
from corely.ble_peripheral import guard_irq

guard_irq(lambda e: log.error("Bluetooth handler failed: %r", e))
```

Call it once, after `aioble` is imported. Pair it with `on_stuck`, which a product points at a clean restart: `ble.active(False)` can block longer than the watchdog allows, and does not free what the stack holds.

## Message Sizes

| Setting | Default | Meaning |
|---------|---------|---------|
| `rx_size` | 128 | the most bytes one write can carry |
| connection MTU | 23 | what the phone negotiated; `send()` splits to MTU minus 3, never past 244 bytes |

A phone writes 20 bytes at a time unless it negotiates more, so a WiFi password usually arrives in pieces.

## Notes
- **No pairing on the stock Pico W firmware.** It lacks `gap_pair` and `gap_passkey`, so the link is unencrypted. Anything that needs a lock builds one in the app, such as a code shown on a screen.
- `peripheral.disconnect()` drops the connected central; advertising resumes after.
- One connection at a time. Writes from any other connection are ignored.
- 244 bytes is the most a piece carries on any MTU: BTstack before 1.8.3 breaks on longer notifications over the Pico W's radio (bluekitchen/btstack#740).
- `BleUartCentral` subscribes to indications when the peripheral offers them, notifications otherwise.
- `aioble.advertise()` returns `None` when advertising is stopped from outside, and `run()` stands down cleanly when it does.
- `BleUartCentral` has run its scanning path on hardware; connecting needs a second device to verify.
