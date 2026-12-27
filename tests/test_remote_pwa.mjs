// Host tests for the docs/ PWA: shared validation rules, command builders,
// MQTT 3.1.1 packet codec (encoding, stream splitting, errors) and static
// checks (PWA assets, manifest, CSP, offline-only, parity with firmware limits).
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import * as core from "../docs/remote-core.js";
import * as mqtt from "../docs/mqtt-ws.js";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const DOCS = path.resolve(HERE, "..", "docs");
const FW = path.resolve(HERE, "..", "firmware", "idf", "main");

let checks = 0;
let failed = 0;
function check(name, fn) {
  checks++;
  try {
    fn();
  } catch (e) {
    failed++;
    console.error(`FAIL ${name}: ${e.message}`);
  }
}
const eq = assert.deepEqual;
const ok = assert.ok;

const NOW = 1800000000;

// ---------------------------------------------------------------- validation
check("host rules match firmware cases", () => {
  for (const h of ["abc123.s1.eu.hivemq.cloud", "broker.example.com", "mqtt.local", "a-b.c-d.example"]) {
    ok(core.validHost(h), h);
  }
  for (const h of ["", "abc", "mqtts://broker.example.com", "wss://b.example.com:8884/mqtt", "b.example.com/path",
    "b.example.com:8883", "bad host.com", ".example.com", "example.com.", "exa..mple.com", "-bad.example.com",
    "bad-.example.com", "bad..example.com", "a".repeat(97), "a".repeat(64) + ".com"]) {
    ok(!core.validHost(h), h);
  }
  ok(core.validHost("a".repeat(63)));
  ok(core.validHost("a".repeat(63) + ".com"));
});

check("device id rules", () => {
  for (const d of ["deskbot-a1b2c3", "abc", "a-1", "123456789012345678901234"]) ok(core.validDeviceId(d), d);
  for (const d of ["ab", "1234567890123456789012345", "Deskbot", "-abc", "abc-", "a b", "a/b", "a#b", "a+b", "", null]) {
    ok(!core.validDeviceId(d), String(d));
  }
});

check("command id rules", () => {
  ok(core.validCmdId("abc"));
  ok(core.validCmdId("A-B_9"));
  ok(core.validCmdId("x".repeat(32)));
  ok(!core.validCmdId("x".repeat(33)));
  ok(!core.validCmdId(""));
  ok(!core.validCmdId("a b"));
  ok(!core.validCmdId("a.b"));
});

check("topics per device", () => {
  eq(core.topicsFor("deskbot-a1b2c3"), {
    cmd: "deskbot/deskbot-a1b2c3/cmd",
    state: "deskbot/deskbot-a1b2c3/state",
    resp: "deskbot/deskbot-a1b2c3/resp",
  });
  eq(core.topicsFor("Bad"), null);
  ok(core.newCommandId().length === 24);
  ok(/^[0-9a-f]{24}$/.test(core.newCommandId()));
  ok(core.newCommandId() !== core.newCommandId());
});

check("wss url validation", () => {
  ok(core.validateWssUrl("wss://abc.s1.eu.hivemq.cloud:8884/mqtt").ok);
  ok(core.validateWssUrl("  wss://broker.example.com/mqtt ").ok);
  ok(!core.validateWssUrl("").ok);
  ok(!core.validateWssUrl("ws://broker.example.com:8884/mqtt").ok);
  ok(!core.validateWssUrl("https://broker.example.com").ok);
  ok(!core.validateWssUrl("wss://user:pass@broker.example.com/mqtt").ok);
  ok(!core.validateWssUrl("wss://broker.example.com:70000/mqtt").ok);
  ok(!core.validateWssUrl("wss://").ok);
  ok(!core.validateWssUrl("wss://broker example.com/mqtt").ok);
});

