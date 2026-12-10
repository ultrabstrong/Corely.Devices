# Corely.Devices

Reusable code for small connected devices: the C libraries and their platform ports, Corely.MicroPython, and the device link protocol with every implementation of it.

| Folder | Package | What it is |
|---|---|---|
| `c/` | `Corely.Devices.C` | portable C components (tasks, JSON, signatures, logs, flash storage, sensors, updates, buttons and lights), the port interfaces, and ports for ESP-IDF, the Pico SDK and the host |
| `micropython/` | `Corely.MicroPython` | asyncio building blocks for MicroPython devices |
| `devicelink/` | `Corely.DeviceLink`, `.MicroPython`, `.Dart` | the device link protocol: spec, conformance cases, and the C, .NET, MicroPython and Dart implementations (the C one ships in `Corely.Devices.C`) |

Each package keeps its own version and releases from its own tag, `<PackageId>-v<Version>`.

## Install

```bash
mpremote mip install github:ultrabstrong/Corely.Devices/micropython@Corely.MicroPython-v1.5.1
mpremote mip install github:ultrabstrong/Corely.Devices/devicelink/micropython@Corely.DeviceLink.MicroPython-v<version>
```

```yaml
corely_device_link:
  git:
    url: https://github.com/ultrabstrong/Corely.Devices.git
    path: devicelink/dart
    ref: Corely.DeviceLink.Dart-v<version>
```

The .NET package is `Corely.DeviceLink` on nuget.org.

## Check the C libraries

```powershell
./scripts/check.ps1
```

It runs every check in a Docker image (`scripts/docker/host`): layout, include layers, banned functions, the build with AddressSanitizer and UndefinedBehaviorSanitizer, clang-tidy, cppcheck, the tests, line coverage of at least 90%, every public function tested, and the fuzz targets.

`./scripts/check_ports.ps1` builds the core for the ESP32-C3 with ESP-IDF v6.1.1 and for the Pico 2 W with pico-sdk 2.3.1, every warning an error.

On the Pico 2 W, updates need the partition table in `c/ports/pico_sdk/partitions.json` on the board first: `picotool partition create` turns it into a `.uf2` to load once by cable, and images loaded after that go to a slot by themselves. An image taken over the air is built with `PICO_CRT0_IMAGE_TYPE_TBYB=1`, so it boots on trial. The RP2040 Pico W has no such slots and is not supported.

## History

Corely.MicroPython and Corely.DeviceLink lived in their own repositories until they moved here with their history; those repositories are archived and point here.

## License

MIT
