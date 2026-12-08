# MicroPython

The device side, `devicelink`, built on Corely.MicroPython (`corely.signature` for Ed25519, `corely.update` for signed releases, `corely.ble_peripheral` for Bluetooth).

```
mpremote mip install github:ultrabstrong/Corely.Devices/devicelink/micropython@Corely.DeviceLink.MicroPython-v<version>
```

| Module | Holds |
|--------|-------|
| `devicelink.identity` | `Identity(path)`: makes the seed once, `public_key`, `sign(message)`; `read_mac()` |
| `devicelink.request` | `Headers(prefix)`, `signing_message`, `signed_headers`, `answer_versions`, `header`, `url_path`, `parse_http_date`, `SIGNED_WINDOW_S` |
| `devicelink.setup` | `SetupProtocol` with the frozen messages, `SetupMode` running it over Bluetooth, `strongest_networks`, `reply` |

`SetupProtocol(info, allowed_hosts, ...)` needs the product's API hosts (each `host` or `host:port`): `device_url` takes no other, and an empty list takes none. A product subclasses `SetupProtocol` to add its own messages (`_op_<name>`) and to say where it keeps things:

```python
class ProductSetup(SetupProtocol):
	def is_paired(self):
		return bool(settings.load()['device_url'])

	def settings_id(self):
		return settings.load()['device']['id']

	def save(self, staged):
		settings.update(**staged)

	def _op_reading(self, message):
		return {'reading': sensors.now()}


setup = ProductSetup(info, ['api.example.com'], wifi_state=wifi_state, connect=go_online)
```

Each request:

```python
signed = signed_headers(identity, Headers('X-Example'), method, url_path(url), clock(), body, settings_id, firmware)
settings_id, announced = answer_versions(answer_headers, Headers('X-Example'))
```