check("limits mirror firmware", () => {
  const h = fs.readFileSync(path.join(FW, "remote_core.h"), "utf8");
  const num = (name) => {
    const m = h.match(new RegExp(`${name}\\s*=\\s*(\\d+)`));
    ok(m, "missing " + name);
    return Number(m[1]);
  };
  ok(core.LIMITS.maxMsgBytes === num("kMaxMsgBytes"));
  ok(core.LIMITS.maxTextBytes === num("kMaxTextBytes"));
  ok(core.LIMITS.maxIdBytes === num("kMaxIdBytes"));
  ok(core.LIMITS.maxDeviceId === num("kMaxDeviceId"));
  ok(core.LIMITS.minDeviceId === num("kMinDeviceId"));
  ok(core.LIMITS.maxHost === num("kMaxHostBytes"));
  ok(core.LIMITS.maxUser === num("kMaxUserBytes"));
  ok(core.LIMITS.maxPass === num("kMaxPassBytes"));
  ok(core.LIMITS.maxSkewSec === num("kMaxSkewSec"));
  ok(core.LIMITS.port === num("kPort"));
  ok(core.ANIM_NAMES.length === num("kAnimCount"));
  const moodsBlock = h.match(/kMoods\[\]\s*=\s*\{([^}]*)\}/);
  ok(moodsBlock, "kMoods missing");
  const fwMoods = [...moodsBlock[1].matchAll(/"([a-z]+)"/g)].map((m) => m[1]);
  eq(core.MOODS, fwMoods);
  const anim = fs.readFileSync(path.join(FW, "anim_pack.h"), "utf8");
  for (const name of core.ANIM_NAMES) ok(anim.includes(`"${name}"`), "anim name missing in firmware: " + name);
});

// ---------------------------------------------------------------- commands
check("makeCommand say", () => {
  const c = core.makeCommand("say", { text: "Bună ziua" }, NOW, "c1");
  eq(c, { id: "c1", cmd: "say", ts: NOW, text: "Bună ziua", mood: "happy" });
  eq(core.makeCommand("say", { text: "x", mood: "love" }, NOW, "c2").mood, "love");
  for (const m of core.MOODS) ok(core.makeCommand("say", { text: "x", mood: m }, NOW, "c3").mood === m);
  assert.throws(() => core.makeCommand("say", { text: "" }, NOW, "c1"));
  assert.throws(() => core.makeCommand("say", { text: "   " }, NOW, "c1"));
  assert.throws(() => core.makeCommand("say", { text: "x", mood: "nope" }, NOW, "c1"));
  assert.throws(() => core.makeCommand("say", { text: "a".repeat(201) }, NOW, "c1"));
  ok(core.makeCommand("say", { text: "a".repeat(200) }, NOW, "c1"));
  // UTF-8 byte limit: 100 x "ă" = 200 bytes, 101 x "ă" = 202 bytes
  ok(core.makeCommand("say", { text: "ă".repeat(100) }, NOW, "c1"));
  assert.throws(() => core.makeCommand("say", { text: "ă".repeat(101) }, NOW, "c1"));
  // JSON size guard used by app.js: 200 quote characters escape to 400+ bytes > 384
  const worst = JSON.stringify(core.makeCommand("say", { text: '"'.repeat(200) }, NOW, "i".repeat(32)));
  ok(core.utf8Bytes(worst) > core.LIMITS.maxMsgBytes);
  // normal max-size message fits 384 bytes
  const normal = JSON.stringify(core.makeCommand("say", { text: "a".repeat(200), mood: "surprised" }, NOW, "i".repeat(32)));
  ok(core.utf8Bytes(normal) < 300);
});

check("makeCommand mood/anim/chat/alarm/alarm_off", () => {
  eq(core.makeCommand("mood", { mood: "cyber" }, NOW, "m1"), { id: "m1", cmd: "mood", ts: NOW, mood: "cyber" });
  assert.throws(() => core.makeCommand("mood", { mood: "HAPPY" }, NOW, "m1"));
  assert.throws(() => core.makeCommand("mood", {}, NOW, "m1"));
  eq(core.makeCommand("anim", { anim: 0 }, NOW, "a1").anim, 0);
  eq(core.makeCommand("anim", { anim: 21 }, NOW, "a2").anim, 21);
  for (const bad of [-1, 22, 1.5, "3.5", "", "x", null, undefined, true, false]) {
    assert.throws(() => core.makeCommand("anim", { anim: bad }, NOW, "a3"));
  }
  eq(core.makeCommand("anim", { anim: "3" }, NOW, "a4").anim, 3);
  eq(core.makeCommand("chat", { text: "cat e vremea" }, NOW, "h1"), { id: "h1", cmd: "chat", ts: NOW, text: "cat e vremea" });
  assert.throws(() => core.makeCommand("chat", { text: "" }, NOW, "h1"));
  eq(core.makeCommand("alarm", { hour: 7, minute: 30 }, NOW, "k1"), { id: "k1", cmd: "alarm", ts: NOW, hour: 7, minute: 30, daily: true });
  eq(core.makeCommand("alarm", { hour: 0, minute: 0, daily: false }, NOW, "k2").daily, false);
  eq(core.makeCommand("alarm", { hour: "23", minute: "59" }, NOW, "k3").hour, 23);
  for (const [h, m] of [[24, 0], [-1, 0], [7, 60], [7, -1], [7.5, 0], ["x", 0]]) {
    assert.throws(() => core.makeCommand("alarm", { hour: h, minute: m }, NOW, "k4"));
  }
  eq(core.makeCommand("alarm_off", {}, NOW, "o1"), { id: "o1", cmd: "alarm_off", ts: NOW });
  assert.throws(() => core.makeCommand("reboot", {}, NOW, "r1"));
  assert.throws(() => core.makeCommand("camera", {}, NOW, "r2"));
  assert.throws(() => core.makeCommand("say", { text: "x" }, NOW, "bad id"));
  assert.throws(() => core.makeCommand("say", { text: "x" }, 100, "c1"));      // clock not synced
  assert.throws(() => core.makeCommand("say", { text: "x" }, NOW, "x".repeat(33)));
});

