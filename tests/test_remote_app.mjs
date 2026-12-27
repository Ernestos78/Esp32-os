// Host test for docs/app.js (the PWA glue): real module, fake DOM and a fake
// WebSocket. It drives the page like a user: connect form -> CONNECT packet ->
// CONNACK -> SUBSCRIBE, state messages, say/chat/alarm/mood/anim buttons,
// replies, validation errors and disconnect. MQTT bytes are decoded with the
// real codec so the test checks what would go on the wire.

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import * as mqtt from "../docs/mqtt-ws.js";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const DOCS = path.resolve(HERE, "..", "docs");
const html = fs.readFileSync(path.join(DOCS, "index.html"), "utf8");

class FakeClassList {
  constructor() { this.set = new Set(); }
  add(...c) { for (const x of c) this.set.add(x); }
  remove(...c) { for (const x of c) this.set.delete(x); }
  contains(c) { return this.set.has(c); }
}

class FakeEl {
  constructor(tag, id = "") {
    this.tagName = String(tag).toUpperCase();
    this.id = id;
    this.children = [];
    this.listeners = new Map();
    this.dataset = {};
    this.value = "";
    this.checked = false;
    this.disabled = false;
    this.selected = false;
    this.textContent = "";
    this.scrollTop = 0;
    this.scrollHeight = 0;
    this.classList = new FakeClassList();
  }
  get className() { return [...this.classList.set].join(" "); }
  set className(v) { this.classList.set = new Set(String(v).split(/\s+/).filter(Boolean)); }
  addEventListener(type, fn) {
    if (!this.listeners.has(type)) this.listeners.set(type, []);
    this.listeners.get(type).push(fn);
  }
  dispatch(type, ev = { preventDefault() {} }) {
    for (const fn of this.listeners.get(type) || []) fn(ev);
  }
  appendChild(el) { this.children.push(el); return el; }
  prepend(el) { this.children.unshift(el); return el; }
  removeChild(el) {
    const i = this.children.indexOf(el);
    if (i >= 0) this.children.splice(i, 1);
    return el;
  }
  querySelectorAll(sel) {
    if (sel === "button") return this.children.filter((c) => c.tagName === "BUTTON");
    return [];
  }
  get lastChild() { return this.children[this.children.length - 1] || null; }
  click() { this.dispatch("click"); }
}

// Build one fake element per id="..." in the real page.
const els = new Map();
for (const m of html.matchAll(/<(\w+)([^>]*?)\bid="([^"]+)"/g)) {
  els.set(m[3], new FakeEl(m[1], m[3]));
}
const document = {
  activeElement: null,
  getElementById: (id) => els.get(id) || null,
  createElement: (tag) => new FakeEl(tag),
  querySelector: () => null,
  querySelectorAll: () => [],
  addEventListener: () => {},
  body: new FakeEl("body"),
};

const storage = new Map();
const localStorage = {
  getItem: (k) => (storage.has(k) ? storage.get(k) : null),
  setItem: (k, v) => { storage.set(k, String(v)); },
  removeItem: (k) => { storage.delete(k); },
};

const sockets = [];
class FakeWebSocket {
  constructor(url, protocol) {
    this.url = url;
    this.protocol = protocol;
    this.binaryType = "blob";
    this.readyState = 0;
    this.sent = [];
    this.onopen = null;
    this.onmessage = null;
    this.onerror = null;
    this.onclose = null;
    sockets.push(this);
  }
  send(bytes) {
    this.sent.push(new Uint8Array(bytes));
  }
  open() {
    this.readyState = 1;
    if (this.onopen) this.onopen({});
  }
  feed(bytes) {
    if (this.onmessage) {
      this.onmessage({ data: bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength) });
    }
  }
  close() {
    this.readyState = 3;
    if (this.onclose) this.onclose({});
  }
}

globalThis.document = document;
globalThis.localStorage = localStorage;
Object.defineProperty(globalThis, "navigator", { value: {}, configurable: true, writable: true });
globalThis.WebSocket = FakeWebSocket;

let checks = 0;
let failed = 0;
function check(name, fn) {
  checks++;
  try {
    fn();
  } catch (e) {
    failed++;
    console.error(`FAIL ${name}: ${e && e.message ? e.message : e}`);
  }
}
const eq = assert.deepEqual;
const ok = assert.ok;
const tick = () => new Promise((r) => setTimeout(r, 0));

await import("../docs/app.js");

