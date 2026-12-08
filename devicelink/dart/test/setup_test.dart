import 'dart:async';
import 'dart:convert';

import 'package:corely_device_link/corely_device_link.dart';
import 'package:test/test.dart';

import 'support.dart';

void main() {
  final recorded = cases();
  final setup = [for (final c in recorded['setup'] as List) c as Map<String, Object?>];
  final answers = {for (final c in setup) (c['request'] as Map)['op'] as String: c['answer'] as Map<String, Object?>};
  final requests = {for (final c in setup) (c['request'] as Map)['op'] as String: c['request'] as Map<String, Object?>};

  group('frozen setup messages', () {
    test('every request goes out exactly as recorded and every answer reads', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, requestIds: false);
      final hello = await client.hello();
      expect(hello.publicKey, (answers['hello']!)['public_key']);
      expect(hello.paired, isFalse);
      expect(hello.settingsId, isNull);
      final networks = await client.networks();
      expect(networks.single.ssid, 'home');
      expect(networks.single.open, isFalse);
      final wifi = requests['wifi']!;
      await client.wifi(wifi['ssid'] as String, wifi['password'] as String);
      await client.deviceUrl(requests['device_url']!['url'] as String);
      expect((await client.connect())!.step, 'joining_wifi');
      final status = await client.status();
      expect(status.joined, isTrue);
      expect(status.paired, isTrue);
      expect(status.lastReportStatus, 200);
      expect(status.online!.done, isTrue);
      expect(await client.checkIn(), isTrue);
      await client.done();
      await client.cancel();
      expect(device.sent, [for (final c in setup) c['request']]);
    });

    test('a refusal carries the device error', () async {
      final refused = recorded['refused'] as Map<String, Object?>;
      final client = SetupClient(RecordedDevice({'wifi': refused}));
      expect(
        () => client.wifi('', 'x'),
        throwsA(
          isA<SetupException>()
              .having((e) => e.failure, 'failure', SetupFailure.refused)
              .having((e) => e.message, 'message', refused['error']),
        ),
      );
    });
  });

  group('request ids', () {
    final ids = recorded['request_ids'] as Map<String, Object?>;

    test('each request carries the next id, and the recorded requests are otherwise unchanged', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: null);
      await client.hello();
      await client.networks();
      expect(device.sent, [
        {...requests['hello']!, 'id': 1},
        {...requests['networks']!, 'id': 2},
      ]);
    });

    test('ids wrap after the largest and never use 0', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: null);
      for (var i = 0; i < SetupClient.maxRequestId + 1; i++) {
        await client.status();
      }
      expect(device.sent.last['id'], 1);
      expect(device.sent.map((m) => m['id']), isNot(contains(0)));
    });

    test('an answer is matched by its id, not its op', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, keepAlive: null);
      final first = client.request('status');
      final second = client.request('status');
      await Future<void>.delayed(Duration.zero);
      device.say('{"op": "status", "ok": true, "id": 2, "which": "second"}');
      device.say('{"op": "status", "ok": true, "id": 1, "which": "first"}');
      expect((await first)['which'], 'first');
      expect((await second)['which'], 'second');
    });

    test('an answer for an id nobody waits for answers nothing', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, timeout: const Duration(milliseconds: 50), keepAlive: null);
      final wifi = client.request('wifi', {'ssid': 's', 'password': 'p'});
      await Future<void>.delayed(Duration.zero);
      device.say('{"op": "wifi", "ok": false, "id": 99, "error": "old"}');
      await expectLater(wifi, throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.silent)));
    });

    test('a refusal carries its recorded code', () async {
      final refused = ids['refused'] as Map<String, Object?>;
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, keepAlive: null);
      final wifi = client.wifi('', 'x');
      await Future<void>.delayed(Duration.zero);
      device.say(jsonEncode({...refused['answer'] as Map<String, Object?>, 'id': 1}));
      await expectLater(
        wifi,
        throwsA(
          isA<SetupException>()
              .having((e) => e.failure, 'failure', SetupFailure.refused)
              .having((e) => e.code, 'code', 'refused'),
        ),
      );
    });

    test('hello reads the link version, and a device without one is version 1', () async {
      final device = RecordedDevice({
        'hello': {...answers['hello']!, 'link': ids['link']},
      });
      expect((await SetupClient(device, keepAlive: null).hello()).link, 2);
      expect((await SetupClient(RecordedDevice(answers), keepAlive: null).hello()).link, 1);
    });

    test('a link that ends fails every waiting request at once as closed', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, timeout: const Duration(seconds: 30), keepAlive: null);
      final hello = client.hello();
      final status = client.status();
      await Future<void>.delayed(Duration.zero);
      final watch = Stopwatch()..start();
      await device.end();
      await expectLater(hello, throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.closed)));
      await expectLater(status, throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.closed)));
      expect(watch.elapsed, lessThan(const Duration(seconds: 1)));
      expect(client.isOpen, isFalse);
    });

    test('a request on an ended link fails at once without sending', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: null);
      await device.end();
      await Future<void>.delayed(Duration.zero);
      await expectLater(
        client.status(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.closed)),
      );
      expect(device.sent, isEmpty);
    });
  });

  group('SetupClient', () {
    test('a silent device times out', () async {
      final client = SetupClient(RecordedDevice(answers, silent: true), timeout: const Duration(milliseconds: 20));
      await expectLater(
        client.hello(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.silent)),
      );
    });

    test('an error with no op, as for a message cut short, refuses the oldest request instead of timing out', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, timeout: const Duration(seconds: 5));
      final hello = client.hello();
      await Future<void>.delayed(Duration.zero);
      device.say('{"op": null, "ok": false, "error": "not a JSON object"}');
      await expectLater(
        hello,
        throwsA(
          isA<SetupException>()
              .having((e) => e.failure, 'failure', SetupFailure.refused)
              .having((e) => e.message, 'message', 'not a JSON object'),
        ),
      );
    });

    test('a failed send reports a closed link', () async {
      final client = SetupClient(RecordedDevice(answers, failSend: true));
      await expectLater(
        client.hello(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.closed)),
      );
    });

    test('an answer in an unknown shape is a bad reply', () async {
      final client = SetupClient(
        RecordedDevice({
          'hello': {'op': 'hello', 'ok': true, 'mac': 5},
        }),
      );
      await expectLater(
        client.hello(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.badReply)),
      );
    });

    test('closing completes waiting requests as closed and closes the link', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device);
      final waiting = expectLater(
        client.hello(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.closed)),
      );
      await Future<void>.delayed(Duration.zero);
      await client.close();
      await waiting;
      expect(device.closed, isTrue);
    });

    test('lines that are not JSON objects are ignored', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, timeout: const Duration(seconds: 1));
      final waiting = client.request('hello');
      await Future<void>.delayed(Duration.zero);
      device.say('not json');
      device.say('[1]');
      device.say('{"op": "hello", "ok": true}');
      expect((await waiting)['ok'], isTrue);
    });

    test('a quiet open link asks for status so the device keeps setup mode open', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: const Duration(milliseconds: 30));
      await Future<void>.delayed(const Duration(milliseconds: 100));
      expect(device.sent.map((m) => m['op']), everyElement('status'));
      expect(device.sent, isNotEmpty);
      await client.close();
      final sent = device.sent.length;
      await Future<void>.delayed(const Duration(milliseconds: 80));
      expect(device.sent.length, sent);
    });

    test('a link in use sends no extra status', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: const Duration(milliseconds: 500));
      for (var i = 0; i < 6; i++) {
        await client.hello();
        await Future<void>.delayed(const Duration(milliseconds: 20));
      }
      await client.close();
      expect(device.sent.map((m) => m['op']), everyElement('hello'));
    });

    test('a late answer to an earlier request never answers the next one', () async {
      final device = RecordedDevice(answers, silent: true);
      final client = SetupClient(device, timeout: const Duration(seconds: 1), keepAlive: null);
      final wifi = client.request('wifi', {'ssid': 's', 'password': 'p'});
      await Future<void>.delayed(Duration.zero);
      device.say('{"op": "status", "ok": true}');
      device.say('{"op": "wifi", "ok": false, "error": "no"}');
      await expectLater(wifi, throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.refused)));
    });

    test('the keep alive stops when the device ends the link', () async {
      final device = RecordedDevice(answers);
      SetupClient(device, keepAlive: const Duration(milliseconds: 30));
      await device.end();
      await Future<void>.delayed(const Duration(milliseconds: 100));
      expect(device.sent, isEmpty);
    });

    test('a keep alive the device would not hear in time is refused', () {
      expect(() => SetupClient(RecordedDevice(answers), keepAlive: const Duration(seconds: 30)), throwsArgumentError);
    });

    test('the keep alive matches the conformance timing', () {
      final timing = recorded['setup_timing_s'] as Map<String, Object?>;
      final client = SetupClient(RecordedDevice(answers));
      expect(client.keepAlive, Duration(seconds: timing['keep_alive'] as int));
      expect(SetupClient.longestKeepAlive * 2, Duration(seconds: timing['idle'] as int));
      unawaited(client.close());
    });

    test('no keep alive when it is turned off', () async {
      final device = RecordedDevice(answers);
      final client = SetupClient(device, keepAlive: null);
      await Future<void>.delayed(const Duration(milliseconds: 50));
      expect(device.sent, isEmpty);
      await client.close();
    });

    test('nearby sends the pass as recorded and hello carries the challenge of a locked device', () async {
      final recordedPass = recorded['nearby_pass'] as Map<String, Object?>;
      final device = RecordedDevice({
        ...answers,
        'hello': {...answers['hello']!, 'challenge': recordedPass['challenge']},
        'nearby': {'op': 'nearby', 'ok': true},
      });
      final client = SetupClient(device, keepAlive: null, requestIds: false);
      final hello = await client.hello();
      expect(hello.needsNearbyPass, isTrue);
      expect(hello.challenge, recordedPass['challenge']);
      final pass = NearbyPass.fromJson({
        'mac': recordedPass['mac'],
        'challenge': recordedPass['challenge'],
        'expires': recordedPass['expires'],
        'signature': recordedPass['signature'],
      });
      await client.nearby(pass);
      expect(device.sent.last, {'op': 'nearby', 'pass': pass.toJson()});
      await client.close();
    });

    test('a device in button mode asks for no pass', () async {
      final client = SetupClient(RecordedDevice(answers), keepAlive: null);
      expect((await client.hello()).needsNearbyPass, isFalse);
      await client.close();
    });

    test('a refused pass says why', () async {
      final refused = (recorded['nearby_pass'] as Map)['refused'] as List;
      final error = (refused.first as Map)['error'] as String;
      final client = SetupClient(
        RecordedDevice({
          'nearby': {'op': 'nearby', 'ok': false, 'error': error},
        }),
        keepAlive: null,
      );
      const pass = NearbyPass(mac: 'm', challenge: 'c', expires: 1, signature: 's');
      await expectLater(client.nearby(pass), throwsA(isA<SetupException>().having((e) => e.message, 'm', error)));
      await client.close();
    });

    test('a timeout while sending reports a silent device', () async {
      final client = SetupClient(_SlowLink(), timeout: const Duration(milliseconds: 20));
      await expectLater(
        client.hello(),
        throwsA(isA<SetupException>().having((e) => e.failure, 'f', SetupFailure.silent)),
      );
    });
  });

  group('models', () {
    test('LineAssembler joins split writes and splits on newlines', () {
      final lines = LineAssembler();
      expect(lines.add('{"op":'.codeUnits), isEmpty);
      expect(lines.add('"x"}\n{"op":"y"}\r\n'.codeUnits), ['{"op":"x"}', '{"op":"y"}']);
    });

    test('OnlineStep reads failures and ignores other shapes', () {
      final failed = OnlineStep.fromJson({'step': 'failed', 'reason': 'wifi', 'error': 'could not join'})!;
      expect(failed.failed, isTrue);
      expect(failed.done, isFalse);
      expect(failed.reason, 'wifi');
      expect(OnlineStep.fromJson(null), isNull);
      expect(OnlineStep.fromJson({'step': 3}), isNull);
    });

    test('SetupStatus reads what is there and defaults the rest', () {
      final status = SetupStatus.fromJson({'paired': false});
      expect(status.wifi, 'unknown');
      expect(status.joined, isFalse);
      expect(status.lastReportStatus, isNull);
      expect(status.online, isNull);
    });

    test('WifiNetwork skips entries without a name or signal', () {
      expect(
        WifiNetwork.listFromJson([
          {'ssid': 'a'},
          5,
          {'ssid': 'b', 'rssi': -1, 'open': true},
        ]).single.open,
        isTrue,
      );
      expect(WifiNetwork.listFromJson(null), isEmpty);
    });

    test('SetupException names its op', () {
      expect(const SetupException(SetupFailure.refused, 'wifi', 'no').toString(), 'wifi: no');
    });
  });
}

class _SlowLink implements SetupLink {
  @override
  Stream<String> get lines => const Stream.empty();

  @override
  Future<void> send(String line) => Completer<void>().future;

  @override
  Future<void> close() async {}
}
