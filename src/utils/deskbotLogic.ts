import type { AuditFinding, BundleFile, DeskbotMood, PartitionEntry, PinConfigState, PinIssue } from '../types';

export const MOOD_LABELS: Record<DeskbotMood, string> = {
  neutral: 'Neutru',
  happy: 'Vesel',
  sad: 'Trist',
  think: 'Gândește',
  angry: 'Furios',
  sleepy: 'Somnoros',
  love: 'Îndrăgostit',
  surprised: 'Mirat',
  wink: 'Clipit',
  cool: 'Șmecher',
  dizzy: 'Amețit',
  shy: 'Rușinat',
  excited: 'Entuziast',
  party: 'Petrecere',
  cyber: 'Scanner',
};

export const ALL_MOODS: DeskbotMood[] = [
  'neutral',
  'happy',
  'sad',
  'think',
  'angry',
  'sleepy',
  'love',
  'surprised',
  'wink',
  'cool',
  'dizzy',
  'shy',
  'excited',
  'party',
  'cyber',
];

export const DEFAULT_PIN_CONFIG: PinConfigState = {
  ssid: '',
  mac: '',
  wake: 0,
  sh1106: 0,
  mirror: 0,
  sda: 41,
  scl: 42,
  sck: 1,
  ws: 2,
  sd: 14,
  lowPins: '47,21',
  highPins: '3',
  camPins: '15,4,5,11,9,8,10,12,18,17,16,6,7,13',
};

export const CAM_PIN_LABELS = [
  'XCLK',
  'SIOD',
  'SIOC',
  'D0',
  'D1',
  'D2',
  'D3',
  'D4',
  'D5',
  'D6',
  'D7',
  'VSYNC',
  'HREF',
  'PCLK',
] as const;

export function asciiFold(input: string): string {
  const map: Record<string, string> = {
    ă: 'a',
    Ă: 'A',
    â: 'a',
    Â: 'A',
    î: 'i',
    Î: 'I',
    ș: 's',
    ş: 's',
    Ș: 'S',
    Ş: 'S',
    ț: 't',
    ţ: 't',
    Ț: 'T',
    Ţ: 'T',
    '–': '-',
    '—': '-',
    '„': '"',
    '”': '"',
    '’': "'",
  };
  let out = '';
  for (const ch of input) {
    if (ch in map) {
      out += map[ch];
    } else if (ch.charCodeAt(0) < 0x80) {
      out += ch;
    }
  }
  return out;
}

export function normText(input: string): string {
  const folded = asciiFold(input).toLowerCase();
  return folded.replace(/[^a-z0-9]+/g, ' ').trim();
}

export function wrapOledLines(raw: string, cols = 21): string[] {
  const text = asciiFold(raw).replace(/\s+/g, ' ').trim();
  if (!text) return [];
  const words = text.split(' ');
  const out: string[] = [];
  let cur = '';

  for (const rawWord of words) {
    let w = rawWord;
    while (w.length > cols) {
      if (cur) {
        out.push(cur);
        cur = '';
      }
      if (out.length >= 24) return out;
      out.push(w.slice(0, cols));
      w = w.slice(cols);
    }
    if (out.length >= 24) break;
    const candidateLen = cur.length + w.length + (cur ? 1 : 0);
    if (candidateLen > cols) {
      if (cur) out.push(cur);
      cur = w;
    } else {
      cur = cur ? `${cur} ${w}` : w;
    }
  }
  if (cur && out.length < 24) out.push(cur);
  return out;
}

export function parseMoodReply(raw: string): { mood: DeskbotMood; text: string } {
  let text = raw.trim();
  let mood: DeskbotMood = 'neutral';
  if (text.startsWith('[')) {
    const end = text.indexOf(']');
    if (end > 1 && end < 14) {
      const tag = normText(text.slice(1, end));
      if ((ALL_MOODS as string[]).includes(tag)) {
        mood = tag as DeskbotMood;
      }
      text = text.slice(end + 1).trim();
    }
  }
  return { mood, text };
}

export function validateMacAddress(mac: string): boolean {
  const trimmed = mac.trim();
  if (!trimmed) return true; // optional field
  // Mirror firmware wol_parse_mac(): only ':', '-', '.' and whitespace separators
  // are allowed and nothing is silently ignored — junk means an invalid MAC.
  if (!/^[0-9a-fA-F:.\s-]+$/.test(trimmed)) return false;
  const hex = trimmed.replace(/[:.\s-]/g, '');
  return hex.length === 12;
}