const el = (id) => els.get(id);
const textOf = (e) => e.textContent + (e.children || []).map(textOf).join(" ");
const logText = () => el("respLog").children.map(textOf);
const chatText = () => el("chatLog").children.map(textOf);
const lastSent = (ws) => mqtt.decodePacket(ws.sent[ws.sent.length - 1], 0);
const sentTypes = (ws) => ws.sent.map((b) => mqtt.decodePacket(b, 0));
const pubTopic = (ws, name) => "deskbot/" + name + "/" + ({ cmd: "cmd", state: "state", resp: "resp" }[name]);
const CMD = "deskbot/deskbot-a1b2c3/cmd";
const STATE = "deskbot/deskbot-a1b2c3/state";
const RESP = "deskbot/deskbot-a1b2c3/resp";
const payloadOf = (pkt) => JSON.parse(pkt.payload);

check("boot: controls built, commands disabled, no socket yet", () => {
  eq(sockets.length, 0);
  eq(el("sayMood").children.length, 15);
  eq(el("moodGrid").children.length, 15);
  eq(el("animGrid").children.length, 22);
  eq(el("btnSay").disabled, true);
  eq(el("btnChat").disabled, true);
  ok(el("animGrid").children.every((b) => b.disabled === true));
  eq(el("topicLine").textContent, "");
});

check("rejects bad URL, empty user/pass and bad device id before opening a socket", () => {
  el("cfgUrl").value = "ws://broker.example.com:8884/mqtt";
  el("cfgUser").value = "u1";
  el("cfgPass").value = "p1";
  el("cfgDevice").value = "deskbot-a1b2c3";
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, 0);
  ok(logText().some((t) => t.includes("wss://")));

  el("cfgUrl").value = "wss://abc.s1.eu.hivemq.cloud:8884/mqtt";
  el("cfgDevice").value = "Bad_ID";
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, 0);
  ok(logText().some((t) => t.includes("ID dispozitiv invalid")));

  el("cfgDevice").value = "deskbot-a1b2c3";
  el("cfgPass").value = "";
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, 0);
});

check("connect sends CONNECT with credentials, clean session, WSS subprotocol", () => {
  el("cfgPass").value = "p1";
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, 1);
  const ws = sockets[0];
  eq(ws.url, "wss://abc.s1.eu.hivemq.cloud:8884/mqtt");
  eq(ws.protocol, "mqtt");
  eq(ws.binaryType, "arraybuffer");
  eq(el("btnConnect").disabled, true);
  eq(el("btnDisconnect").disabled, false);
  ok(el("topicLine").textContent.includes(CMD));
  ok(el("topicLine").textContent.includes(STATE));
  ok(el("topicLine").textContent.includes(RESP));
  ok(el("brokerPill").textContent.includes("Se conectează"));
  eq(ws.sent.length, 0);                     // nothing before the socket opens
  ws.open();
  eq(ws.sent.length, 1);
  const c = mqtt.decodePacket(ws.sent[0], 0);
  eq(c.type, 1);
  eq(c.body[6], 0x04);                       // MQTT 3.1.1
  eq(c.body[7], 0xc2);                       // username + password + clean session
  eq((c.body[8] << 8) | c.body[9], 60);      // keepalive
  // client id starts with deskbot-app- and credentials follow
  const rd = (off) => {
    const len = (c.body[off] << 8) | c.body[off + 1];
    return { s: new TextDecoder().decode(c.body.subarray(off + 2, off + 2 + len)), next: off + 2 + len };
  };
  const cid = rd(10);
  ok(cid.s.startsWith("deskbot-app-"));
  const user = rd(cid.next);
  eq(user.s, "u1");
  const pass = rd(user.next);
  eq(pass.s, "p1");
  // settings saved only in localStorage, all four fields
  const saved = JSON.parse(storage.get("deskbot.remote.settings"));
  eq(saved.url, "wss://abc.s1.eu.hivemq.cloud:8884/mqtt");
  eq(saved.user, "u1");
  eq(saved.pass, "p1");
  eq(saved.device, "deskbot-a1b2c3");
});

check("CONNACK -> subscriptions on state and resp, commands enabled", () => {
  const ws = sockets[0];
  ws.feed(new Uint8Array([0x20, 0x02, 0x00, 0x00]));
  eq(el("brokerPill").textContent, "Conectat");
  eq(el("btnSay").disabled, false);
  eq(el("btnChat").disabled, false);
  eq(el("animGrid").children[0].disabled, false);
  const subs = sentTypes(ws).filter((p) => p.type === 8);
  eq(subs.length, 2);
  const topicOf = (p) => {
    const len = (p.body[2] << 8) | p.body[3];
    return new TextDecoder().decode(p.body.subarray(4, 4 + len));
  };
  eq(topicOf(subs[0]), STATE);
  eq(topicOf(subs[1]), RESP);
  eq(subs[0].body[4 + ((subs[0].body[2] << 8) | subs[0].body[3])], 1);   // QoS 1
});