check("timestamp window", () => {
  eq(core.checkTimestamp(NOW, NOW), { ok: true, reason: "" });
  ok(core.checkTimestamp(NOW, NOW + 60).ok);
  ok(core.checkTimestamp(NOW, NOW - 60).ok);
  eq(core.checkTimestamp(NOW, NOW + 61).reason, "expired");
  eq(core.checkTimestamp(NOW, NOW - 61).reason, "future");
  eq(core.checkTimestamp(NOW, 100).reason, "clock");
  eq(core.checkTimestamp("x", NOW).reason, "bad");
});

check("state and reply parsers", () => {
  eq(core.parseStatePayload('{"online":true}'), { online: true, reason: "" });
  eq(core.parseStatePayload('{"online":false,"reason":"ai_ram"}'), { online: false, reason: "ai_ram" });
  eq(core.parseStatePayload("not json"), null);
  eq(core.parseStatePayload(""), null);
  eq(core.parseStatePayload("{}"), null);
  eq(core.parseStatePayload('{"online":"yes"}'), null);
  eq(core.parseStatePayload(null), null);

  eq(core.parseReplyPayload('{"id":"c1","ok":true,"text":"Salut","mood":"happy"}'),
    { id: "c1", ok: true, text: "Salut", mood: "happy", error: "" });
  eq(core.parseReplyPayload('{"id":"c2","ok":false,"error":"busy"}'),
    { id: "c2", ok: false, text: "", mood: "", error: "busy" });
  eq(core.parseReplyPayload("[]"), null);
  eq(core.parseReplyPayload("bad"), null);
  ok(core.reasonLabel("ai_ram").includes("AI"));
  ok(core.reasonLabel("low_ram").toLowerCase().includes("ram"));
  ok(core.reasonLabel("").length > 0);
});

// ---------------------------------------------------------------- MQTT codec
check("varint round-trip", () => {
  for (const n of [0, 1, 127, 128, 16383, 16384, 2097151, 2097152, 268435455]) {
    const enc = mqtt.encodeVarint(n);
    eq(mqtt.decodeVarint(enc, 0), { value: n, bytes: enc.length });
  }
  eq(Array.from(mqtt.encodeVarint(127)), [0x7f]);
  eq(Array.from(mqtt.encodeVarint(128)), [0x80, 0x01]);
  eq(Array.from(mqtt.encodeVarint(16384)), [0x80, 0x80, 0x01]);
  assert.throws(() => mqtt.encodeVarint(-1));
  assert.throws(() => mqtt.encodeVarint(1.5));
  eq(mqtt.decodeVarint(new Uint8Array([0x80])), null);                    // incomplete
  assert.throws(() => mqtt.decodeVarint(new Uint8Array([0x80, 0x80, 0x80, 0x80, 0x01]))); // too long
  eq(mqtt.decodeVarint(new Uint8Array([0xff, 0x01]), 0), { value: 255, bytes: 2 });
});

