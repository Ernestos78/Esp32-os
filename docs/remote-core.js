// Deskbot Remote — pure rules shared with firmware/idf/main/remote_core.h.
// Keep the limits and validators identical on both sides.

export const MOODS = [
  "neutral", "happy", "sad", "think", "angry", "sleepy", "love", "surprised", "wink",
  "cool", "dizzy", "shy", "excited", "party", "cyber",
];

export const ANIM_NAMES = [
  "scan", "loading", "wifi", "heartbeat", "dizzy", "glitch", "sleep", "stars", "peek",
  "clock", "alarm", "mic", "ping", "idea", "music", "confetti", "hourglass", "gears",
  "bored", "rain", "wave", "countdown",
];

export const LIMITS = {
  maxMsgBytes: 384,
  maxTextBytes: 200,
  maxIdBytes: 32,
  maxDeviceId: 24,
  minDeviceId: 3,
  maxHost: 96,
  maxUser: 64,
  maxPass: 128,
  maxSkewSec: 60,
  port: 8883,
};

export const TOPIC_ROOT = "deskbot";

const enc = new TextEncoder();

export function utf8Bytes(s) {
  return enc.encode(String(s)).length;
}

export function validDeviceId(id) {
  const s = String(id || "");
  if (s.length < LIMITS.minDeviceId || s.length > LIMITS.maxDeviceId) return false;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    const alnum = (c >= "a" && c <= "z") || (c >= "0" && c <= "9");
    if (!alnum && c !== "-") return false;
    if (c === "-" && (i === 0 || i === s.length - 1)) return false;
  }
  return true;
}

export function validCmdId(s) {
  return /^[A-Za-z0-9_-]{1,32}$/.test(String(s || ""));
}

// Same host rules as remote_core.h: DNS labels only, no scheme/slash/space.
export function validHost(host) {
  const h = String(host || "");
  const n = h.length;
  if (n < 4 || n > LIMITS.maxHost) return false;
  if (h[0] === "." || h[n - 1] === ".") return false;
  let label = 0;
  for (let i = 0; i < n; i++) {
    const c = h[i];
    if (c === ".") {
      if (label === 0) return false;
      label = 0;
      continue;
    }
    if (c === "-") {
      if (label === 0) return false;
      if (i + 1 < n && (h[i + 1] === "." || h[i + 1] === "-")) return false;
    } else if (!/[A-Za-z0-9]/.test(c)) {
      return false;
    }
    label++;
    if (label > 63) return false;
  }
  return label > 0;
}