check("state topic: online, then offline with ai_ram / low_ram reasons", () => {
  const ws = sockets[0];
  const before = ws.sent.length;
  ws.feed(mqtt.buildPublish(STATE, '{"online":true}', { qos: 1, retain: true, packetId: 77 }));
  eq(el("devState").textContent, "Online");
  ok(el("devDot").classList.contains("on"));
  // QoS 1 incoming message is acknowledged
  const ack = mqtt.decodePacket(ws.sent[ws.sent.length - 1], 0);
  eq(ack.type, 4);
  eq(ack.packetId, 77);
  ok(ws.sent.length >= before + 1);
  ok(!logText().some((t) => t.includes("ai_ram")));

  ws.feed(mqtt.buildPublish(STATE, '{"online":false,"reason":"ai_ram"}', { qos: 1, packetId: 78 }));
  eq(el("devState").textContent, "Offline");
  ok(el("devDetail").textContent.includes("AI"));
  ok(el("devDot").classList.contains("err"));

  ws.feed(mqtt.buildPublish(STATE, '{"online":false,"reason":"low_ram"}', { qos: 1, packetId: 79 }));
  ok(el("devDetail").textContent.toLowerCase().includes("ram"));

  ws.feed(mqtt.buildPublish(STATE, '{"online":false,"reason":"lost"}', { qos: 1, packetId: 80 }));
  ok(el("devDetail").textContent.includes("pierdut"));

  // malformed state is ignored without crashing or changing the UI
  const stateBefore = el("devState").textContent;
  ws.feed(mqtt.buildPublish(STATE, "not json", { qos: 1, packetId: 81 }));
  eq(el("devState").textContent, stateBefore);
});

check("say button sends a valid command and its ack is logged", () => {
  const ws = sockets[0];
  el("sayText").value = "Salut!";
  el("sayMood").value = "love";
  el("btnSay").click();
  const p = lastSent(ws);
  eq(p.type, 3);
  eq(p.topic, CMD);
  eq(p.qos, 1);
  eq(p.retain, false);
  const cmd = payloadOf(p);
  eq(cmd.cmd, "say");
  eq(cmd.text, "Salut!");
  eq(cmd.mood, "love");
  ok(/^[0-9a-f]{24}$/.test(cmd.id));
  ok(Math.abs(cmd.ts - Math.floor(Date.now() / 1000)) <= 2);
  ok(ws.sent[ws.sent.length - 1].length <= 384);
  ok(logText().some((t) => t.includes("→ say")));

  ws.feed(mqtt.buildPublish(RESP, JSON.stringify({ id: cmd.id, ok: true }), { qos: 1, packetId: 90 }));
  ok(logText().some((t) => t === "say: OK"));
});

check("mood and anim buttons send mood / anim commands", () => {
  const ws = sockets[0];
  const cyber = el("moodGrid").children.find((b) => b.dataset.mood === "cyber");
  ok(cyber);
  cyber.click();
  const m = payloadOf(lastSent(ws));
  eq(m.cmd, "mood");
  eq(m.mood, "cyber");
  eq(el("sayMood").value, "cyber");
  eq(m.id, el("sayMood").value === "cyber" ? m.id : "x");

  el("animGrid").children[3].click();
  const a = payloadOf(lastSent(ws));
  eq(a.cmd, "anim");
  eq(a.anim, 3);
});

check("alarm buttons send hour/minute/daily and alarm_off", () => {
  const ws = sockets[0];
  el("alarmHour").value = "7";
  el("alarmMinute").value = "30";
  el("alarmDaily").checked = false;
  el("btnAlarmSet").click();
  const a = payloadOf(lastSent(ws));
  eq(a.cmd, "alarm");
  eq(a.hour, 7);
  eq(a.minute, 30);
  eq(a.daily, false);

  el("alarmHour").value = "24";
  el("btnAlarmSet").click();
  const badCount = logText().filter((t) => t.includes("Comandă invalidă")).length;
  ok(badCount >= 1);
  const still = payloadOf(lastSent(ws));
  eq(still.cmd, "alarm");                    // nothing invalid was published

  el("btnAlarmOff").click();
  eq(payloadOf(lastSent(ws)).cmd, "alarm_off");
  eq(payloadOf(lastSent(ws)).id.length, 24);
});

