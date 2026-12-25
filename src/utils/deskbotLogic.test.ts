import test from 'node:test';
import assert from 'node:assert/strict';
import {
  asciiFold,
  normText,
  wrapOledLines,
  parseMoodReply,
  routeLocalCommand,
  validatePinConfig,
  isForbiddenEsp32S3Pin,
  DEFAULT_PIN_CONFIG,
  parsePartitionsCsv,
  validateMacAddress,
  buildPatchAudit,
} from './deskbotLogic.ts';

test('asciiFold removes Romanian diacritics cleanly', () => {
  assert.equal(asciiFold('Bună dimineața, șefule! Ți-am pregătit ceva.'), 'Buna dimineata, sefule! Ti-am pregatit ceva.');
  assert.equal(asciiFold('ÎNȘELĂTORIE Â Ș Ț'), 'INSELATORIE A S T');
});

test('wrapOledLines splits lines to 21 columns and breaks long words', () => {
  const lines = wrapOledLines('Salut! Acesta este un mesaj mai lung pentru ecranul OLED.', 21);
  assert.ok(lines.length >= 2);
  for (const line of lines) {
    assert.ok(line.length <= 21, `Line too long: "${line}" (${line.length})`);
  }
});

test('parseMoodReply extracts valid mood tags and defaults to neutral', () => {
  assert.deepEqual(parseMoodReply('[happy] Salut, ma bucur sa te vad!'), {
    mood: 'happy',
    text: 'Salut, ma bucur sa te vad!',
  });
  assert.deepEqual(parseMoodReply('[cool] Merge totul brici!'), {
    mood: 'cool',
    text: 'Merge totul brici!',
  });
  assert.deepEqual(parseMoodReply('[party] Hai sa sarbatorim!'), {
    mood: 'party',
    text: 'Hai sa sarbatorim!',
  });
  assert.deepEqual(parseMoodReply('[unknown] Mesaj simplu.'), {
    mood: 'neutral',
    text: 'Mesaj simplu.',
  });
  assert.deepEqual(parseMoodReply('Fara eticheta.'), {
    mood: 'neutral',
    text: 'Fara eticheta.',
  });
});

test('normText matches firmware normalization', () => {
  assert.equal(normText('Ce mai faci?! — Bine, 100%!'), 'ce mai faci bine 100');
});

test('routeLocalCommand mirrors firmware commands (time, WoL, IP, vision) without fake phone-server PC actions', () => {
  const fixedDate = new Date('2026-12-18T14:05:00');
  const timeRes = routeLocalCommand('cât e ceasul?', { now: fixedDate });
  assert.equal(timeRes.handled, true);
  assert.equal(timeRes.text, 'Este ora 14:05.');

  const wolMissing = routeLocalCommand('trezește PC-ul');
  assert.equal(wolMissing.mood, 'sad');

  const wolValid = routeLocalCommand('trezeste pc', { mac: 'aa:bb:cc:dd:ee:ff' });
  assert.equal(wolValid.mood, 'happy');
  assert.equal(wolValid.text, 'Trezesc PC-ul.');

  const seeRes = routeLocalCommand('Ce vezi acum?');
  assert.equal(seeRes.requiresVision, 'see');

  const readRes = routeLocalCommand('citește asta');
  assert.equal(readRes.requiresVision, 'read');

  // Removed phone/ PC-agent commands are no longer simulated as local robot commands
  assert.equal(routeLocalCommand('deschide firefox').handled, false);
  assert.equal(routeLocalCommand('blocheaza ecranul').handled, false);
  // Negated WoL must never fire, and whole-word phrases never match "ce oras"
  assert.equal(routeLocalCommand('nu porneste pc-ul', { mac: 'aa:bb:cc:dd:ee:ff' }).handled, false);
  assert.equal(routeLocalCommand('cat e capitala orasului Paris?').handled, false);
  // Room temperature is not an SoC local command either
  assert.equal(routeLocalCommand('care e temperatura camerei').handled, false);

  const ipRes = routeLocalCommand('Care e adresa IP?');
  assert.equal(ipRes.handled, true);
  assert.ok(ipRes.text?.includes('deskbot.local'));
});

test('validatePinConfig accepts defaults and flags forbidden/duplicate pins', () => {
  assert.equal(validatePinConfig(DEFAULT_PIN_CONFIG).length, 0);

  const forbidden = validatePinConfig({ ...DEFAULT_PIN_CONFIG, sda: 26 });
  assert.ok(forbidden.some((i) => i.severity === 'error' && i.pin === 26));

  const usbPin = validatePinConfig({ ...DEFAULT_PIN_CONFIG, scl: 19 });
  assert.ok(usbPin.some((i) => i.severity === 'error' && i.pin === 19));

  const conflict = validatePinConfig({ ...DEFAULT_PIN_CONFIG, ws: 41 });
  assert.ok(conflict.some((i) => i.severity === 'error' && i.field === 'conflict' && i.pin === 41));

  const badCam = validatePinConfig({ ...DEFAULT_PIN_CONFIG, camPins: '15,4,5' });
  assert.ok(badCam.some((i) => i.field === 'camPins'));
});

