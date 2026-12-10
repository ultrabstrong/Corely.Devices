import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:corely_device_link/corely_device_link.dart';
import 'package:pinenacl/ed25519.dart';
import 'package:pinenacl/tweetnacl.dart';
import 'package:pointycastle/export.dart' show Blake2bDigest, SHA256Digest;

Map<String, Object?> cases() =>
    jsonDecode(File('../conformance/cases.json').readAsStringSync()) as Map<String, Object?>;

class RecordedDevice implements SetupLink {
  RecordedDevice(this.answers, {this.silent = false, this.failSend = false});

  final Map<String, Map<String, Object?>> answers;
  final bool silent;
  final bool failSend;
  final sent = <Map<String, Object?>>[];
  final _lines = StreamController<String>.broadcast();
  bool closed = false;

  @override
  Stream<String> get lines => _lines.stream;

  @override
  Future<void> send(String line) async {
    if (failSend) throw const SocketException('gone');
    final message = jsonDecode(line) as Map<String, Object?>;
    sent.add(message);
    if (silent) return;
    final op = message['op'] as String;
    final recorded = answers[op] ?? {'op': op, 'ok': false, 'error': 'unknown op'};
    final answer = {...recorded, if (message['id'] != null) 'id': message['id']};
    scheduleMicrotask(() => _lines.add(jsonEncode(answer)));
  }

  void say(String line) => _lines.add(line);

  Future<void> end() => _lines.close();

  @override
  Future<void> close() async => closed = true;
}

const plainHello = <String, Object?>{
  'mac': 'aabbccddeeff',
  'public_key': 'KEY',
  'algorithm': 'ed25519',
  'fw': '1.0.0',
  'board': 'bench',
  'paired': false,
};

class SealingDevice implements SetupLink {
  static final _key = SigningKey(seed: Uint8List.fromList(List.filled(32, 7)));
  static final publicKey = base64.encode(_key.verifyKey.asTypedList);
  static const _challenge = '0f1e2d3c4b5a69788796a5b4c3d2e1f0';

  final heard = <Map<String, Object?>>[];
  final sentLines = <String>[];
  final _lines = StreamController<String>.broadcast();
  SealedSession? _session;
  bool silent = false;
  bool locked = false;
  bool closed = false;

  @override
  Stream<String> get lines => _lines.stream;

  Map<String, Object?> _hello(String share) {
    final secret = Uint8List.fromList(List.filled(32, 5));
    final own = base64.encode(TweetNaCl.crypto_scalarmult_base(Uint8List(32), secret));
    final digest = SHA256Digest().process(utf8.encode('session\n$_challenge\n$share\n$own'));
    final shared = TweetNaCl.crypto_scalarmult(Uint8List(32), secret, base64.decode(share));
    final keys = Blake2bDigest(digestSize: 64).process(Uint8List.fromList([...shared, ...digest]));
    _session = SealedSession(sendKey: keys.sublist(32), receiveKey: keys.sublist(0, 32));
    final signature = _key.sign(digest).signature;
    return {
      ...plainHello,
      'link': 3,
      'challenge': _challenge,
      'share': own,
      'session': base64.encode(signature.asTypedList),
    };
  }

  @override
  Future<void> send(String line) async {
    sentLines.add(line);
    final sealed = _session;
    final message = jsonDecode(sealed?.open(line) ?? line) as Map<String, Object?>;
    heard.add(message);
    if (silent) return;
    final answer = jsonEncode({
      'op': message['op'],
      'ok': !locked,
      'id': message['id'],
      if (locked) 'code': 'locked',
      if (message['op'] == 'hello') ..._hello(message['share'] as String),
    });
    scheduleMicrotask(() => _lines.add(sealed?.seal(answer) ?? answer));
  }

  void say(String line) => _lines.add(line);

  @override
  Future<void> close() async => closed = true;
}
