import 'dart:convert';
import 'dart:typed_data';

import 'package:corely_device_link/corely_device_link.dart';
import 'package:test/test.dart';

import 'support.dart';

void main() {
  final sealed = cases()['sealed'] as Map<String, Object?>;
  final hello = (sealed['hello'] as Map)['answer_has'] as Map<String, Object?>;
  final frames = [for (final f in sealed['frames'] as List) f as Map<String, Object?>];
  Uint8List bytes(String name) => base64.decode(sealed[name] as String);
  String text(Map<String, Object?> of, String name) => of[name] as String;

  SealOffer offer() => SealOffer(secret: bytes('app_secret'));
  SealedSession accept(SealOffer from, {String? key, String? share, String? session}) => from.accept(
    challenge: text(hello, 'challenge'),
    deviceShare: share ?? text(hello, 'share'),
    session: session ?? text(hello, 'session'),
    publicKey: key ?? text(sealed, 'device_public_key'),
  );
  SealedSession device() => SealedSession(sendKey: bytes('device_key'), receiveKey: bytes('app_key'));
  Matcher refuses() => throwsA(isA<SealException>());

  group('SealOffer', () {
    test('the share is the recorded one', () {
      expect(offer().share, ((sealed['hello'] as Map)['request'] as Map)['share']);
    });

    test('no two offers share a secret', () => expect(SealOffer().share, isNot(SealOffer().share)));

    test('a share signed for another app is refused', () => expect(() => accept(SealOffer()), refuses()));

    test('a share signed by another device is refused', () {
      expect(() => accept(offer(), key: text(hello, 'share')), refuses());
    });

    test('a share, key or signature of the wrong shape is refused', () {
      for (final wrong in ['!!!!', 'AAAA']) {
        expect(() => accept(offer(), share: wrong), refuses());
        expect(() => accept(offer(), key: wrong), refuses());
        expect(() => accept(offer(), session: wrong), refuses());
      }
    });
  });

  group('SealedSession', () {
    test('every frame seals and opens as recorded', () {
      final app = accept(offer());
      final board = device();
      for (final frame in frames) {
        final (from, to) = frame['from'] == 'app' ? (app, board) : (board, app);
        expect(from.seal(text(frame, 'plaintext')), frame['line']);
        expect(to.open(text(frame, 'line')), frame['plaintext']);
      }
    });

    test('every recorded line a receiver drops is refused', () {
      for (final dropped in sealed['dropped'] as List) {
        final board = device();
        final after = (dropped as Map)['after'] as int;
        for (final frame in frames.where((f) => f['from'] == 'app' && (f['counter'] as int) <= after)) {
          board.open(text(frame, 'line'));
        }
        expect(() => board.open(dropped['line'] as String), refuses(), reason: dropped['reason'] as String);
      }
    });

    test('a line that does not open leaves the counter where it was', () {
      final board = device();
      final line = text(frames.firstWhere((f) => f['from'] == 'app'), 'line');
      expect(() => board.open('${line.substring(0, line.length - 4)}AAAA'), refuses());
      expect(board.open(line), isNotEmpty);
    });
  });

  group('SetupClient.seal', () {
    Future<String?> trusted(Hello _) async => SealingDevice.publicKey;

    test('what follows hello crosses sealed', () async {
      final board = SealingDevice();
      final client = SetupClient(board, keepAlive: null);
      expect((await client.seal(trusted)).link, 3);
      expect(client.isSealed, isTrue);
      await client.wifi('home', 'a secret');
      expect(board.heard.last['password'], 'a secret');
      expect(board.sentLines.skip(1).join(), isNot(contains('secret')));
    });

    test('an old device is left unsealed', () async {
      final client = SetupClient(
        RecordedDevice({
          'hello': {'op': 'hello', 'ok': true, ...plainHello, 'link': 2},
        }),
        keepAlive: null,
      );
      expect((await client.seal(trusted)).link, 2);
      expect(client.isSealed, isFalse);
    });

    for (final (name, key) in [
      ('a device nobody vouches for', null),
      ('a device that is not who it says', base64.encode(List.filled(32, 9))),
    ]) {
      test('$name is refused and the link closed', () async {
        final board = SealingDevice();
        final client = SetupClient(board, keepAlive: null);
        await expectLater(
          client.seal((_) async => key),
          throwsA(isA<SetupException>().having((e) => e.failure, 'failure', SetupFailure.untrusted)),
        );
        expect(board.closed, isTrue);
        expect(client.isOpen, isFalse);
      });
    }

    test('a failure to ask who the device is closes the link', () async {
      final board = SealingDevice();
      final client = SetupClient(board, keepAlive: null);
      await expectLater(client.seal((_) async => throw StateError('offline')), throwsStateError);
      expect(board.closed, isTrue);
    });

    test('a line that does not open closes the link', () async {
      final board = SealingDevice();
      final client = SetupClient(board, keepAlive: null);
      await client.seal(trusted);
      board.silent = true;
      final waiting = client.status();
      board.say('{"op":"status","ok":true}');
      await expectLater(
        waiting,
        throwsA(isA<SetupException>().having((e) => e.failure, 'failure', SetupFailure.closed)),
      );
      expect(board.closed, isTrue);
    });

    test('nothing is sent while the key is fetched', () async {
      final board = SealingDevice();
      final client = SetupClient(board, keepAlive: const Duration(milliseconds: 5));
      await client.seal((_) async {
        await Future<void>.delayed(const Duration(milliseconds: 40));
        return SealingDevice.publicKey;
      });
      expect(board.sentLines, hasLength(1));
      await client.close();
    });

    test('a sealed hello says nothing of a lock, which the device answers for itself', () async {
      final board = SealingDevice();
      final client = SetupClient(board, keepAlive: null);
      expect((await client.seal(trusted)).needsNearbyPass, isFalse);
      expect(await client.isLocked(), isFalse);
      board.locked = true;
      expect(await client.isLocked(), isTrue);
    });

    test('a lock that cannot be asked about is not guessed', () async {
      final client = SetupClient(
        RecordedDevice({
          'status': {'op': 'status', 'ok': false, 'error': 'busy', 'code': 'refused'},
        }),
        keepAlive: null,
      );
      await expectLater(client.isLocked(), throwsA(isA<SetupException>()));
    });

    test('a client without request ids cannot seal', () {
      final client = SetupClient(SealingDevice(), requestIds: false, keepAlive: null);
      expect(() => client.seal(trusted), throwsStateError);
    });
  });
}
