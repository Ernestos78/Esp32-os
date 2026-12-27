// Minimal MQTT 3.1.1 client over WebSocket (WSS), enough for Deskbot Remote:
// CONNECT with username/password + clean session, SUBSCRIBE/PUBLISH QoS 1,
// PUBACK, PINGREQ/PINGRESP, DISCONNECT. No external libraries, no CDN.
// The pure packet functions are unit-tested by tests/test_remote_pwa.mjs.

const enc = new TextEncoder();
const dec = new TextDecoder();

export function encodeVarint(n) {
  if (!Number.isInteger(n) || n < 0) throw new Error("varint invalid");
  const out = [];
  do {
    let b = n % 128;
    n = Math.floor(n / 128);
    if (n > 0) b |= 0x80;
    out.push(b);
  } while (n > 0);
  return Uint8Array.from(out);
}

export function decodeVarint(bytes, offset = 0) {
  let value = 0;
  let mult = 1;
  for (let i = 0; i < 4; i++) {
    const p = offset + i;
    if (p >= bytes.length) return null;              // incomplete buffer
    const b = bytes[p];
    value += (b & 0x7f) * mult;
    if ((b & 0x80) === 0) return { value, bytes: i + 1 };
    mult *= 128;
  }
  throw new Error("varint prea lung");
}

export function concat(...parts) {
  let total = 0;
  for (const p of parts) total += p.length;
  const out = new Uint8Array(total);
  let off = 0;
  for (const p of parts) {
    out.set(p, off);
    off += p.length;
  }
  return out;
}

export function encStr(s) {
  const b = enc.encode(String(s == null ? "" : s));
  if (b.length > 65535) throw new Error("șir prea lung");
  const out = new Uint8Array(2 + b.length);
  out[0] = (b.length >> 8) & 0xff;
  out[1] = b.length & 0xff;
  out.set(b, 2);
  return out;
}

function packet(type, flags, body) {
  const rl = encodeVarint(body.length);
  const out = new Uint8Array(1 + rl.length + body.length);
  out[0] = ((type & 0x0f) << 4) | (flags & 0x0f);
  out.set(rl, 1);
  out.set(body, 1 + rl.length);
  return out;
}

export function buildConnect({ clientId, username = "", password = "", keepalive = 60, clean = true }) {
  let flags = clean ? 0x02 : 0x00;
  if (username) flags |= 0x80;
  if (password) flags |= 0x40;
  const parts = [
    encStr("MQTT"),
    Uint8Array.from([4, flags, (keepalive >> 8) & 0xff, keepalive & 0xff]),
    encStr(clientId),
  ];
  if (username) parts.push(encStr(username));
  if (password) parts.push(encStr(password));
  return packet(1, 0x00, concat(...parts));
}

export function buildSubscribe(packetId, topic, qos = 1) {
  return packet(8, 0x02, concat(
    Uint8Array.from([(packetId >> 8) & 0xff, packetId & 0xff]),
    encStr(topic),
    Uint8Array.from([qos & 0x03]),
  ));
}

export function buildPublish(topic, payload, { qos = 1, retain = false, packetId = 1 } = {}) {
  const p = typeof payload === "string" ? enc.encode(payload) : payload;
  const parts = [encStr(topic)];
  if (qos > 0) parts.push(Uint8Array.from([(packetId >> 8) & 0xff, packetId & 0xff]));
  parts.push(p);
  return packet(3, ((qos & 0x03) << 1) | (retain ? 0x01 : 0x00), concat(...parts));
}

export function buildPuback(packetId) {
  return packet(4, 0x00, Uint8Array.from([(packetId >> 8) & 0xff, packetId & 0xff]));
}

export function buildPingreq() {
  return Uint8Array.from([0xc0, 0x00]);
}

export function buildDisconnect() {
  return Uint8Array.from([0xe0, 0x00]);
}