test('isForbiddenEsp32S3Pin matches firmware config.h rules exactly', () => {
  // config_pin_valid(): -1 (unused) and safe pins are accepted.
  for (const p of [-1, 1, 18, 21, 25, 38, 42, 47, 48]) {
    assert.equal(isForbiddenEsp32S3Pin(p), null, `GPIO ${p} should be allowed`);
  }
  // Strapping pins 45/46 plus flash/PSRAM, USB and UART0 pins are forbidden.
  for (const p of [19, 20, 26, 31, 37, 43, 44, 45, 46]) {
    assert.notEqual(isForbiddenEsp32S3Pin(p), null, `GPIO ${p} should be forbidden`);
  }
  // Out of range (<1 except -1, >48) is rejected.
  assert.notEqual(isForbiddenEsp32S3Pin(0), null);
  assert.notEqual(isForbiddenEsp32S3Pin(49), null);
});

test('validatePinConfig allows -1 (unused) and rejects strapping pins 45/46', () => {
  const unusedOk = validatePinConfig({ ...DEFAULT_PIN_CONFIG, sda: -1 });
  assert.equal(unusedOk.some((i) => i.severity === 'error' && i.pin === -1), false);
  // Multiple -1 (unused) pins never conflict with each other (matches firmware)
  const manyUnused = validatePinConfig({
    ...DEFAULT_PIN_CONFIG,
    sda: -1,
    scl: -1,
    sck: -1,
    ws: -1,
    sd: -1,
    camPins: Array(14).fill('-1').join(','),
  });
  assert.equal(manyUnused.filter((i) => i.severity === 'error').length, 0);

  const strapping = validatePinConfig({ ...DEFAULT_PIN_CONFIG, sda: 45 });
  assert.ok(strapping.some((i) => i.severity === 'error' && i.pin === 45));
});

test('validateMacAddress validates empty optional or 12 hex digits', () => {
  assert.equal(validateMacAddress(''), true);
  assert.equal(validateMacAddress('aa:bb:cc:dd:ee:ff'), true);
  assert.equal(validateMacAddress('AA-BB-CC-DD-EE-FF'), true);
  assert.equal(validateMacAddress('aa:bb:cc'), false);
  // Junk separators/invalid hex are rejected, not silently stripped.
  assert.equal(validateMacAddress('aa#bb!cc:dd:ee:ff'), false);
  assert.equal(validateMacAddress('zz aa:bb:cc:dd:ee:ff'), false);
});

test('parsePartitionsCsv calculates sequential offsets matching ESP-IDF', () => {
  const csv = `
# Name, Type, SubType, Offset, Size, Flags
nvs, data, nvs, 0x9000, 0x6000,
phy_init, data, phy, 0xf000, 0x1000,
factory, app, factory, 0x10000, 4M,
model, data, spiffs, , 4M,
storage, data, spiffs, , 1M,
`;
  const parts = parsePartitionsCsv(csv);
  assert.equal(parts.length, 5);
  assert.equal(parts[2].name, 'factory');
  assert.equal(parts[2].offsetHex, '0x10000');
  assert.equal(parts[3].name, 'model');
  assert.equal(parts[3].offsetHex, '0x410000');
  assert.equal(parts[4].name, 'storage');
  assert.equal(parts[4].offsetHex, '0x810000');
  assert.equal(parts[4].sizeLabel, '1 MB');
});

test('buildPatchAudit verifies GPLv3 license and always-on web server + mDNS', () => {
  const mk = (path: string, content: string) => ({
    path,
    name: path.split('/').pop() || path,
    category: 'test',
    language: 'text',
    bytes: content.length,
    lines: content.split('\n').length,
    content,
  });

  const findings = buildPatchAudit([
    mk('LICENSE', 'GNU GENERAL PUBLIC LICENSE\nVersion 3, 29 June 2007'),
    mk('firmware/idf/main/eyes.h', 'class Eyes {};'),
    mk('firmware/idf/main/webserver.h', 'bool webserver_start(void);'),
    mk('firmware/idf/main/webserver.cpp', '"/api/status" "/api/cam" "/config" "/license"'),
    mk('firmware/idf/main/idf_component.yml', 'espressif/mdns: "^1.4.0"'),
    mk('firmware/idf/main/net.c', 'mdns_hostname_set("deskbot");'),
    mk('firmware/idf/main/main.cpp', '#include "eyes.h"\nwebserver_start(&webHooks);'),
  ]);

  assert.equal(findings.find((f) => f.id === 'eyes-h-included')?.severity, 'pass');
  assert.equal(findings.find((f) => f.id === 'license-gplv3')?.severity, 'pass');
  assert.equal(findings.find((f) => f.id === 'always-on-webserver')?.severity, 'pass');
  assert.equal(findings.some((f) => f.file.includes('phone/')), false);
});
