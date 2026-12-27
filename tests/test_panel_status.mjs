// Host test: the panel must survive status/config payloads it does not expect.
//
// The panel is served from the robot's own flash, so it can be newer or older
// than the running firmware (an OTA that changed one and not the other, a
// cached page, a hand-written /api/status during debugging). renderStatus()
// runs inside poll()'s try: one TypeError there does not just lose a field, it
// flips the whole panel to OFFLINE until reload.
//
// This runs the real script out of index.html against a permissive DOM stub and
// feeds it malformed payloads.

import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

const repo = join(dirname(fileURLToPath(import.meta.url)), '..');
const html = readFileSync(join(repo, 'firmware/idf/main/index.html'), 'utf8');
const scripts = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map((m) => m[1]);
if (!scripts.length) {
  console.log('FAIL no <script> block found in index.html');
  process.exit(1);
}
const source = scripts.join('\n;\n');

/* A DOM element that accepts any property read, write or call. Enough for the
   panel's rendering code, which only ever writes into the page. */
const stub = () => {
  const target = function () {};
  const p = new Proxy(target, {
    get(t, prop) {
      if (prop === Symbol.toPrimitive) return () => '';
      if (prop === Symbol.iterator) return undefined;
      if (prop === 'length') return 0;
      if (prop === 'then') return undefined;         // never look like a promise
      return p;
    },
    set() { return true; },
    has() { return true; },
    apply() { return p; },
    construct() { return p; },
  });
  return p;
};

let fails = 0;
const check = (fn, label) => {
  try {
    fn();
    console.log('ok   ' + label);
  } catch (e) {
    console.log('FAIL ' + label + ' — ' + (e && e.message ? e.message : String(e)));
    fails++;
  }
};

const sandbox = {
  console,
  Math,
  Date,
  JSON,
  Number,
  String,
  Object,
  Array,
  parseInt,
  parseFloat,
  isNaN,
  setTimeout: () => 0,
  setInterval: () => 0,
  clearTimeout: () => {},
  clearInterval: () => {},
  requestAnimationFrame: () => 0,
  cancelAnimationFrame: () => {},
  fetch: async () => ({ ok: true, status: 200, json: async () => ({}), headers: { get: () => null } }),
  AbortController,
  URL: { createObjectURL: () => 'blob:x', revokeObjectURL: () => {} },
  XMLHttpRequest: function () { return stub(); },
  localStorage: { getItem: () => null, setItem: () => {}, removeItem: () => {} },
  navigator: { userAgent: 'host-test', clipboard: { writeText: async () => {} } },
  location: { protocol: 'http:', href: 'http://127.0.0.1/', host: '127.0.0.1', search: '' },
  Image: function () { return stub(); },
  IntersectionObserver: function () { return { observe() {}, unobserve() {}, disconnect() {} }; },
  ResizeObserver: function () { return { observe() {}, unobserve() {}, disconnect() {} }; },
  matchMedia: () => ({ matches: false, addEventListener() {}, removeEventListener() {} }),
  getComputedStyle: () => stub(),
  FileReader: function () { return stub(); },
  Blob: function () { return {}; },
  document: {
    getElementById: () => stub(),
    querySelector: () => stub(),
    querySelectorAll: () => [],
    createElement: () => stub(),
    addEventListener: () => {},
    body: stub(),
    documentElement: stub(),
    hidden: false,
  },
  window: {
    addEventListener: () => {},
    matchMedia: () => ({ matches: false, addEventListener: () => {} }),
    scrollTo: () => {},
    innerWidth: 1280,
    innerHeight: 800,
    devicePixelRatio: 1,
    requestAnimationFrame: () => 0,
  },
  globalThis: null,
};
sandbox.window.document = sandbox.document;
sandbox.self = sandbox.window;
sandbox.globalThis = sandbox;

vm.createContext(sandbox);
let booted = true;
try {
  vm.runInContext(source, sandbox, { timeout: 10000 });
} catch (e) {
  booted = false;
  console.log('NOTE panel script did not boot on the stub: ' + (e && e.message ? e.message : e));
}
check(() => { if (!booted) throw new Error('script did not boot'); }, 'panel script boots on the stub');