// Returns null when the buffer does not yet contain a full packet.
export function decodePacket(bytes, offset = 0) {
  if (bytes.length - offset < 2) return null;
  const first = bytes[offset];
  const rl = decodeVarint(bytes, offset + 1);
  if (!rl) return null;
  const total = 1 + rl.bytes + rl.value;
  if (bytes.length - offset < total) return null;
  const bodyStart = offset + 1 + rl.bytes;
  const body = bytes.subarray(bodyStart, offset + total);
  const type = first >> 4;
  const flags = first & 0x0f;
  const res = { type, flags, body, total };
  if (type === 2) {                                  // CONNACK
    if (body.length < 2) throw new Error("CONNACK invalid");
    res.sessionPresent = (body[0] & 0x01) === 1;
    res.returnCode = body[1];
  } else if (type === 3) {                           // PUBLISH
    res.dup = (flags & 0x08) !== 0;
    res.qos = (flags >> 1) & 0x03;
    res.retain = (flags & 0x01) !== 0;
    if (body.length < 2) throw new Error("PUBLISH invalid");
    const tlen = (body[0] << 8) | body[1];
    if (body.length < 2 + tlen) throw new Error("topic invalid");
    res.topic = dec.decode(body.subarray(2, 2 + tlen));
    let pos = 2 + tlen;
    if (res.qos > 0) {
      if (body.length < pos + 2) throw new Error("packet id invalid");
      res.packetId = (body[pos] << 8) | body[pos + 1];
      pos += 2;
    }
    res.payload = dec.decode(body.subarray(pos));
  } else if (type === 4 || type === 9) {              // PUBACK / SUBACK
    if (body.length >= 2) res.packetId = (body[0] << 8) | body[1];
    if (type === 9) res.granted = Array.from(body.subarray(2));
  }
  return res;
}

// Splits a byte buffer into complete packets; `rest` holds an incomplete tail.
export function decodePackets(bytes) {
  const packets = [];
  let off = 0;
  while (off < bytes.length) {
    let p;
    try {
      p = decodePacket(bytes, off);
    } catch (e) {
      return { packets, error: e.message || String(e), rest: bytes.subarray(off) };
    }
    if (!p) break;
    packets.push(p);
    off += p.total;
  }
  return { packets, rest: bytes.subarray(off) };
}

export class MqttWsClient {
  constructor({ url, clientId, username, password, onState, onMessage, onLog }) {
    this.url = url;
    this.clientId = clientId;
    this.username = username;
    this.password = password;
    this.onState = onState || (() => {});
    this.onMessage = onMessage || (() => {});
    this.onLog = onLog || (() => {});
    this.ws = null;
    this.connected = false;
    this.closedByUser = false;
    this.nextPacketId = 1;
    this.rx = new Uint8Array(0);
    this.reconnectAttempt = 0;
    this.reconnectTimer = null;
    this.pingTimer = null;
    this.pingPending = false;
    this.rejected = false;
  }

  _log(msg, err = false) {
    this.onLog(msg, err);
  }

  connect() {
    this.closedByUser = false;
    this._open();
  }

  _open() {
    this._clearPing();
    this.rx = new Uint8Array(0);          // never mix bytes from an old socket
    this.pingPending = false;
    try {
      if (typeof WebSocket === "undefined") throw new Error("WebSocket indisponibil");
      this.ws = new WebSocket(this.url, "mqtt");
      this.ws.binaryType = "arraybuffer";
    } catch (e) {
      this.onState("error", e.message || String(e));
      this._scheduleReconnect();
      return;
    }
    this.onState("connecting");
    this.ws.onopen = () => {
      this._send(buildConnect({
        clientId: this.clientId,
        username: this.username,
        password: this.password,
        keepalive: 60,
        clean: true,
      }));
    };
    this.ws.onmessage = (ev) => { this._onData(ev.data); };
    this.ws.onerror = () => { this._log("Eroare WebSocket", true); };
    this.ws.onclose = () => {
      const was = this.connected;
      this.connected = false;
      this._clearPing();
      if (was) this.onState("offline", "conexiunea cu brokerul s-a închis");
      if (this.closedByUser) {
        // A refused CONNACK already reported "error"; keep that message on screen.
        if (this.rejected) {
          this.rejected = false;
          return;
        }
        this.onState("closed");
        return;
      }
      this._scheduleReconnect();
    };
  }