check("CONNECT packet", () => {
  const pkt = mqtt.buildConnect({ clientId: "deskbot-app-1", username: "u1", password: "p1", keepalive: 60, clean: true });
  ok(pkt[0] === 0x10);                                  // CONNECT, flags 0
  const p = mqtt.decodePacket(pkt, 0);
  eq(p.type, 1);
  const b = p.body;
  // protocol name "MQTT"
  eq(Array.from(b.subarray(0, 6)), [0, 4, 0x4d, 0x51, 0x54, 0x54]);
  eq(b[6], 4);                                          // level 3.1.1
  eq(b[7], 0xc2);                                       // user + pass + clean session
  eq((b[8] << 8) | b[9], 60);                           // keepalive
  const rd = (off) => {
    const len = (b[off] << 8) | b[off + 1];
    return { s: new TextDecoder().decode(b.subarray(off + 2, off + 2 + len)), next: off + 2 + len };
  };
  const cid = rd(10);
  eq(cid.s, "deskbot-app-1");
  const u = rd(cid.next);
  eq(u.s, "u1");
  const pw = rd(u.next);
  eq(pw.s, "p1");
  eq(pw.next, b.length);

  const noCreds = mqtt.buildConnect({ clientId: "c", keepalive: 30 });
  const q = mqtt.decodePacket(noCreds, 0);
  eq(q.body[7], 0x02);                                  // clean, no user/pass
  eq((q.body[8] << 8) | q.body[9], 30);
  const userOnly = mqtt.decodePacket(mqtt.buildConnect({ clientId: "c", username: "u" }), 0);
  eq(userOnly.body[7], 0x82);
  const passOnly = mqtt.decodePacket(mqtt.buildConnect({ clientId: "c", password: "p" }), 0);
  eq(passOnly.body[7], 0x42);
});

check("SUBSCRIBE / PUBLISH / PUBACK / PING / DISCONNECT", () => {
  const sub = mqtt.buildSubscribe(7, "deskbot/dev-one/resp", 1);
  eq(sub[0], 0x82);
  const sp = mqtt.decodePacket(sub, 0);
  eq(sp.type, 8);
  eq((sp.body[0] << 8) | sp.body[1], 7);                // SUBSCRIBE packet id
  const topicLen = (sp.body[2] << 8) | sp.body[3];
  eq(new TextDecoder().decode(sp.body.subarray(4, 4 + topicLen)), "deskbot/dev-one/resp");
  eq(sp.body[4 + topicLen], 1);

  const pub = mqtt.buildPublish("deskbot/dev-one/cmd", '{"id":"c1"}', { qos: 1, retain: false, packetId: 42 });
  eq(pub[0], 0x32);                                     // PUBLISH, QoS 1, no retain
  const pp = mqtt.decodePacket(pub, 0);
  eq(pp.type, 3);
  eq(pp.qos, 1);
  eq(pp.retain, false);
  eq(pp.dup, false);
  eq(pp.topic, "deskbot/dev-one/cmd");
  eq(pp.packetId, 42);
  eq(pp.payload, '{"id":"c1"}');

  const q0 = mqtt.decodePacket(mqtt.buildPublish("t/x", "hi", { qos: 0 }), 0);
  eq(q0.qos, 0);
  eq(q0.packetId, undefined);
  eq(q0.payload, "hi");
  const ret = mqtt.decodePacket(mqtt.buildPublish("t/x", "hi", { qos: 1, retain: true, packetId: 1 }), 0);
  eq(ret.retain, true);

  // UTF-8 payload survives round-trip
  const uni = mqtt.decodePacket(mqtt.buildPublish("t/x", "Salută! € 😀", { qos: 1, packetId: 5 }), 0);
  eq(uni.payload, "Salută! € 😀");

  eq(Array.from(mqtt.buildPuback(42)), [0x40, 0x02, 0x00, 0x2a]);
  eq(Array.from(mqtt.buildPingreq()), [0xc0, 0x00]);
  eq(Array.from(mqtt.buildDisconnect()), [0xe0, 0x00]);
  // large payload -> multi-byte remaining length
  const big = mqtt.buildPublish("t/x", "z".repeat(300), { qos: 1, packetId: 9 });
  ok(mqtt.encodeVarint(mqtt.decodePacket(big, 0).body.length).length === 2);
  eq(mqtt.decodePacket(big, 0).payload.length, 300);
});

check("decodePacket incomplete / CONNACK / PINGRESP / errors", () => {
  eq(mqtt.decodePacket(new Uint8Array([]), 0), null);
  eq(mqtt.decodePacket(new Uint8Array([0x20]), 0), null);
  eq(mqtt.decodePacket(new Uint8Array([0x20, 0x02, 0x00]), 0), null);   // truncated body
  const connackOk = mqtt.decodePacket(new Uint8Array([0x20, 0x02, 0x00, 0x00]), 0);
  eq(connackOk.type, 2);
  eq(connackOk.returnCode, 0);
  eq(connackOk.sessionPresent, false);
  const connackBad = mqtt.decodePacket(new Uint8Array([0x20, 0x02, 0x00, 0x05]), 0);
  eq(connackBad.returnCode, 5);
  const pong = mqtt.decodePacket(new Uint8Array([0xd0, 0x00]), 0);
  eq(pong.type, 13);
  const suback = mqtt.decodePacket(new Uint8Array([0x90, 0x03, 0x00, 0x07, 0x01]), 0);
  eq(suback.type, 9);
  eq(suback.packetId, 7);
  eq(suback.granted, [1]);
  assert.throws(() => mqtt.decodePacket(new Uint8Array([0x30, 0x01, 0x00]), 0));  // topic len missing
  assert.throws(() => mqtt.decodePacket(new Uint8Array([0x32, 0x02, 0x00, 0x05]), 0)); // bad body
});