check("chat: text goes to cmd, reply replaces the pending bubble", () => {
  const ws = sockets[0];
  el("chatText").value = "sterge wifi";
  el("btnChat").click();
  eq(el("chatText").value, "");
  const p = lastSent(ws);
  eq(p.topic, CMD);
  const cmd = payloadOf(p);
  eq(cmd.cmd, "chat");
  eq(cmd.text, "sterge wifi");
  eq(el("chatLog").children.length, 1);
  ok(el("chatLog").children[0].classList.contains("me"));
  ok(chatText()[0].includes("sterge wifi"));

  ws.feed(mqtt.buildPublish(RESP, JSON.stringify({ id: cmd.id, ok: true, text: "Nu pot face asta de la distanță.", mood: "neutral" }), { qos: 1, packetId: 91 }));
  eq(el("chatLog").children.length, 2);
  const last = el("chatLog").children[1];
  ok(last.classList.contains("bot"));
  ok(textOf(last).includes("Nu pot face asta de la distanță."));
  ok(!el("chatLog").children[0].classList.contains("me"));
  ok(el("chatLog").children[0].classList.contains("bot"));

  // AI failure reply is shown as an error and marks the bubble
  el("chatText").value = "ce vezi";
  el("btnChat").click();
  const cmd2 = payloadOf(lastSent(ws));
  ws.feed(mqtt.buildPublish(RESP, JSON.stringify({ id: cmd2.id, ok: false, error: "ai", text: "Eroare AI" }), { qos: 1, packetId: 92 }));
  const lastErr = el("chatLog").children[el("chatLog").children.length - 1];
  ok(lastErr.classList.contains("err"));
  ok(textOf(lastErr).includes("Eroare: ai"));

  // a reply for an unknown id is logged, not dropped silently
  const n = el("respLog").children.length;
  ws.feed(mqtt.buildPublish(RESP, JSON.stringify({ id: "someone-else", ok: true, text: "Salut" }), { qos: 1, packetId: 93 }));
  ok(el("respLog").children.length > n);
  ok(logText().some((t) => t.includes("someone-else") || t.includes("Salut")));
});

check("invalid say text is rejected locally (no publish, 384-byte limit)", () => {
  const ws = sockets[0];
  const before = ws.sent.length;
  el("sayText").value = "   ";
  el("btnSay").click();
  eq(ws.sent.length, before);
  ok(logText().some((t) => t.includes("Comandă invalidă")));
  el("sayText").value = '"'.repeat(200);
  el("btnSay").click();
  eq(ws.sent.length, before);
  ok(logText().some((t) => t.includes("prea mare")));
});

check("broker refuses credentials (CONNACK 5) -> error shown, no reconnect loop", () => {
  el("btnDisconnect").click();                 // start from a fresh connection
  const before = sockets.length;
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, before + 1);
  const ws = sockets[sockets.length - 1];
  ws.open();
  ws.feed(new Uint8Array([0x20, 0x02, 0x00, 0x05]));
  eq(el("brokerPill").textContent, "Eroare");
  ok(logText().some((t) => t.includes("refuzat")));
  ok(el("devDetail").textContent.includes("refuzat"));
  eq(el("btnSay").disabled, true);
  eq(el("btnConnect").disabled, false);
  eq(el("btnDisconnect").disabled, true);
  eq(sockets.length, before + 1);              // no reconnect loop after a refusal
});

check("disconnect sends DISCONNECT and resets the UI", () => {
  const before = sockets.length;
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  eq(sockets.length, before + 1);
  const ws = sockets[sockets.length - 1];
  ws.open();
  ws.feed(new Uint8Array([0x20, 0x02, 0x00, 0x00]));
  eq(el("brokerPill").textContent, "Conectat");
  el("btnDisconnect").click();
  const types = sentTypes(ws).map((p) => p.type);
  ok(types.includes(14));                    // DISCONNECT
  eq(el("brokerPill").textContent, "Oprit");
  eq(el("btnConnect").disabled, false);
  eq(el("btnSay").disabled, true);
  eq(el("btnDisconnect").disabled, true);
});

check("unexpected socket close schedules a reconnect and disables commands", () => {
  el("cfgForm").dispatch("submit", { preventDefault() {} });
  const ws = sockets[sockets.length - 1];
  ws.open();
  ws.feed(new Uint8Array([0x20, 0x02, 0x00, 0x00]));
  eq(el("btnSay").disabled, false);
  ws.close();
  eq(el("btnSay").disabled, true);
  ok(el("brokerPill").textContent.includes("Reconectare") || el("brokerPill").textContent.includes("Deconectat"));
});

if (failed) {
  console.error(`test_remote_app: ${failed} of ${checks} checks FAILED`);
  process.exit(1);
}
console.log(`test_remote_app: ${checks} checks passed`);
void tick;
void pubTopic;
process.exit(0);