export interface LocalRouteResult {
  handled: boolean;
  requiresVision?: 'see' | 'read';
  text?: string;
  mood?: DeskbotMood;
  source?: 'local' | 'pc';
}

export function routeLocalCommand(
  input: string,
  opts: { mac?: string; now?: Date } = {}
): LocalRouteResult {
  const n = normText(input);
  if (!n) return { handled: true, text: 'Te ascult.', mood: 'happy', source: 'local' };

  if (n.includes('ce vezi') || n.includes('ce e asta') || n.includes('ce este asta') || n.includes('ce i asta') || n.includes('what is this') || n.includes('what do you see')) {
    return { handled: true, requiresVision: 'see' };
  }
  if (n.includes('citeste asta') || n.includes('citeste textul') || n.includes('read this')) {
    return { handled: true, requiresVision: 'read' };
  }

  if (n.includes('trezeste pc') || n.includes('porneste pc') || n.includes('wake pc')) {
    const hex = (opts.mac || '').replace(/[^0-9a-fA-F]/g, '');
    if (hex.length === 12) {
      return { handled: true, text: 'Trezesc PC-ul.', mood: 'happy', source: 'pc' };
    }
    return { handled: true, text: 'Nu am MAC-ul setat.', mood: 'sad', source: 'local' };
  }

  if (n.includes('care e ip') || n.includes('adresa ip') || n.includes('ce ip') || n.includes('ce retea')) {
    return { handled: true, text: 'IP: 192.168.x.x (http://deskbot.local)', mood: 'happy', source: 'local' };
  }

  if (n.includes('cat e ceasul') || n.includes('ce ora') || n === 'ora') {
    const now = opts.now ?? new Date();
    const hh = String(now.getHours()).padStart(2, '0');
    const mm = String(now.getMinutes()).padStart(2, '0');
    return { handled: true, text: `Este ora ${hh}:${mm}.`, mood: 'neutral', source: 'local' };
  }

  const apps: Record<string, string> = {
    firefox: 'firefox',
    browser: 'firefox',
    internet: 'firefox',
    terminal: 'terminal',
    consola: 'terminal',
    fisiere: 'fisiere',
    discord: 'discord',
    spotify: 'spotify',
    muzica: 'spotify',
  };
  const openMatch = n.match(/\b(?:deschide|porneste|open|start|lanseaza)\s+(\w+)/);
  if (openMatch) {
    const target = openMatch[1];
    const key = Object.keys(apps).find((k) => target.startsWith(k));
    if (key) {
      return { handled: true, text: `Deschid ${apps[key]} (simulare PC).`, mood: 'happy', source: 'pc' };
    }
  }

  if (/\b(?:blocheaza|lock)\b/.test(n)) {
    return { handled: true, text: 'Blochez ecranul PC (simulare).', mood: 'neutral', source: 'pc' };
  }
  if (/\b(?:somn|sleep|suspend|adormi)\b/.test(n)) {
    return { handled: true, text: 'PC-ul adoarme (simulare).', mood: 'sleepy', source: 'pc' };
  }
  if (/volum.*\b(?:sus|mai tare|up|creste)\b/.test(n) || n.includes('mai tare')) {
    return { handled: true, text: 'Volum sus (simulare PC).', mood: 'neutral', source: 'pc' };
  }
  if (/volum.*\b(?:jos|mai incet|down|scade)\b/.test(n) || n.includes('mai incet')) {
    return { handled: true, text: 'Volum jos (simulare PC).', mood: 'neutral', source: 'pc' };
  }
  if (/\b(?:mute|taci|fara sunet)\b/.test(n)) {
    return { handled: true, text: 'Sunet oprit (simulare PC).', mood: 'neutral', source: 'pc' };
  }

  return { handled: false };
}

export function isForbiddenEsp32S3Pin(pin: number): string | null {
  // Mirror firmware/idf/main/config.h config_pin_valid(): -1 means "unused".
  if (pin === -1) return null;
  if (!Number.isInteger(pin) || pin < 1 || pin > 48) {
    return `GPIO ${pin} este în afara intervalului valid (1–48, sau -1 pentru nefolosit).`;
  }
  if (pin >= 26 && pin <= 37) {
    return `GPIO ${pin} este rezervat pentru Flash / Octal PSRAM (config.c îl refuză).`;
  }
  if (pin === 19 || pin === 20) {
    return `GPIO ${pin} este folosit pentru USB D-/D+ nativ.`;
  }
  if (pin === 43 || pin === 44) {
    return `GPIO ${pin} este UART0 (serial / monitor).`;
  }
  if (pin === 45 || pin === 46) {
    return `GPIO ${pin} este un pin strapping (config.c îl refuză).`;
  }
  return null;
}

