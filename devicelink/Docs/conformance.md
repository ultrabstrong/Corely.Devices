# Conformance

`conformance/cases.json` records the device link exactly, and the tests of all three implementations replay it, so they cannot drift apart.

| Section | What it pins | Replayed by |
|---------|--------------|-------------|
| `setup`, `refused` | each frozen setup request and its answer | MicroPython (the device answers exactly so), Dart (the app sends and reads exactly so) |
| `device_url` | the URLs a device with allowed hosts takes and refuses, and its errors | MicroPython |
| `signed_requests` | a seed, the message for a request and its signature | MicroPython (builds and signs), .NET (builds and verifies) |
| `prefix`, `request_headers`, `answer_headers`, `signed_window_s` | header names and the time window | all three |
| `versions` | version numbers, their order, the versions endpoint | .NET and Dart |
| `announcements` | which firmware the API announces | .NET |
| `release` | the manifest's path and fields | .NET |
| `sealed` | a sealed session: both shares, the signed message, the derived keys, sealed lines each way, every line a receiver drops and every refused `hello`; made by `scripts/sealed_cases.mjs` | C |

The signatures in it are real: they come from the seed in the file, and Ed25519 signatures are deterministic. A change that breaks one of these cases is a change to the frozen upgrade path, which is never allowed; a case may only be added.
