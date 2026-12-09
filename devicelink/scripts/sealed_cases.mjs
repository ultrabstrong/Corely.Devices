import { createCipheriv, createHash, createPrivateKey, createPublicKey, diffieHellman, sign } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";

const casesPath = new URL("../conformance/cases.json", import.meta.url);
const x25519Private = Buffer.from("302e020100300506032b656e04220420", "hex");
const x25519Public = Buffer.from("302a300506032b656e032100", "hex");
const ed25519Private = Buffer.from("302e020100300506032b657004220420", "hex");
const ed25519Public = Buffer.from("302a300506032b6570032100", "hex");

const b64 = (bytes) => Buffer.from(bytes).toString("base64");
const counted = (start) => Buffer.from(Array.from({ length: 32 }, (_, i) => (start + i) & 0xff));

function x25519Key(secret) {
  const privateKey = createPrivateKey({ key: Buffer.concat([x25519Private, secret]), format: "der", type: "pkcs8" });
  const share = createPublicKey(privateKey).export({ format: "der", type: "spki" }).subarray(x25519Public.length);
  return { privateKey, share };
}

function agree(privateKey, share) {
  const publicKey = createPublicKey({ key: Buffer.concat([x25519Public, share]), format: "der", type: "spki" });
  return diffieHellman({ privateKey, publicKey });
}

function seal(key, counter, plaintext) {
  const counterBytes = Buffer.alloc(8);
  counterBytes.writeBigUInt64BE(BigInt(counter));
  const nonce = Buffer.concat([Buffer.alloc(4), counterBytes]);
  const cipher = createCipheriv("chacha20-poly1305", key, nonce, { authTagLength: 16 });
  const body = Buffer.concat([cipher.update(Buffer.from(plaintext, "utf8")), cipher.final()]);
  return b64(Buffer.concat([counterBytes, body, cipher.getAuthTag()]));
}

const cases = JSON.parse(readFileSync(casesPath, "utf8"));
const seed = Buffer.from(cases.signed_requests[0].seed, "base64");
const identity = createPrivateKey({ key: Buffer.concat([ed25519Private, seed]), format: "der", type: "pkcs8" });
const publicKey = createPublicKey(identity).export({ format: "der", type: "spki" }).subarray(ed25519Public.length);

const app = x25519Key(counted(0x40));
const device = x25519Key(counted(0x60));
const challenge = "0f1e2d3c4b5a69788796a5b4c3d2e1f0";
const message = `session\n${challenge}\n${b64(app.share)}\n${b64(device.share)}`;
const transcript = createHash("sha256").update(message, "utf8").digest();
const signature = sign(null, transcript, identity);
const shared = agree(device.privateKey, app.share);
if (!shared.equals(agree(app.privateKey, device.share))) {
  throw new Error("the two sides do not agree");
}
const keys = createHash("blake2b512").update(Buffer.concat([shared, transcript])).digest();
const appKey = keys.subarray(0, 32);
const deviceKey = keys.subarray(32, 64);

const request = '{"op":"status","id":2}';
const answer = '{"op":"status","ok":true,"id":2,"wifi":"Home","online":false}';
const longestShell = '{"op":"x","pad":""}';
const longest = `{"op":"x","pad":"${"a".repeat(512 - longestShell.length)}"}`;
if (Buffer.byteLength(longest) !== 512) {
  throw new Error("the longest request is not 512 bytes");
}

cases.sealed = {
  link: 3,
  max_request: 512,
  max_reply: 1024,
  longest_request_line: 717,
  longest_reply_line: 1401,
  device_seed: b64(seed),
  device_public_key: b64(publicKey),
  app_secret: b64(counted(0x40)),
  device_secret: b64(counted(0x60)),
  hello: {
    request: { op: "hello", id: 1, share: b64(app.share) },
    answer_has: { op: "hello", ok: true, id: 1, link: 3, max_request: 512, max_reply: 1024, challenge, share: b64(device.share), session: b64(signature) },
  },
  message,
  transcript: b64(transcript),
  shared: b64(shared),
  app_key: b64(appKey),
  device_key: b64(deviceKey),
  frames: [
    { from: "app", counter: 1, plaintext: request, line: seal(appKey, 1, request) },
    { from: "device", counter: 1, plaintext: answer, line: seal(deviceKey, 1, answer) },
    { from: "app", counter: 2, plaintext: request, line: seal(appKey, 2, request) },
    { from: "app", counter: 3, plaintext: longest, line: seal(appKey, 3, longest) },
  ],
  dropped: [
    { reason: "a counter already accepted", from: "app", after: 2, line: seal(appKey, 2, request) },
    { reason: "a counter below the last accepted", from: "app", after: 2, line: seal(appKey, 1, request) },
    { reason: "sealed with the other direction's key", from: "app", after: 0, line: seal(deviceKey, 1, request) },
    { reason: "a changed tag", from: "app", after: 0, line: (() => { const raw = Buffer.from(seal(appKey, 1, request), "base64"); raw[raw.length - 1] ^= 1; return b64(raw); })() },
    { reason: "a changed counter", from: "app", after: 0, line: (() => { const raw = Buffer.from(seal(appKey, 1, request), "base64"); raw[7] ^= 2; return b64(raw); })() },
    { reason: "not Base64", from: "app", after: 0, line: "!!!!" },
    { reason: "shorter than a counter and a tag", from: "app", after: 0, line: b64(Buffer.alloc(23)) },
    { reason: "an unsealed line", from: "app", after: 0, line: request },
  ],
  refused_hello: [
    { request: { op: "hello", id: 1, share: b64(Buffer.alloc(31)) }, answer: { op: "hello", ok: false, id: 1, error: "share must be 32 bytes in Base64", code: "bad_message" } },
    { request: { op: "hello", id: 1, share: b64(Buffer.alloc(32)) }, answer: { op: "hello", ok: false, id: 1, error: "share is not usable", code: "bad_message" } },
    { request: { op: "hello", share: b64(app.share) }, answer: { op: "hello", ok: false, error: "a sealed session needs an id" } },
  ],
};

const original = readFileSync(casesPath, "utf8");
const marker = ',\n  "sealed": ';
const kept = original.includes(marker) ? original.slice(0, original.indexOf(marker)) : original.trimEnd().replace(/\n}$/, "");
const section = JSON.stringify(cases.sealed, null, 2).replace(/\n/g, "\n  ");
writeFileSync(casesPath, `${kept}${marker}${section}\n}\n`);
