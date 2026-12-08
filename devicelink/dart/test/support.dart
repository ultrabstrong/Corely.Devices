import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:corely_device_link/corely_device_link.dart';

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
