library;

import 'dart:convert';
import 'dart:math';
import 'dart:typed_data';

import 'package:pinenacl/ed25519.dart' as ed25519;
import 'package:pinenacl/tweetnacl.dart';
import 'package:pointycastle/export.dart';

const _keyBytes = 32;
const _counterBytes = 8;
const _nonceBytes = 12;
const _tagBytes = 16;
const _signatureBytes = 64;

class SealException implements Exception {
  const SealException(this.message);
  final String message;
  @override
  String toString() => message;
}

Uint8List _decode(String text, int length, String what) {
  try {
    final bytes = base64.decode(text);
    if (bytes.length == length) return bytes;
  } on FormatException {
    throw SealException('$what is not Base64');
  }
  throw SealException('$what is not $length bytes');
}

Uint8List _random() {
  final random = Random.secure();
  return Uint8List.fromList([for (var i = 0; i < _keyBytes; i++) random.nextInt(256)]);
}

bool _isSigned(Uint8List digest, Uint8List signature, Uint8List publicKey) {
  try {
    return ed25519.VerifyKey(publicKey).verify(signature: ed25519.Signature(signature), message: digest);
  } on Exception {
    return false;
  }
}

class SealOffer {
  SealOffer({Uint8List? secret}) : _secret = secret ?? _random();

  final Uint8List _secret;

  late final String share = base64.encode(TweetNaCl.crypto_scalarmult_base(Uint8List(_keyBytes), _secret));

  SealedSession accept({
    required String challenge,
    required String deviceShare,
    required String session,
    required String publicKey,
  }) {
    final point = _decode(deviceShare, _keyBytes, "the device's share");
    final message = utf8.encode('session\n$challenge\n$share\n$deviceShare');
    final digest = SHA256Digest().process(message);
    final signature = _decode(session, _signatureBytes, 'the signature');
    if (!_isSigned(digest, signature, _decode(publicKey, _keyBytes, "the device's key"))) {
      throw const SealException("the device's share is not signed by its key");
    }
    final shared = TweetNaCl.crypto_scalarmult(Uint8List(_keyBytes), _secret, point);
    if (shared.every((byte) => byte == 0)) throw const SealException("the device's share is not usable");
    final keys = Blake2bDigest(digestSize: 2 * _keyBytes).process(Uint8List.fromList([...shared, ...digest]));
    return SealedSession(
      sendKey: Uint8List.sublistView(keys, 0, _keyBytes),
      receiveKey: Uint8List.sublistView(keys, _keyBytes),
    );
  }
}

class SealedSession {
  SealedSession({required this._sendKey, required this._receiveKey});

  final Uint8List _sendKey;
  final Uint8List _receiveKey;
  int _sent = 0;
  int _received = 0;

  String seal(String plaintext) {
    _sent++;
    final counter = Uint8List(_counterBytes)..buffer.asByteData().setUint64(0, _sent);
    return base64.encode([...counter, ..._run(_sendKey, counter, utf8.encode(plaintext), sealing: true)]);
  }

  String open(String line) {
    final Uint8List raw;
    try {
      raw = base64.decode(line);
    } on FormatException {
      throw const SealException('the line is not Base64');
    }
    if (raw.length < _counterBytes + _tagBytes) throw const SealException('the line is too short');
    final counter = Uint8List.sublistView(raw, 0, _counterBytes);
    final number = counter.buffer.asByteData(counter.offsetInBytes).getUint64(0);
    if (number <= _received) throw const SealException('the counter did not rise');
    final Uint8List plaintext;
    try {
      plaintext = _run(_receiveKey, counter, Uint8List.sublistView(raw, _counterBytes), sealing: false);
    } on ArgumentError {
      throw const SealException('the line does not open');
    }
    _received = number;
    try {
      return utf8.decode(plaintext);
    } on FormatException {
      throw const SealException('the line is not UTF-8');
    }
  }

  static Uint8List _run(Uint8List key, Uint8List counter, Uint8List input, {required bool sealing}) {
    final nonce = Uint8List(_nonceBytes)..setRange(_nonceBytes - _counterBytes, _nonceBytes, counter);
    final cipher = ChaCha20Poly1305(ChaCha7539Engine(), Poly1305())
      ..init(sealing, AEADParameters(KeyParameter(key), 8 * _tagBytes, nonce, Uint8List(0)));
    final out = Uint8List(cipher.getOutputSize(input.length));
    final written = cipher.processBytes(input, 0, input.length, out, 0);
    return Uint8List.sublistView(out, 0, written + cipher.doFinal(out, written));
  }
}
