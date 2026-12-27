import {
  MOODS, ANIM_NAMES, LIMITS, topicsFor, validateWssUrl, validDeviceId, makeCommand,
  parseStatePayload, parseReplyPayload, reasonLabel, utf8Bytes,
} from "./remote-core.js";
import { MqttWsClient } from "./mqtt-ws.js";

const $ = (id) => document.getElementById(id);
const STORE_KEY = "deskbot.remote.settings";
const ACK_TIMEOUT_MS = 15000;
// Chat can wait for a provider fallback on the robot; the AI request itself
// uses a 30 s network timeout per provider.
const CHAT_TIMEOUT_MS = 65000;

let client = null;
let topics = null;
let settings = { url: "", user: "", pass: "", device: "" };
const pending = new Map();
const lateChat = new Set();          // chat ids that timed out but are still awaited

function logLine(text, cls, meta) {
  const box = $("respLog");
  if (!box) return;
  const el = document.createElement("div");
  el.className = "line" + (cls ? " " + cls : "");
  el.textContent = text;
  if (meta) {
    const sm = document.createElement("small");
    sm.textContent = meta;
    el.appendChild(sm);
  }
  box.prepend(el);
  while (box.children.length > 40) box.removeChild(box.lastChild);
}

function chatLine(text, cls, meta) {
  const box = $("chatLog");
  if (!box) return null;
  const el = document.createElement("div");
  el.className = "line" + (cls ? " " + cls : "");
  el.textContent = text;
  if (meta) {
    const sm = document.createElement("small");
    sm.textContent = meta;
    el.appendChild(sm);
  }
  box.appendChild(el);
  while (box.children.length > 60) box.removeChild(box.firstChild);
  box.scrollTop = box.scrollHeight;
  return el;
}

function setPill(text, cls) {
  const p = $("brokerPill");
  if (!p) return;
  p.textContent = text;
  p.className = "pill" + (cls ? " " + cls : "");
}

function setDev(online, title, detail, dotCls) {
  const d = $("devDot");
  if (d) d.className = "dot" + (dotCls ? " " + dotCls : "");
  const s = $("devState");
  if (s) s.textContent = title;
  const t = $("devDetail");
  if (t) t.textContent = detail;
}

function setCommandsEnabled(on) {
  for (const id of ["btnSay", "btnChat", "btnAlarmSet", "btnAlarmOff"]) {
    const b = $(id);
    if (b) b.disabled = !on;
  }
  const grids = [$("moodGrid"), $("animGrid")];
  for (const g of grids) {
    if (!g) continue;
    for (const b of g.querySelectorAll("button")) b.disabled = !on;
  }
}

function buildControls() {
  const sel = $("sayMood");
  if (sel) {
    for (const m of MOODS) {
      const o = document.createElement("option");
      o.value = m;
      o.textContent = m;
      if (m === "happy") o.selected = true;
      sel.appendChild(o);
    }
  }
  const mg = $("moodGrid");
  if (mg) {
    for (const m of MOODS) {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = m;
      b.dataset.mood = m;
      b.addEventListener("click", () => {
        sendCommand("mood", { mood: m });
        const sm = $("sayMood");
        if (sm) sm.value = m;
      });
      mg.appendChild(b);
    }
  }
  const ag = $("animGrid");
  if (ag) {
    ANIM_NAMES.forEach((name, i) => {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = `${i} · ${name}`;
      b.addEventListener("click", () => sendCommand("anim", { anim: i }));
      ag.appendChild(b);
    });
  }
}

function loadSettings() {
  try {
    const raw = localStorage.getItem(STORE_KEY);
    if (!raw) return;
    const o = JSON.parse(raw);
    if (!o || typeof o !== "object") return;
    settings = {
      url: typeof o.url === "string" ? o.url : "",
      user: typeof o.user === "string" ? o.user : "",
      pass: typeof o.pass === "string" ? o.pass : "",
      device: typeof o.device === "string" ? o.device : "",
    };
  } catch { /* localStorage blocked or corrupt */ }
}

function saveSettings() {
  try {
    localStorage.setItem(STORE_KEY, JSON.stringify(settings));
  } catch { /* ignore quota / private mode */ }
}

function fillForm() {
  const set = (id, v) => { const el = $(id); if (el) el.value = v || ""; };
  set("cfgUrl", settings.url);
  set("cfgUser", settings.user);
  set("cfgPass", settings.pass);
  set("cfgDevice", settings.device);
}

