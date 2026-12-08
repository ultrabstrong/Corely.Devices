import 'package:corely_device_link/corely_device_link.dart';
import 'package:test/test.dart';

import 'support.dart';

void main() {
  final versions = cases()['versions'] as Map<String, Object?>;

  test('versionNumber reads every conformance number', () {
    for (final c in versions['numbers'] as List) {
      final pair = c as List;
      final expected = (pair[1] as List).cast<int>();
      expect(versionNumber(pair[0] as String?), (expected[0], expected[1], expected[2]), reason: '${pair[0]}');
    }
  });

  test('compareVersions orders every conformance pair', () {
    for (final c in versions['comparisons'] as List) {
      final pair = c as List;
      expect(compareVersions(pair[0] as String?, pair[1] as String?).sign, pair[2], reason: '$pair');
    }
  });

  test('isBelow needs a minimum and a lower number', () {
    expect(isBelow('0.0.9', '0.1.0'), isTrue);
    expect(isBelow('0.1.0', '0.1.0'), isFalse);
    expect(isBelow(null, '0.1.0'), isTrue);
    expect(isBelow('0.0.1', null), isFalse);
  });

  test('Versions reads every endpoint field and the frozen path', () {
    final endpoint = versions['endpoint'] as Map<String, Object?>;
    expect(versionsPath, endpoint['path']);
    final json = {for (final f in endpoint['fields'] as List) f as String: '0.1.0'};
    final read = Versions.fromJson({...json, 'latest_firmware': null});
    expect(read.minimumApp, '0.1.0');
    expect(read.minimumFirmware, '0.1.0');
    expect(read.minimumFirmwareForApp, '0.1.0');
    expect(read.latestFirmware, isNull);
  });
}