// Broker URL for the browser: TLS WebSocket only, credentials never in the URL.
export function validateWssUrl(raw) {
  const s = String(raw || "").trim();
  if (!s) return { ok: false, error: "Lipsește URL-ul brokerului." };
  if (/\s/.test(s)) return { ok: false, error: "URL-ul conține spații." };
  if (!/^wss:\/\//i.test(s)) return { ok: false, error: "URL-ul trebuie să înceapă cu wss:// (TLS)." };
  let u;
  try {
    u = new URL(s);
  } catch {
    return { ok: false, error: "URL invalid." };
  }
  if (u.protocol !== "wss:") return { ok: false, error: "Doar wss:// este permis." };
  if (u.username || u.password) return { ok: false, error: "Nu pune utilizatorul sau parola în URL." };
  if (!u.hostname) return { ok: false, error: "Lipsește hostul brokerului." };
  if (u.port) {
    const p = Number(u.port);
    if (!Number.isInteger(p) || p < 1 || p > 65535) return { ok: false, error: "Port invalid." };
  }
  return { ok: true, url: s };
}

export function topicsFor(deviceId) {
  if (!validDeviceId(deviceId)) return null;
  return {
    cmd: `${TOPIC_ROOT}/${deviceId}/cmd`,
    state: `${TOPIC_ROOT}/${deviceId}/state`,
    resp: `${TOPIC_ROOT}/${deviceId}/resp`,
  };
}

export function newCommandId() {
  const a = new Uint8Array(12);
  if (typeof crypto !== "undefined" && crypto.getRandomValues) crypto.getRandomValues(a);
  else for (let i = 0; i < a.length; i++) a[i] = Math.floor(Math.random() * 256);
  return Array.from(a, (b) => b.toString(16).padStart(2, "0")).join("");
}

export function checkTimestamp(ts, nowSec) {
  if (!Number.isInteger(ts)) return { ok: false, reason: "bad" };
  if (!Number.isFinite(nowSec) || nowSec < 1700000000) return { ok: false, reason: "clock" };
  if (nowSec - ts > LIMITS.maxSkewSec) return { ok: false, reason: "expired" };
  if (ts - nowSec > LIMITS.maxSkewSec) return { ok: false, reason: "future" };
  return { ok: true, reason: "" };
}

// Numbers arrive from form fields as strings; reject null, booleans and blanks
// so Number() coercion can never turn them into 0.
function toInt(v) {
  if (v === null || v === undefined || typeof v === "boolean") return NaN;
  if (typeof v === "string" && !/^-?\d+$/.test(v.trim())) return NaN;
  const n = Number(v);
  return Number.isInteger(n) ? n : NaN;
}

function cleanText(text) {
  const t = String(text == null ? "" : text);
  if (!t.trim()) throw new Error("Textul este gol.");
  if (utf8Bytes(t) > LIMITS.maxTextBytes) {
    throw new Error(`Textul depășește ${LIMITS.maxTextBytes} bytes (UTF-8).`);
  }
  return t;
}

// Builds the command JSON object sent on deskbot/<id>/cmd.
export function makeCommand(kind, fields = {}, nowSec = Math.floor(Date.now() / 1000), id = newCommandId()) {
  if (!validCmdId(id)) throw new Error("ID de comandă invalid.");
  if (!Number.isInteger(nowSec) || nowSec < 1700000000) throw new Error("Ceasul browserului nu este sincronizat.");
  const base = { id, cmd: kind, ts: nowSec };
  switch (kind) {
    case "say": {
      const mood = fields.mood || "happy";
      if (!MOODS.includes(mood)) throw new Error("Expresie necunoscută.");
      return { ...base, text: cleanText(fields.text), mood };
    }
    case "mood": {
      if (!MOODS.includes(fields.mood)) throw new Error("Expresie necunoscută.");
      return { ...base, mood: fields.mood };
    }
    case "anim": {
      const anim = toInt(fields.anim);
      if (!Number.isInteger(anim) || anim < 0 || anim >= ANIM_NAMES.length) throw new Error("Animație invalidă.");
      return { ...base, anim };
    }
    case "chat":
      return { ...base, text: cleanText(fields.text) };
    case "alarm": {
      const hour = toInt(fields.hour);
      const minute = toInt(fields.minute);
      if (!Number.isInteger(hour) || hour < 0 || hour > 23) throw new Error("Ora trebuie să fie 0–23.");
      if (!Number.isInteger(minute) || minute < 0 || minute > 59) throw new Error("Minutul trebuie să fie 0–59.");
      return { ...base, hour, minute, daily: fields.daily !== false };
    }
    case "alarm_off":
      return base;
    default:
      throw new Error("Comandă necunoscută.");
  }
}

export function parseStatePayload(text) {
  try {
    const o = JSON.parse(String(text || ""));
    if (!o || typeof o !== "object" || typeof o.online !== "boolean") return null;
    return { online: o.online, reason: typeof o.reason === "string" ? o.reason : "" };
  } catch {
    return null;
  }
}

export function parseReplyPayload(text) {
  try {
    const o = JSON.parse(String(text || ""));
    if (!o || typeof o !== "object" || Array.isArray(o) || typeof o.ok !== "boolean") return null;
    return {
      id: typeof o.id === "string" ? o.id : "",
      ok: o.ok === true,
      text: typeof o.text === "string" ? o.text : "",
      mood: typeof o.mood === "string" ? o.mood : "",
      error: typeof o.error === "string" ? o.error : "",
    };
  } catch {
    return null;
  }
}

export function reasonLabel(reason) {
  switch (reason) {
    case "ai_ram": return "cerere AI prioritară (RAM internă redusă)";
    case "low_ram": return "RAM internă redusă";
    case "disabled": return "telecomanda este oprită";
    case "config": return "setări schimbate";
    case "no_wifi": return "robotul nu are WiFi";
    case "no_time": return "se așteaptă ceasul (NTP)";
    case "boot": return "robotul pornește";
    case "lost": return "conexiunea cu brokerul s-a pierdut";
    default: return reason || "offline";
  }
}