function onBrokerState(state, detail) {
  if (state === "connecting") {
    setPill("Se conectează…", "busy");
    setDev(false, "Se conectează la broker…", "Aștept CONNACK de la broker.", "wait");
  } else if (state === "reconnecting") {
    setPill("Reconectare…", "busy");
    setDev(false, "Reconectare…", detail || "", "wait");
  } else if (state === "online") {
    setPill("Conectat", "online");
    setDev(false, "Se așteaptă robotul…", "Broker conectat. Robotul publică starea lui când e pornit.", "wait");
    if (topics && client) {
      client.subscribe(topics.state, 1);
      client.subscribe(topics.resp, 1);
    }
    setCommandsEnabled(true);
    logLine("Conectat la broker.", "", topics ? topics.cmd : "");
  } else if (state === "offline") {
    setPill("Deconectat", "err");
    setDev(false, "Robot offline", reasonLabel(detail || "lost"), "err");
    setCommandsEnabled(false);
  } else if (state === "error") {
    setPill("Eroare", "err");
    setDev(false, "Eroare broker", detail || "conexiune eșuată", "err");
    setCommandsEnabled(false);
    const bc = $("btnConnect");
    if (bc) bc.disabled = false;
    const bd = $("btnDisconnect");
    if (bd) bd.disabled = true;
    logLine("Eroare: " + (detail || "conexiune eșuată"), "err");
  } else if (state === "closed") {
    setPill("Oprit", "");
    setDev(false, "Deconectat", "Apasă Conectează pentru a porni telecomanda.", "");
    setCommandsEnabled(false);
    failPending("Deconectat de la broker.");
  }
}

function showChatReply(rep) {
  if (rep.ok) {
    chatLine(rep.text || "(răspuns gol)", "bot", rep.mood ? "expresie: " + rep.mood : "");
  } else {
    chatLine("Eroare: " + (rep.error || "AI indisponibil") + (rep.text ? " — " + rep.text : ""), "err");
  }
}

function failPending(reason) {
  for (const [id, p] of pending) {
    clearTimeout(p.timer);
    pending.delete(id);
    if (p.kind === "chat") {
      if (p.el) p.el.classList.add("err");
      chatLine("Fără răspuns: " + reason, "err");
    }
  }
}

function onMessage(topic, payload) {
  if (!topics) return;
  if (topic === topics.state) {
    const st = parseStatePayload(payload);
    if (!st) return;
    if (st.online) {
      setDev(true, "Online", "Robotul e conectat la broker.", "on");
    } else {
      const why = reasonLabel(st.reason);
      setDev(false, "Offline", why, "err");
      logLine("Robot offline: " + why, "err", st.reason);
    }
    return;
  }
  if (topic === topics.resp) {
    const rep = parseReplyPayload(payload);
    if (!rep) return;
    const p = rep.id ? pending.get(rep.id) : null;
    if (p) {
      clearTimeout(p.timer);
      pending.delete(rep.id);
      if (p.kind === "chat") {
        showChatReply(rep);
      } else if (rep.ok) {
        logLine(`${p.kind}: OK`, "", rep.text || "");
      } else {
        logLine(`${p.kind}: eroare — ${rep.error || "necunoscută"}`, "err", rep.text || "");
      }
    } else if (rep.id && lateChat.has(rep.id)) {
      lateChat.delete(rep.id);
      showChatReply(rep);
    } else {
      logLine("Răspuns: " + (rep.text || (rep.ok ? "OK" : rep.error || "eroare")), rep.ok ? "" : "err");
    }
  }
}

