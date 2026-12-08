# .NET

The API side, `Corely.DeviceLink`, built on Corely.Security. Ed25519 is a Corely.Security asymmetric signature provider, so it plugs into the factory an app already has.

```csharp
services.Decorate<IAsymmetricSignatureProviderFactory>((factory, _) => factory.AddEd25519());
services.AddSingleton<IDeviceKeys, DeviceKeys>();
services.AddSingleton<IFirmwareReleases>(new FirmwareFolder(firmwareFolder));
```

| Type | Holds |
|------|-------|
| `Ed25519SignatureProvider`, `Ed25519KeyProvider` | Ed25519 over SHA-256, raw 32 byte keys, base64 signatures |
| `IDeviceKeys`, `DeviceKeys` | normalise a registered public key; verify a device's signature |
| `DeviceLinkHeaders` | the header names for a product's prefix |
| `SignedRequest` | a request's headers and body, `SentAt(now)` inside the window, `Message(sentAt)` |
| `SignedMessage` | the message a device signs |
| `VersionNumber`, `MinimumVersions`, `VersionsAnswer` | version numbers, the three minimums, the versions endpoint's answer |
| `IFirmwareReleases`, `FirmwareFolder`, `FirmwareRelease` | the published release, read from a folder's signed `manifest.json` |
| `FirmwareAnnouncement` | which firmware to announce to a device |

Checking a request:

```csharp
var headers = new DeviceLinkHeaders("X-Example");
var request = SignedRequest.From(method, pathAndQuery, body, headers, name => httpRequest.Headers[name].FirstOrDefault());
if (request.SentAt(time.GetUtcNow()) is not { } sentAt || !keys.Verifies(publicKey, request.Message(sentAt), request.Signature))
    return Unauthorized();
response.Headers[headers.Firmware] = FirmwareAnnouncement.For(started, request.Firmware, releases.Latest()?.Version, minimums.Firmware, autoUpdate);
```