check("TCP stream splitting and coalescing", () => {
  const a = new Uint8Array([0x20, 0x02, 0x00, 0x00]);                    // CONNACK
  const b = mqtt.buildPublish("deskbot/d/state", '{"online":true}', { qos: 1, packetId: 3 });
  const c = new Uint8Array([0xd0, 0x00]);                              // PINGRESP
  const all = mqtt.concat(a, b, c);
  const res = mqtt.decodePackets(all);
  eq(res.error, undefined);
  eq(res.rest.length, 0);
  eq(res.packets.length, 3);
  eq(res.packets[0].type, 2);
  eq(res.packets[1].type, 3);
  eq(res.packets[1].topic, "deskbot/d/state");
  eq(res.packets[1].payload, '{"online":true}');
  eq(res.packets[2].type, 13);

  // feed byte by byte, like a fragmented WebSocket stream
  let buf = new Uint8Array(0);
  const got = [];
  for (let i = 0; i < all.length; i++) {
    buf = mqtt.concat(buf, all.subarray(i, i + 1));
    const r = mqtt.decodePackets(buf);
    eq(r.error, undefined);
    got.push(...r.packets);
    buf = r.rest;
  }
  eq(got.length, 3);
  eq(got[1].payload, '{"online":true}');
  eq(buf.length, 0);

  // a partial tail is kept, complete packets before it are returned
  const cut = mqtt.concat(a, b.subarray(0, 3));
  const r2 = mqtt.decodePackets(cut);
  eq(r2.packets.length, 1);
  eq(r2.rest.length, 3);
  // malformed packet reports error and preserves the rest from the bad offset
  const bad = mqtt.concat(a, new Uint8Array([0x30, 0x01, 0x00]));
  const r3 = mqtt.decodePackets(bad);
  eq(r3.packets.length, 1);
  ok(typeof r3.error === "string" && r3.error.length > 0);
  eq(r3.rest[0], 0x30);
});

// ---------------------------------------------------------------- static checks
const read = (rel) => fs.readFileSync(path.join(DOCS, rel), "utf8");

check("PWA files exist", () => {
  for (const f of ["index.html", "style.css", "app.js", "remote-core.js", "mqtt-ws.js", "sw.js",
    "manifest.webmanifest", ".nojekyll", "icons/icon-192.png", "icons/icon-512.png"]) {
    ok(fs.existsSync(path.join(DOCS, f)), "missing docs/" + f);
  }
});