function sendCommand(kind, fields) {
  if (!client || !client.connected || !topics) {
    logLine("Neconectat la broker.", "err");
    return;
  }
  let cmd;
  try {
    cmd = makeCommand(kind, fields, Math.floor(Date.now() / 1000));
  } catch (e) {
    logLine("Comandă invalidă: " + (e.message || e), "err");
    return;
  }
  const payload = JSON.stringify(cmd);
  if (utf8Bytes(payload) > LIMITS.maxMsgBytes) {
    logLine("Mesaj prea mare (max " + LIMITS.maxMsgBytes + " bytes).", "err");
    return;
  }
  if (!client.publish(topics.cmd, payload, 1)) {
    logLine("Trimitere eșuată: nu sunt conectat.", "err");
    return;
  }
  let el = null;
  if (kind === "chat") {
    el = chatLine(cmd.text, "me", "eu · " + new Date().toLocaleTimeString("ro-RO"));
  }
  const p = { kind, el, timer: 0 };
  const waitMs = kind === "chat" ? CHAT_TIMEOUT_MS : ACK_TIMEOUT_MS;
  p.timer = setTimeout(() => {
    if (!pending.has(cmd.id)) return;
    pending.delete(cmd.id);
    if (kind === "chat") {
      chatLine("Răspunsul întârzie. Robotul încă procesează; răspunsul apare când vine.", "err");
      lateChat.add(cmd.id);
      while (lateChat.size > 16) lateChat.delete(lateChat.values().next().value);
    } else {
      logLine(`${kind}: timeout (fără răspuns de la robot)`, "err");
    }
  }, waitMs);
  pending.set(cmd.id, p);
  logLine(`→ ${kind}`, "", payload);
}

function disconnectBroker() {
  if (client) {
    client.disconnect();
    client = null;
  }
  topics = null;
  const b = $("btnConnect");
  if (b) b.disabled = false;
  const d = $("btnDisconnect");
  if (d) d.disabled = true;
}

function connectBroker(ev) {
  if (ev) ev.preventDefault();
  const url = validateWssUrl($("cfgUrl").value);
  if (!url.ok) {
    logLine(url.error, "err");
    setPill("Config invalid", "err");
    return;
  }
  const user = $("cfgUser").value.trim();
  const pass = $("cfgPass").value;
  const device = $("cfgDevice").value.trim().toLowerCase();
  if (!user) { logLine("Lipsește utilizatorul brokerului.", "err"); return; }
  if (!pass) { logLine("Lipsește parola brokerului.", "err"); return; }
  if (!validDeviceId(device)) {
    logLine("ID dispozitiv invalid: 3–24 caractere, litere mici, cifre și „-” (nu la început/sfârșit).", "err");
    return;
  }
  settings = { url: url.url, user, pass, device };
  saveSettings();
  if (client) client.disconnect();
  pending.clear();
  lateChat.clear();
  topics = topicsFor(device);
  const tl = $("topicLine");
  if (tl) tl.textContent = `${topics.cmd}  ·  ${topics.state}  ·  ${topics.resp}`;
  setPill("Se conectează…", "busy");
  const clientId = "deskbot-app-" + Array.from({ length: 8 }, () => Math.floor(Math.random() * 16).toString(16)).join("");
  client = new MqttWsClient({
    url: url.url,
    clientId,
    username: user,
    password: pass,
    onState: onBrokerState,
    onMessage,
    onLog: (msg, isErr) => logLine(msg, isErr ? "err" : ""),
  });
  const b = $("btnConnect");
  if (b) b.disabled = true;
  const d = $("btnDisconnect");
  if (d) d.disabled = false;
  client.connect();
}

function bindUi() {
  const form = $("cfgForm");
  if (form) form.addEventListener("submit", connectBroker);
  const d = $("btnDisconnect");
  if (d) d.addEventListener("click", disconnectBroker);
  const say = $("btnSay");
  if (say) say.addEventListener("click", () => {
    sendCommand("say", { text: $("sayText").value, mood: $("sayMood").value || "happy" });
  });
  const chat = $("btnChat");
  if (chat) chat.addEventListener("click", () => {
    const inp = $("chatText");
    sendCommand("chat", { text: inp.value });
    inp.value = "";
  });
  const chatInp = $("chatText");
  if (chatInp) chatInp.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); $("btnChat").click(); } });
  const sayInp = $("sayText");
  if (sayInp) sayInp.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); $("btnSay").click(); } });
  const setA = $("btnAlarmSet");
  if (setA) setA.addEventListener("click", () => {
    sendCommand("alarm", {
      hour: Number($("alarmHour").value),
      minute: Number($("alarmMinute").value),
      daily: $("alarmDaily").checked,
    });
  });
  const offA = $("btnAlarmOff");
  if (offA) offA.addEventListener("click", () => sendCommand("alarm_off", {}));
}

function registerSw() {
  if ("serviceWorker" in navigator) {
    navigator.serviceWorker.register("./sw.js").catch(() => { /* offline caching is optional */ });
  }
}

buildControls();
loadSettings();
fillForm();
bindUi();
setCommandsEnabled(false);
registerSw();
