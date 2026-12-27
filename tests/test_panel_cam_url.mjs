// Host test: the panel must build the camera URL exactly once.
//
// Bug being guarded: capture() called apiOnce((S.base||"")+"/api/cam...") while
// apiOnce() already prepends S.base, so a panel opened with a configured robot
// address requested "http://deskbot.localhttp://deskbot.local/api/cam" and camera
// snapshots + Live failed. A source-text test cannot see that, so this one runs
// the real functions from index.html in a VM with a stubbed fetch.

import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

const repo = join(dirname(fileURLToPath(import.meta.url)), '..');
const html = readFileSync(join(repo, 'firmware/idf/main/index.html'), 'utf8');
const script = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map((m) => m[1]).join('\n;\n');
if (!script) {
  console.log('FAIL no <script> block found in index.html');
  process.exit(1);
}

/* Pull one function out of the panel source by brace matching, so the test runs
   the shipped code instead of a copy. */
function fnSource(name) {
  const re = new RegExp('(?:async\\s+)?function\\s+' + name + '\\s*\\(');
  const m = re.exec(script);
  if (!m) throw new Error('function ' + name + ' not found in index.html');
  let i = script.indexOf('{', m.index);
  if (i < 0) throw new Error('function ' + name + ' has no body');
  let depth = 0;
  for (let j = i; j < script.length; j++) {
    const c = script[j];
    if (c === '{') depth++;
    else if (c === '}') {
      depth--;
      if (depth === 0) return script.slice(m.index, j + 1);
    }
  }
  throw new Error('unbalanced braces around ' + name);
}

const elements = new Map();
const el = (id) => {
  if (!elements.has(id)) elements.set(id, { id, style: {}, textContent: '', src: '', onload: null, onerror: null, classList: { toggle() {}, remove() {}, add() {} } });
  return elements.get(id);
};

async function captureUrl(base, fetchImpl = null, timer = setTimeout) {
  const seen = [];
  const ctx = {
    console,
    Date,
    Math,
    JSON,
    AbortController,
    setTimeout: timer,
    clearTimeout: () => {},
    S: { base, demo: false, live: true, online: true, st: { cam_mode: 0 } },
    fetch: async (url) => {
      seen.push(String(url));
      if (fetchImpl) return fetchImpl(url);
      return {
        ok: true,
        status: 200,
        headers: { get: () => null },
        blob: async () => ({ type: 'image/jpeg', size: 16 }),
      };
    },
    URL: { createObjectURL: () => 'blob:frame-1', revokeObjectURL: () => {} },
    $: el,
    toast: () => {},
    demoFrame: () => ({ style: {} }),
    applyCamFx: () => {},
    localStorage: { getItem: () => null, setItem: () => {} },
  };
  vm.createContext(ctx);
  vm.runInContext(fnSource('apiOnce'), ctx);
  vm.runInContext('let camCoolUntil=0,camObjUrl="",camCoolTold=false;', ctx);
  vm.runInContext(fnSource('capture'), ctx);
  vm.runInContext('globalThis.__done = capture();', ctx);
  await ctx.__done;
  return seen;
}

let fails = 0;
const check = (cond, msg) => {
  if (cond) {
    console.log('ok   ' + msg);
  } else {
    console.log('FAIL ' + msg);
    fails++;
  }
};

/* 1. A panel with a configured robot address (the reported failure). */
const withBase = await captureUrl('http://deskbot.local');
check(withBase.length === 1, `one request per capture (got ${withBase.length})`);
const u1 = withBase[0] || '';
check(/^http:\/\/deskbot\.local\/api\/cam\?t=\d+$/.test(u1), `configured address used exactly once: ${u1}`);
check(!/localhttp/.test(u1), 'the base URL is not concatenated twice');
check((u1.match(/deskbot\.local/g) || []).length === 1, 'host appears once in the request URL');

/* 2. Same-origin panel (no base configured). */
const noBase = await captureUrl('');
check(noBase.length === 1, `one request per capture on same-origin (got ${noBase.length})`);
const u2 = noBase[0] || '';
check(/^\/api\/cam\?t=\d+$/.test(u2), `same-origin request is root-relative: ${u2}`);

/* 3. The firmware can return 202 while a capture worker is running. The panel
   must retry within its deadline and still accept the final JPEG response. */
const asyncResponses = [
  { ok: true, status: 202, headers: { get: () => '1' }, blob: async () => ({ type: 'application/json' }) },
  { ok: true, status: 200, headers: { get: () => null }, blob: async () => ({ type: 'image/jpeg', size: 16 }) },
];
let asyncIndex = 0;
const asyncUrls = await captureUrl(
  '',
  async () => asyncResponses[Math.min(asyncIndex++, asyncResponses.length - 1)],
  (fn, ms) => { if (ms <= 2000) fn(); return 0; },
);
check(asyncUrls.length === 2, `202 capture retries until the JPEG arrives (got ${asyncUrls.length} requests)`);

console.log(fails ? `test_panel_cam_url: ${fails} FAILURES` : 'test_panel_cam_url: ALL OK');
process.exit(fails ? 1 : 0);