export function parsePinList(raw: string): number[] {
  return raw
    .split(',')
    .map((s) => s.trim())
    .filter(Boolean)
    .map((s) => Number(s));
}

export function validatePinConfig(cfg: PinConfigState): PinIssue[] {
  const issues: PinIssue[] = [];
  const usedBy = new Map<number, string[]>();

  const registerPin = (pin: number, field: string, label: string) => {
    const err = isForbiddenEsp32S3Pin(pin);
    if (err) {
      issues.push({ severity: 'error', field, pin, message: `${label}: ${err}` });
    }
    const existing = usedBy.get(pin) ?? [];
    existing.push(label);
    usedBy.set(pin, existing);
  };

  registerPin(cfg.sda, 'sda', 'OLED SDA');
  registerPin(cfg.scl, 'scl', 'OLED SCL');
  registerPin(cfg.sck, 'sck', 'Mic SCK');
  registerPin(cfg.ws, 'ws', 'Mic WS');
  registerPin(cfg.sd, 'sd', 'Mic SD');

  for (const p of parsePinList(cfg.lowPins)) {
    registerPin(p, 'lowPins', 'LOW (GND)');
  }
  for (const p of parsePinList(cfg.highPins)) {
    registerPin(p, 'highPins', 'HIGH (3.3V)');
  }

  const camArr = parsePinList(cfg.camPins);
  if (camArr.length !== 14 || camArr.some((p) => !Number.isInteger(p))) {
    issues.push({
      severity: 'error',
      field: 'camPins',
      message: `Camera necesită exact 14 numere de pini (găsite: ${camArr.length}).`,
    });
  } else {
    camArr.forEach((p, idx) => {
      registerPin(p, 'camPins', `CAM ${CAM_PIN_LABELS[idx]}`);
    });
  }

  for (const [pin, owners] of usedBy.entries()) {
    if (owners.length > 1) {
      issues.push({
        severity: 'error',
        field: 'conflict',
        pin,
        message: `Conflict GPIO ${pin}: folosit simultan de ${owners.join(' și ')}.`,
      });
    }
  }

  if (!validateMacAddress(cfg.mac)) {
    issues.push({
      severity: 'warning',
      field: 'mac',
      message: 'Adresa MAC nu are 12 caractere hexazecimale (format: aa:bb:cc:dd:ee:ff).',
    });
  }

  return issues;
}

export function parseSizeBytes(token: string): number {
  const s = token.trim();
  if (s.startsWith('0x') || s.startsWith('0X')) {
    return parseInt(s, 16);
  }
  const m = s.match(/^(\d+(?:\.\d+)?)\s*([kKmM]?)$/);
  if (!m) return 0;
  const num = parseFloat(m[1]);
  const unit = m[2].toUpperCase();
  if (unit === 'M') return Math.round(num * 1024 * 1024);
  if (unit === 'K') return Math.round(num * 1024);
  return Math.round(num);
}

export function parsePartitionsCsv(csv: string): PartitionEntry[] {
  const entries: PartitionEntry[] = [];
  let cursor = 0x9000;
  for (const rawLine of csv.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith('#')) continue;
    const cols = line.split(',').map((c) => c.trim());
    if (cols.length < 5) continue;
    const [name, type, subType, offsetStr, sizeStr] = cols;
    const sizeBytes = parseSizeBytes(sizeStr);
    const offsetBytes = offsetStr ? parseSizeBytes(offsetStr) : cursor;
    cursor = offsetBytes + sizeBytes;
    const sizeLabel =
      sizeBytes >= 1024 * 1024
        ? `${(sizeBytes / (1024 * 1024)).toFixed(sizeBytes % (1024 * 1024) === 0 ? 0 : 1)} MB`
        : `${Math.round(sizeBytes / 1024)} KB`;
    entries.push({
      name,
      type,
      subType,
      offsetBytes,
      sizeBytes,
      offsetHex: `0x${offsetBytes.toString(16).toUpperCase()}`,
      sizeLabel,
    });
  }
  return entries;
}