  async _onData(data) {
    let bytes;
    if (data instanceof ArrayBuffer) bytes = new Uint8Array(data);
    else if (ArrayBuffer.isView(data)) bytes = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    else if (data && typeof data.arrayBuffer === "function") bytes = new Uint8Array(await data.arrayBuffer());
    else return;
    const merged = new Uint8Array(this.rx.length + bytes.length);
    merged.set(this.rx, 0);
    merged.set(bytes, this.rx.length);
    const res = decodePackets(merged);
    this.rx = res.rest || new Uint8Array(0);
    if (res.error) {
      this._log("Pachet MQTT invalid: " + res.error, true);
      try { this.ws.close(); } catch { /* ignore */ }
      return;
    }
    for (const p of res.packets) this._handlePacket(p);
  }

  _handlePacket(p) {
    if (p.type === 2) {
      if (p.returnCode !== 0) {
        this.closedByUser = true;
        this.rejected = true;
        this.onState("error", "Brokerul a refuzat conectarea (cod " + p.returnCode + "). Verifică utilizatorul și parola.");
        try { this.ws.close(); } catch { /* ignore */ }
        return;
      }
      this.connected = true;
      this.reconnectAttempt = 0;
      this.pingPending = false;
      this._startPing();
      this.onState("online");
    } else if (p.type === 3) {
      if (p.qos === 1 && p.packetId != null) this._send(buildPuback(p.packetId));
      this.onMessage(p.topic, p.payload || "");
    } else if (p.type === 13) {
      this.pingPending = false;
    }
  }

  _startPing() {
    this._clearPing();
    this.pingTimer = setInterval(() => {
      if (!this.connected) return;
      if (this.pingPending) {
        this._log("Brokerul nu răspunde la PING; reconectez", true);
        try { this.ws.close(); } catch { /* ignore */ }
        return;
      }
      this.pingPending = true;
      this._send(buildPingreq());
    }, 25000);
  }

  _clearPing() {
    if (this.pingTimer) {
      clearInterval(this.pingTimer);
      this.pingTimer = null;
    }
  }

  _clearReconnect() {
    if (this.reconnectTimer) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
  }

  _scheduleReconnect() {
    if (this.closedByUser || this.reconnectTimer) return;
    const delay = Math.min(30000, 2000 * Math.pow(2, Math.min(this.reconnectAttempt, 4)));
    this.reconnectAttempt++;
    this.onState("reconnecting", "reîncerc în " + Math.round(delay / 1000) + " s");
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = null;
      if (!this.closedByUser) this._open();
    }, delay);
  }

  _pid() {
    this.nextPacketId = (this.nextPacketId % 65535) + 1;
    return this.nextPacketId;
  }

  _send(bytes) {
    try {
      if (this.ws && this.ws.readyState === 1) this.ws.send(bytes);
    } catch {
      this._log("Trimitere eșuată", true);
    }
  }

  subscribe(topic, qos = 1) {
    if (!this.connected) return false;
    this._send(buildSubscribe(this._pid(), topic, qos));
    return true;
  }

  publish(topic, payload, qos = 1) {
    if (!this.connected) return false;
    this._send(buildPublish(topic, payload, { qos, retain: false, packetId: this._pid() }));
    return true;
  }

  disconnect() {
    this.closedByUser = true;
    this._clearPing();
    this._clearReconnect();
    try {
      if (this.ws && this.ws.readyState === 1) this._send(buildDisconnect());
    } catch { /* ignore */ }
    try { if (this.ws) this.ws.close(); } catch { /* ignore */ }
    this.connected = false;
    this.rx = new Uint8Array(0);
    this.onState("closed");
  }
}
