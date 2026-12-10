# The Rig

Drives a real board over this PC's Bluetooth, as a phone would, and checks the device link's behaviour on the air: long messages, phones that vanish, tampered, replayed and reordered lines, a refused bonding request, resets and stalls in the middle of a session. It knows nothing of any product.

```
pip install -r rig/requirements.txt
cd rig
python -m corely_rig --product <module> --prefix <name>               # every scenario
python -m corely_rig --product <module> --prefix <name> --soak 1000   # the quick ones, over and over
```

`--prefix` is how the board's Bluetooth name starts. `--product` is a module the product supplies:

| Function | Does |
|---|---|
| `public_key()` | the device key the API holds for this board, in Base64, or None to take the one the board gives |
| `async unlock(link)` | unlocks a link on a listening board, usually with a nearby pass for `link.hello["challenge"]` |

It may also have `SCENARIOS`, a tuple of `async` functions that take the `Rig`, for what only that product does. They run first: the last two of the rig's own crash the board on purpose, and a product that stops its normal work after many crashes may do so then.

The board must already be paired and listening, and run an image whose USB console answers these keys:

| Key | Does |
|---|---|
| `s` | prints `heap <bytes>`, the lowest free heap so far |
| `k` | crashes |
| `h` | stalls with interrupts off |

After a crash or a stall the console must print a line with `boot <number>`. A soak fails if the heap falls more than 2 KB between its checks.

`python -m unittest discover -s rig/tests` tests the rig itself against the conformance cases, with no board.
