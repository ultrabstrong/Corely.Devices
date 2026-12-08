# Corely.DeviceLink Documentation

The device link is how a small device, the API it reports to and the phone app that sets it up talk to each other: who signed a request, which versions each side runs, how a device learns about and takes a signed firmware update, and the Bluetooth messages that put a device on WiFi. One spec, one set of conformance cases, and three implementations that pass them: MicroPython for the device, .NET for the API, Dart for the app.

- **Signed requests**: every device request is signed with the device's own Ed25519 key; the API keeps only public keys
- **Versions both ways**: the settings id and firmware version ride on every request and every answer
- **Signed updates**: a release is a manifest signed with a release key built into the firmware, and an update never goes backwards
- **Minimum versions**: the API publishes the oldest firmware and app it supports, and a device is never stranded below them
- **Setup over Bluetooth**: JSON lines with frozen messages that any version of the app and the firmware understand

## Topics
- [The device link](device-link.md): signed requests, headers, versions, updates, the frozen upgrade path
- [The setup protocol](setup-protocol.md): the Bluetooth messages
- [Conformance](conformance.md): the shared cases every implementation passes
- [MicroPython](micropython.md)
- [.NET](dotnet.md)
- [Dart](dart.md)

## Quick Start

A device signs a request:

```python
from devicelink.identity import Identity
from devicelink.request import Headers, signed_headers

identity = Identity('identity.json')
headers = signed_headers(identity, Headers('X-Example'), 'POST', '/api/v1/device-link/<id>/reports', now, body,
	settings_id, firmware)
```

The API checks it:

```csharp
var request = SignedRequest.From(method, pathAndQuery, body, new DeviceLinkHeaders("X-Example"), name => http.Request.Headers[name]);
var ok = request.SentAt(now) is { } sentAt && keys.Verifies(publicKey, request.Message(sentAt), request.Signature);
```
