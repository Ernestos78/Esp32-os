// Host test: the panel's live camera loop must fit the firmware's thermal budget.
//
// Bug being guarded: index.html polled /api/cam every 1100 ms while thermal.cpp
// allows 12 000 ms of camera activity per 60 s of wall time, so the budget was
// spent after ~15 s and every later frame failed (and toasted) until the window
// rolled. The panel now polls every LIVE_CAM_ECO_MS and honours Retry-After.
//
// This test reads both files, so the cadence in the panel and the budget in the
// firmware can never drift apart silently.

import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const here = dirname(fileURLToPath(import.meta.url));
const repo = join(here, '..');
const html = readFileSync(join(repo, 'firmware/idf/main/index.html'), 'utf8');
const thermal = readFileSync(join(repo, 'firmware/idf/main/thermal.cpp'), 'utf8');

let fails = 0;
const check = (cond, msg) => {
  if (cond) {
    console.log('ok   ' + msg);
  } else {
    console.log('FAIL ' + msg);
    fails++;
  }
};

/* One /api/cam capture keeps the camera "active" for the wake-up (350 ms), up to
   three stale frames plus the real frame (~100 ms each) and the 160x120 decode:
   the measured window in cam_photo() is ~0.6-0.9 s. Use the top of that range so
   the test is conservative. */
const CAPTURE_ACTIVE_MS = 800;

const budget = Number((thermal.match(/DUTY_BUDGET_OK_MS\s*=\s*(\d+)/) || [])[1]);
check(Number.isFinite(budget) && budget > 0, `firmware duty budget found (${budget} ms / 60 s)`);

function panelMs(name, fallbackRe) {
  const direct = html.match(new RegExp(name + '\\s*=\\s*(\\d+)'));
  if (direct) return { value: Number(direct[1]), how: name };
  const legacy = html.match(fallbackRe);
  if (legacy) return { value: Number(legacy[1]), how: 'legacy interval' };
  return { value: NaN, how: 'not found' };
}

const eco = panelMs('LIVE_CAM_ECO_MS', /capture\(\);\},(\d+)\)/);
check(Number.isFinite(eco.value), `panel live interval found (${eco.how}: ${eco.value} ms)`);

const framesPerMinute = 60000 / eco.value;
const spentPerMinute = framesPerMinute * CAPTURE_ACTIVE_MS;
check(
  spentPerMinute < budget,
  `live loop fits the duty budget: ${framesPerMinute.toFixed(1)} frames/min x ${CAPTURE_ACTIVE_MS} ms = ` +
    `${Math.round(spentPerMinute)} ms < ${budget} ms`,
);

/* The panel must not treat a deliberate thermal refusal as a broken camera:
   it has to read Retry-After and go quiet for that long. */
check(/Retry-After/.test(html), 'panel honours the Retry-After header');
check(/status===429/.test(html), 'panel treats 429 as "cooling", not as an error to toast');
check(/camCoolUntil/.test(html), 'panel keeps a cooldown deadline instead of retrying every tick');

/* The live loop must not be a bare setInterval that ignores the cooldown. */
check(/liveCamTick/.test(html), 'live loop is re-armed from the cooldown deadline (self-scheduling)');

/* Continuous mode has its own 5-minute accounting in thermal.cpp; its faster
   cadence must stay well above a frame time so it cannot spin the sensor. */
const cont = html.match(/LIVE_CAM_CONT_MS\s*=\s*(\d+)/);
if (cont) {
  check(Number(cont[1]) >= 1000, `continuous-mode live interval sane (${cont[1]} ms)`);
}

console.log(fails ? `test_panel_live_cam: ${fails} FAILURES` : 'test_panel_live_cam: ALL OK');
process.exit(fails ? 1 : 0);
