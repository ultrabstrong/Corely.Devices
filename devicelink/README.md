# Corely.DeviceLink

The device link: how a small device, the API it reports to and the phone app that sets it up talk to each other. Signed device requests, versions in both directions, signed firmware updates that never go backwards, minimum versions that never strand a device, and the Bluetooth setup messages, with one spec and three implementations that pass the same conformance cases.

| Package | For | Install |
|---------|-----|---------|
| `Corely.DeviceLink` | the API (.NET, on Corely.Security) | `dotnet add package Corely.DeviceLink` |
| `Corely.DeviceLink.MicroPython` | the device (MicroPython, on Corely.MicroPython) | `mpremote mip install github:ultrabstrong/Corely.Devices/devicelink/micropython@Corely.DeviceLink.MicroPython-v<version>` |
| `Corely.DeviceLink.Dart` | the app (Dart) | a git dependency on `dart/` at tag `Corely.DeviceLink.Dart-v<version>` |

## Highlights

- **Signed requests**: every device request is signed with the device's own Ed25519 key, and the API keeps only public keys
- **Versions both ways**: the settings id and firmware version ride on every request and answer, signed
- **Signed updates**: releases are checked against a key built into the firmware, and an automatic update never goes backwards
- **Minimum versions**: the API publishes the oldest firmware and app it supports, without ever stranding a device
- **Setup over Bluetooth**: frozen JSON line messages any version understands
- **One spec**: `conformance/cases.json` is replayed by every implementation's tests

See [Docs/index.md](Docs/index.md).

## License

MIT. See [LICENSE](LICENSE).