if (booted) {
  const call = (expr) => vm.runInContext(expr, sandbox);

  /* The payloads below are all things a real device (or a half-updated pair of
     panel and firmware) can send. None of them may throw inside renderStatus. */
  const payloads = {
    empty: '{}',
    nulls: '{"ip":null,"rssi":null,"cam_mode":null,"soc_temp_c":null,"free_heap":null,"subtitle":null,"mood":null}',
    partial: '{"ip":"10.0.0.9","rssi":-61}',
    wrongTypes: '{"rssi":"-61","free_heap":"many","uptime_s":{},"cam_mode":"eco","fps":[],"brightness":null}',
    huge: '{"free_heap":4294967295,"total_heap":4294967295,"uptime_s":2147483647,"cam_active_ms_60s":99999999}',
    negative: '{"rssi":-2147483648,"cam_active_ms_60s":-5,"timer_left_s":-1,"stack_ui":-1}',
    unknownFields: '{"new_thing_from_a_later_firmware":{"nested":true},"behavior":"dancing"}',
    longStrings: '{"subtitle":"' + 'x'.repeat(4000) + '","ip":"' + 'y'.repeat(300) + '"}',
  };

  for (const [name, json] of Object.entries(payloads)) {
    check(() => {
      call('S.st = ' + json + '; renderStatus(S.st);');
    }, `renderStatus survives ${name}`);
  }

  /* Same for the settings form: a config from a different firmware version. */
  const cfgs = {
    empty: '{}',
    wrongTypes: '{"sda":"41","scl":null,"cam_mode":"2","wake":"Always","low_pins":42,"high_pins":null}',
    huge: '{"sda":999999,"scl":-1,"cam_pins":' + JSON.stringify(Array.from({ length: 40 }, (_, i) => i)) + '}',
    unknown: '{"future_key":1,"ssid":"x"}',
  };
  for (const [name, json] of Object.entries(cfgs)) {
    check(() => {
      call('S.cfg = ' + json + '; fillPins(S.cfg); syncRanges(); syncToggles(); syncSw(); fillSelects();');
    }, `settings form survives ${name}`);
  }

  /* Remote tab: status payloads from another firmware version must not throw,
     and the low-RAM / AI-priority disconnect reasons must be spelled out. */
  const remotes = {
    empty: '{}',
    nulls: '{"state":null,"detail":null,"free_heap":null,"largest_heap":null,"topics":null,"device_id":null,"enabled":null,"has_pass":null}',
    wrongTypes: '{"state":5,"detail":{},"free_heap":"many","largest_heap":[],"topics":"nope","device_id":[],"enabled":"yes"}',
    pausedAi: '{"state":"paused_ai","detail":"ai_ram","free_heap":41000,"largest_heap":26000,"device_id":"deskbot-a1b2c3","topics":{"cmd":"deskbot/deskbot-a1b2c3/cmd","state":"deskbot/deskbot-a1b2c3/state","resp":"deskbot/deskbot-a1b2c3/resp"}}',
    pausedRam: '{"state":"paused_ram","detail":"low_ram","free_heap":30000,"largest_heap":18000}',
  };
  for (const [name, json] of Object.entries(remotes)) {
    check(() => {
      call('renderRemote(' + json + ');');
    }, `renderRemote survives ${name}`);
  }
  check(() => {
    const ai = call('RM_LABELS.paused_ai');
    const ram = call('RM_LABELS.paused_ram');
    const online = call('RM_LABELS.online');
    if (!/AI/.test(ai) || !/RAM/.test(ai)) throw new Error('paused_ai label: ' + ai);
    if (!/RAM/.test(ram)) throw new Error('paused_ram label: ' + ram);
    if (online !== 'Online') throw new Error('online label: ' + online);
    if (!call('RM_LABELS.auth')) throw new Error('auth label missing');
  }, 'remote panel explains AI-priority and low-RAM disconnect');
  check(() => {
    call('renderRemote({state:"paused_ai",detail:"ai_ram",enabled:true,has_pass:false});');
  }, 'renderRemote shows paused_ai with missing password');
}

console.log(fails ? `test_panel_status: ${fails} FAILURES` : 'test_panel_status: ALL OK');
process.exit(fails ? 1 : 0);