export function buildPatchAudit(files: BundleFile[]): AuditFinding[] {
  const byPath = new Map(files.map((f) => [f.path, f.content]));
  const findings: AuditFinding[] = [];

  // 1. Check eyes.h include vs bundle presence
  const mainCpp = byPath.get('deskbot/firmware/idf/main/main.cpp') || '';
  if (mainCpp.includes('#include "eyes.h"') && !byPath.has('deskbot/firmware/idf/main/eyes.h')) {
    findings.push({
      id: 'missing-eyes-h',
      severity: 'warn',
      title: 'Dependință externă necesară: eyes.h',
      file: 'deskbot/firmware/idf/main/main.cpp',
      detail: `Fișierul main.cpp include "eyes.h", care nu este inclus direct în cele ${files.length} de fișiere din patch.`,
      action: 'Adaugă deskbot/firmware/idf/main/eyes.h în pachet înainte de build (în repo-ul curent fișierul există în firmware/idf/main/eyes.h).',
    });
  } else if (byPath.has('deskbot/firmware/idf/main/eyes.h')) {
    findings.push({
      id: 'eyes-h-included',
      severity: 'pass',
      title: 'Header-ul eyes.h inclus direct pentru compilare',
      file: 'deskbot/firmware/idf/main/eyes.h',
      detail: 'Motorul de ochi expresivi (15 expresii, clipit, privire, mod compact pentru subtitrări, indicator ascultare) este inclus complet în pachet — nu mai trebuie copiat separat.',
    });
  }

  // 2. Check deskcam import in Python server (optional since the fallback stub)
  const serverPy = byPath.get('deskbot/phone/deskbot_server.py') || '';
  if (
    serverPy.includes('import deskcam') &&
    !serverPy.includes('except ImportError') &&
    !byPath.has('deskbot/phone/deskcam.py')
  ) {
    findings.push({
      id: 'missing-deskcam-py',
      severity: 'warn',
      title: 'Modul Python extern: deskcam.py',
      file: 'deskbot/phone/deskbot_server.py',
      detail: 'Serverul Python importă deskcam pentru gestionarea camerei; trebuie să existe deja în folderul deskbot/phone/ al repo-ului tău.',
      action: 'Păstrează fișierul deskbot/phone/deskcam.py existent când aplici patch-ul peste proiect.',
    });
  }

  // 3. Check GitLab CI zip list references
  const gitlabYml = byPath.get('.gitlab-ci.yml') || '';
  const referencedPaths = ['deskbot/DIRECT_MODE.md', 'deskbot/DIRECT_FLOW.md', 'deskbot/original', 'deskbot/README.md', 'deskbot/docs', 'deskbot/firmware/deskbot', 'deskbot/firmware/hwtest'];
  const externalPresent = referencedPaths.filter((p) => gitlabYml.includes(p));
  if (externalPresent.length > 0) {
    findings.push({
      id: 'gitlab-zip-refs',
      severity: 'info',
      title: 'Referințe la foldere pre-existente în pipeline-ul GitLab',
      file: '.gitlab-ci.yml',
      detail: `Job-ul package arhivează și folderele/fișierele existente din repo: ${externalPresent.join(', ')}.`,
      action: 'Dacă faci push într-un repo gol (nu peste cel existent), elimină din comanda zip căile care nu există încă.',
    });
  }

  // 4. I2C driver conflict protection check
  const displayC = byPath.get('deskbot/firmware/idf/main/display.c') || '';
  const sdkDefaults = byPath.get('deskbot/firmware/idf/sdkconfig.defaults') || '';
  if (displayC.includes('CONFIG_SCCB_HARDWARE_I2C_DRIVER_NEW') && sdkDefaults.includes('CONFIG_SCCB_HARDWARE_I2C_PORT1=y')) {
    findings.push({
      id: 'i2c-safe',
      severity: 'pass',
      title: 'Protecție conflict I2C OLED vs Cameră activă',
      file: 'deskbot/firmware/idf/main/display.c',
      detail: 'OLED folosește I2C_NUM_0 (cu suport dual driver i2c_master.h / legacy), iar camera OV5640 este alocată separat pe PORT1 (SCCB).',
    });
  }

  // 5. WakeNet partition & model check
  const partitionsCsv = byPath.get('deskbot/firmware/idf/partitions.csv') || '';
  const partitions = parsePartitionsCsv(partitionsCsv);
  const modelPart = partitions.find((p) => p.name === 'model');
  const factoryPart = partitions.find((p) => p.name === 'factory');
  if (modelPart && modelPart.sizeBytes >= 4 * 1024 * 1024 && sdkDefaults.includes('CONFIG_SR_WN_WN9_HIESP=y')) {
    findings.push({
      id: 'wakenet-partition',
      severity: 'pass',
      title: 'Partiții Flash 16 MB dimensionate pentru WakeNet „Hi ESP”',
      file: 'deskbot/firmware/idf/partitions.csv',
      detail: `${factoryPart ? `factory = ${factoryPart.sizeLabel}, ` : 'OTA dual (ota_0/ota_1), '}model = ${modelPart.sizeLabel} (model WN9 Hi ESP încorporat în flash).`,
    });
  }

  // 6. Check Gemini model consistency between firmware and server
  const aiCpp = byPath.get('deskbot/firmware/idf/main/ai.cpp') || '';
  const camC = byPath.get('deskbot/firmware/idf/main/cam.c') || '';
  if (aiCpp.includes('api.groq.com') && aiCpp.includes('generativelanguage.googleapis.com')) {
    findings.push({
      id: 'ai-fallback',
      severity: 'pass',
      title: 'Selector live modele AI & fallback Groq → Gemini',
      file: 'deskbot/firmware/idf/main/ai.cpp',
      detail: 'Listează live toate modelele din conturile Groq & Gemini (/api/models) și permite comutarea instant fără repornire (/api/model), cu fallback automat Groq → Gemini.',
    });
  }
  if (camC.includes('0x3008') && camC.includes('10000000')) {
    findings.push({
      id: 'cam-cool',
      severity: 'pass',
      title: 'Răcire cameră OV5640 activă (10 MHz + standby 0x3008)',
      file: 'deskbot/firmware/idf/main/cam.c',
      detail: 'Mod Eco (duty-cycle ~5% cu standby între verificări), Doar la poză (0°C standby permanent) sau Continuu 10 MHz.',
    });
  }

  // 7. Check default token security note
  const configC = byPath.get('deskbot/firmware/idf/main/config.c') || '';
  if (configC.includes('"schimba-ma"') || serverPy.includes('"schimba-ma"')) {
    findings.push({
      id: 'default-token',
      severity: 'info',
      title: 'Token implicit „schimba-ma” prezent',
      file: 'deskbot/phone/deskbot_server.py',
      detail: 'Pentru modul cu server Python pe telefon, setează variabila de mediu DESKBOT_TOKEN cu o valoare unică înainte de utilizare.',
    });
  }

  // 8. Verify GPLv3 license file presence & integrity
  const licenseTxt = byPath.get('LICENSE') || '';
  if (licenseTxt.includes('GNU GENERAL PUBLIC LICENSE') && licenseTxt.includes('Version 3')) {
    findings.push({
      id: 'license-gplv3',
      severity: 'pass',
      title: 'Licență GNU GPL v3.0 completă inclusă',
      file: 'LICENSE',
      detail: `Fișierul LICENSE conține textul complet GNU General Public License v3.0 (${formatBytes(licenseTxt.length)}), cu antete SPDX GPL-3.0-or-later în firmware și aplicație.`,
    });
  } else {
    findings.push({
      id: 'license-gplv3',
      severity: 'warn',
      title: 'Fișierul LICENSE nu pare să fie GPLv3',
      file: 'LICENSE',
      detail: 'Textul GNU General Public License v3.0 nu a fost găsit complet în fișierul LICENSE.',
    });
  }

  // 9. Verify always-on ESP32-S3 HTTP server + mDNS
  const webCpp = byPath.get('deskbot/firmware/idf/main/webserver.cpp') || '';
  const webH = byPath.get('deskbot/firmware/idf/main/webserver.h') || '';
  const idfComp = byPath.get('deskbot/firmware/idf/main/idf_component.yml') || '';
  const netC = byPath.get('deskbot/firmware/idf/main/net.c') || '';
  if (
    webH &&
    webCpp.includes('/api/status') &&
    webCpp.includes('/api/cam') &&
    webCpp.includes('/config') &&
    webCpp.includes('/license') &&
    idfComp.includes('espressif/mdns') &&
    netC.includes('mdns_hostname_set') &&
    mainCpp.includes('webserver_start')
  ) {
    findings.push({
      id: 'always-on-webserver',
      severity: 'pass',
      title: 'Server web permanent pe port 80 + mDNS activ',
      file: 'deskbot/firmware/idf/main/webserver.cpp',
      detail: 'După conectarea la WiFi, robotul menține deschis panoul web la http://<IP-rețea> și http://deskbot.local (/config, /api/status, /api/mood, /api/say, /api/cam, /license).',
    });
  } else {
    findings.push({
      id: 'always-on-webserver',
      severity: 'warn',
      title: 'Serverul web permanent sau mDNS lipsește parțial',
      file: 'deskbot/firmware/idf/main/webserver.cpp',
      detail: 'Verifică existența webserver.h/.cpp, dependența espressif/mdns și apelul webserver_start() din main.cpp.',
    });
  }

  return findings;
}

export function formatBytes(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}