check("PNG icons are real and match manifest sizes", () => {
  const manifest = JSON.parse(read("manifest.webmanifest"));
  ok(manifest.icons.length >= 2);
  for (const icon of manifest.icons) {
    const buf = fs.readFileSync(path.join(DOCS, icon.src));
    eq(Array.from(buf.subarray(0, 8)), [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
    const w = buf.readUInt32BE(16);
    const h = buf.readUInt32BE(20);
    eq(icon.sizes, `${w}x${h}`);
    eq(icon.type, "image/png");
  }
  const sizes = manifest.icons.map((i) => i.sizes).sort();
  ok(sizes.includes("192x192") && sizes.includes("512x512"));
  eq(manifest.display, "standalone");
  eq(manifest.start_url, "./");
  eq(manifest.scope, "./");
  ok(manifest.name.includes("Deskbot"));
});

check("index.html: CSP, no inline script, local assets only", () => {
  const html = read("index.html");
  const csp = html.match(/Content-Security-Policy"\s+content="([^"]+)"/);
  ok(csp, "CSP meta missing");
  const c = csp[1];
  ok(c.includes("default-src 'self'"));
  ok(c.includes("script-src 'self'"));
  ok(c.includes("connect-src wss:"));
  ok(c.includes("style-src 'self'"));
  ok(!c.includes("unsafe-inline"));
  ok(!c.includes("unsafe-eval"));
  const scripts = [...html.matchAll(/<script([^>]*)>([\s\S]*?)<\/script>/g)];
  ok(scripts.length >= 1);
  for (const s of scripts) {
    ok(/src="\.\/app\.js"/.test(s[1]), "script must be the external app.js module");
    eq(s[2].trim(), "");                               // no inline script body
  }
  ok(html.includes('type="module"'));
  ok(!/https?:\/\//.test(html.replace(/placeholder="[^"]*"/g, "")), "no http(s) URLs in index.html");
  // every local reference resolves to a file in docs/
  for (const m of html.matchAll(/(?:href|src)="(\.\/[^"]+)"/g)) {
    const rel = m[1].replace(/^\.\//, "");
    if (rel === "") continue;
    ok(fs.existsSync(path.join(DOCS, rel)), "missing asset: " + rel);
  }
  for (const m of html.matchAll(/(?:href|src)="([^"]+)"/g)) {
    ok(!/^(https?:)?\/\//.test(m[1]), "external resource: " + m[1]);
    ok(m[1].startsWith("./") || m[1].startsWith("#"), "non-local href/src: " + m[1]);
  }
  // no inline style attributes or handlers (CSP forbids them anyway)
  ok(!/\sstyle="/.test(html));
  ok(!/\son[a-z]+="/.test(html));
  // ids used by app.js exist in the page
  const app = read("app.js");
  const ids = new Set([...html.matchAll(/id="([^"]+)"/g)].map((m) => m[1]));
  const used = new Set([...app.matchAll(/\$\("([^"]+)"\)/g)].map((m) => m[1]));
  for (const id of used) ok(ids.has(id), "app.js references missing id: " + id);
  ok(ids.has("sayMood") && ids.has("alarmDaily") && ids.has("chatLog") && ids.has("respLog"));
});

check("app.js / remote-core.js / mqtt-ws.js / sw.js stay offline and secret-free", () => {
  for (const f of ["app.js", "remote-core.js", "mqtt-ws.js", "sw.js", "style.css"]) {
    const txt = read(f);
    ok(!/https?:\/\//.test(txt), f + " must not contain http(s) URLs");
    ok(!/\bimport\s*\(/.test(txt), f + " must not use dynamic import()");
    ok(!/eval\s*\(|new Function/.test(txt), f + " must not use eval");
    ok(!/fetch\s*\(\s*["']https?:/.test(txt), f + " must not fetch remote URLs");
  }
  // app.js only loads local modules
  const app = read("app.js");
  for (const m of app.matchAll(/from\s+"([^"]+)"/g)) ok(m[1].startsWith("./"), "non-local import: " + m[1]);
  ok(app.includes('"serviceWorker" in navigator'));
  ok(app.includes("localStorage"));
  // chat warning shown to the user
  ok(read("index.html").includes("doar la AI"));
  ok(app.includes("parseReplyPayload"));
  ok(app.includes("parseStatePayload"));
  // MQTT client: WSS subprotocol, clean session, QoS 1, no retained publishes
  const mw = read("mqtt-ws.js");
  ok(mw.includes('new WebSocket(this.url, "mqtt")'));
  ok(mw.includes("clean: true"));
  ok(mw.includes("retain: false"));
  ok(!mw.includes("allowInsecure"));
  // secret values live only in localStorage; no hard-coded broker or credentials
  ok(!/hivemq\.cloud/i.test(read("app.js")));
  ok(!/password\s*[:=]\s*["'][^"']+["']/i.test(read("app.js")));
});

check("service worker precache list matches docs files", () => {
  const sw = read("sw.js");
  const assets = [...sw.matchAll(/"\.\/([^"]*)"/g)].map((m) => m[1]).filter((x) => x !== "");
  ok(assets.length >= 8);
  for (const rel of assets) ok(fs.existsSync(path.join(DOCS, rel)), "sw.js caches missing file: " + rel);
  ok(assets.includes("index.html"));
  ok(assets.includes("app.js"));
  ok(assets.includes("icons/icon-512.png"));
  ok(!sw.includes("http://") && !sw.includes("https://"));
  // the SW must not touch cross-origin or non-GET requests
  ok(sw.includes("req.method !== \"GET\""));
  ok(sw.includes("url.origin !== self.location.origin"));
});

if (failed) {
  console.error(`test_remote_pwa: ${failed} of ${checks} checks FAILED`);
  process.exit(1);
}
console.log(`test_remote_pwa: ${checks} checks passed`);
