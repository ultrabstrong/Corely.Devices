library;

typedef VersionNumber = (int, int, int);

const maxVersionDigits = 9;

const versionsPath = '/api/v1/versions';

VersionNumber versionNumber(String? version) {
  const zero = (0, 0, 0);
  if (version == null) return zero;
  final parts = version.split('+').first.split('.');
  if (parts.length != 3) return zero;
  final numbers = <int>[];
  for (final part in parts) {
    if (part.isEmpty || part.length > maxVersionDigits || !RegExp(r'^[0-9]+$').hasMatch(part)) return zero;
    numbers.add(int.parse(part));
  }
  return (numbers[0], numbers[1], numbers[2]);
}

int compareVersions(String? a, String? b) {
  final (x1, y1, z1) = versionNumber(a);
  final (x2, y2, z2) = versionNumber(b);
  if (x1 != x2) return x1.compareTo(x2);
  if (y1 != y2) return y1.compareTo(y2);
  return z1.compareTo(z2);
}

bool isBelow(String? version, String? minimum) => minimum != null && compareVersions(version, minimum) < 0;

class Versions {
  const Versions({required this.minimumApp, required this.minimumFirmware, required this.minimumFirmwareForApp, this.latestFirmware});

  final String minimumApp;
  final String minimumFirmware;
  final String minimumFirmwareForApp;
  final String? latestFirmware;

  static Versions fromJson(Object? json) {
    final map = json as Map<String, Object?>;
    return Versions(
      minimumApp: map['minimum_app'] as String,
      minimumFirmware: map['minimum_firmware'] as String,
      minimumFirmwareForApp: map['minimum_firmware_for_app'] as String,
      latestFirmware: map['latest_firmware'] as String?,
    );
  }
}
