import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

const repo = join(dirname(fileURLToPath(import.meta.url)), '..');
const html = readFileSync(join(repo, 'firmware/idf/main/index.html'), 'utf8');
const script = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map((m) => m[1]).join('\n;\n');
if (!script) throw new Error('no panel script found');

function fnSource(name) {
  const re = new RegExp('(?:async\\s+)?function\\s+' + name + '\\s*\\(');
  const m = re.exec(script);
  if (!m) throw new Error('function ' + name + ' not found');
  const start = script.indexOf('{', m.index);
  let depth = 0;
  for (let i = start; i < script.length; i++) {
    if (script[i] === '{') depth++;
    else if (script[i] === '}') {
      depth--;
      if (depth === 0) return script.slice(m.index, i + 1);
    }
  }
  throw new Error('unbalanced function ' + name);
}

let fails = 0;
const check = (condition, message) => {
  if (condition) console.log('ok   ' + message);
  else {
    console.log('FAIL ' + message);
    fails++;
  }
};

function demoContext() {
  const delays = [];
  const ctx = {
    console,
    Date,
    Math,
    JSON,
    setTimeout: (fn, ms) => { delays.push(ms); return 0; },
    clearTimeout: () => {},
    poll: () => {},
    asciiFold: (value) => value,
    D: { busy: false, sub: '', subOn: false, mood: 'neutral' },
    POSE: { happy: true },
  };
  vm.createContext(ctx);
  vm.runInContext(fnSource('normCmd'), ctx);
  vm.runInContext(fnSource('demoEffect'), ctx);
  return { ctx, delays };
}

{
  const { ctx, delays } = demoContext();
  const result = ctx.demoEffect('/api/chat', { message: 'hello' });
  check(result.local === true && typeof result.text === 'string', 'demo fallback returns a local text response immediately');
  check(result.mood === 'happy' && ctx.D.busy === false, 'demo fallback completes the visible state immediately');
  check(ctx.D.sub === result.text, 'demo fallback updates the subtitle with the returned text');
  check(!delays.includes(1300), 'demo fallback does not schedule the artificial 1300 ms delay');
}

{
  let attempts = 0;
  const ctx = {
    console,
    Object,
    JSON,
    AbortController,
    setTimeout,
    clearTimeout,
    S: { base: '', demo: false, live: true, online: true },
    fetch: async () => { attempts++; throw new Error('offline'); },
  };
  vm.createContext(ctx);
  vm.runInContext(fnSource('apiOnce'), ctx);
  vm.runInContext(fnSource('api'), ctx);
  let failed = false;
  try {
    await ctx.api('/api/chat', { method: 'POST' });
  } catch (error) {
    failed = true;
  }
  check(failed, 'failed POST propagates the request error');
  check(attempts === 1, `failed POST makes one fetch attempt (got ${attempts})`);
}

{
  let apiCalls = 0;
  const ctx = {
    console,
    JSON,
    S: { demo: false, live: true, online: false },
    demoEffect: () => ({ ok: true }),
    toast: () => {},
    api: async () => { apiCalls++; throw new Error('should not be called'); },
    poll: () => {},
    setTimeout: () => 0,
  };
  vm.createContext(ctx);
  vm.runInContext(fnSource('post'), ctx);
  const result = await ctx.post('/api/chat', { message: 'hello' });
  check(result === null, 'offline live post returns null');
  check(apiCalls === 0, `offline live post makes no API request (got ${apiCalls})`);
}

console.log(fails ? `test_panel_offline: ${fails} FAILURES` : 'test_panel_offline: ALL OK');
process.exit(fails ? 1 : 0);
