import argparse
import json
import random
import subprocess
import sys

MAX_DEPTH = 16
MAX_TEXT = 4096
SEED = 20261208
MUTATIONS = 400

SEEDS = [
    '{"op":"hello","id":1}',
    '{"op":"wifi","id":2,"ssid":"home \\u00e9","password":"p\\"w\\\\"}',
    '[true,false,null,-1.5e3,0,-0,1E+2,2e-2,{"a":[[]]},"\\ud83d\\udc11"]',
    '{"a":{"b":{"c":[1,{"d":"\\n\\t\\/\\b\\f\\r"}]}}}',
    ' \r\n\t{ "spaced" : [ 1 , 2 ] }\n',
    '"é€\U0001f411"',
    '123456789012345678901234567890',
    '[]',
    '{}',
]

INTERESTING = [b'"', b'\\', b'{', b'}', b'[', b']', b',', b':', b' ', b'0', b'-', b'.', b'e',
               b'+', b't', b'n', b'f', b'u', b'\x00', b'\x1f', b'\x7f', b'\x80', b'\xc0', b'\xed',
               b'\xf4', b'\xff', b'\\u', b'\\ud800', b'\\udc00', b'NaN', b'Infinity']


def depth_of(value, level=0):
    if isinstance(value, dict):
        return max([level + 1] + [depth_of(item, level + 1) for item in value.values()])
    if isinstance(value, list):
        return max([level + 1] + [depth_of(item, level + 1) for item in value])
    return level


def strings_of(value):
    if isinstance(value, dict):
        for key, item in value.items():
            yield key
            yield from strings_of(item)
    elif isinstance(value, list):
        for item in value:
            yield from strings_of(item)
    elif isinstance(value, str):
        yield value


def refuse_constant(name):
    raise ValueError(name)


def python_accepts(data):
    if len(data) == 0 or len(data) > MAX_TEXT:
        return False
    try:
        value = json.loads(data.decode('utf-8'), parse_constant=refuse_constant)
    except (UnicodeDecodeError, ValueError, RecursionError):
        return False
    if depth_of(value) > MAX_DEPTH:
        return False
    try:
        for text in strings_of(value):
            text.encode('utf-8')
    except UnicodeEncodeError:
        return False
    return True


def mutate(rng, data):
    data = bytearray(data)
    for _ in range(rng.randint(1, 3)):
        choice = rng.randrange(5)
        at = rng.randrange(len(data) + 1)
        if choice == 0 and data:
            data[min(at, len(data) - 1)] = rng.randrange(256)
        elif choice == 1:
            data[at:at] = rng.choice(INTERESTING)
        elif choice == 2 and data:
            del data[min(at, len(data) - 1)]
        elif choice == 3:
            data = data[:at]
        else:
            end = min(len(data), at + rng.randint(1, 8))
            data[at:at] = data[at:end]
    return bytes(data)


def random_value(rng, depth):
    kinds = ['int', 'float', 'str', 'bool', 'null']
    if depth < MAX_DEPTH + 2:
        kinds += ['list', 'dict']
    kind = rng.choice(kinds)
    if kind == 'list':
        return [random_value(rng, depth + 1) for _ in range(rng.randrange(3))]
    if kind == 'dict':
        return {random_text(rng): random_value(rng, depth + 1) for _ in range(rng.randrange(3))}
    if kind == 'int':
        return rng.randint(-2 ** 70, 2 ** 70)
    if kind == 'float':
        return rng.uniform(-1e9, 1e9)
    if kind == 'str':
        return random_text(rng)
    if kind == 'bool':
        return rng.random() < 0.5
    return None


def random_text(rng):
    alphabet = 'ab"\\/\b\f\n\r\t\x01\x1f\x7f é€\U0001f411'
    return ''.join(rng.choice(alphabet) for _ in range(rng.randrange(6)))


def cases():
    rng = random.Random(SEED)
    found = [seed.encode('utf-8') for seed in SEEDS]
    for seed in list(found):
        found += [mutate(rng, seed) for _ in range(MUTATIONS)]
    for _ in range(2000):
        value = random_value(rng, 0)
        text = json.dumps(value, ensure_ascii=rng.random() < 0.5)
        found.append(text.encode('utf-8'))
        found.append(mutate(rng, text.encode('utf-8')))
    found.append(b'[' * (MAX_DEPTH + 1) + b']' * (MAX_DEPTH + 1))
    found.append(b'[' * MAX_DEPTH + b']' * MAX_DEPTH)
    return [case for case in found if len(case) <= MAX_TEXT]


def run(helper, inputs):
    stream = b''.join(len(case).to_bytes(2, 'big') + case for case in inputs)
    result = subprocess.run([helper], input=stream, capture_output=True, check=True)
    return result.stdout.decode('ascii')


def main():
    parser = argparse.ArgumentParser(description="Compare corely_json_validate with Python's json.")
    parser.add_argument('helper', help='the built json_accepts program')
    args = parser.parse_args()
    inputs = cases()
    answers = run(args.helper, inputs)
    if len(answers) != len(inputs):
        sys.exit('the helper answered %d of %d inputs' % (len(answers), len(inputs)))
    differ = [(case, answer) for case, answer in zip(inputs, answers)
              if (answer == '1') != python_accepts(case)]
    for case, answer in differ[:20]:
        print('%s: ours %s, Python %s' % (case[:80], 'accepts' if answer == '1' else 'refuses',
                                         'accepts' if answer != '1' else 'refuses'))
    if differ:
        sys.exit('%d of %d inputs answered differently' % (len(differ), len(inputs)))
    accepted = answers.count('1')
    print('%d inputs, %d accepted, all as Python decides.' % (len(inputs), accepted))


if __name__ == '__main__':
    main()
