import { useMemo, useState } from 'react';
import { AlertTriangle, CheckCircle2, Copy, Check, RotateCcw } from 'lucide-react';
import type { PinConfigState } from '../types';
import {
  CAM_PIN_LABELS,
  DEFAULT_PIN_CONFIG,
  isForbiddenEsp32S3Pin,
  parsePinList,
  validatePinConfig,
} from '../utils/deskbotLogic';

interface PinoutConfigViewProps {
  config: PinConfigState;
  onChange: (next: PinConfigState) => void;
}

export function PinoutConfigView({ config, onChange }: PinoutConfigViewProps) {
  const [copied, setCopied] = useState(false);

  const issues = useMemo(() => validatePinConfig(config), [config]);
  const errorCount = issues.filter((i) => i.severity === 'error').length;
  const camValues = useMemo(() => parsePinList(config.camPins), [config.camPins]);

  const pinUsage = useMemo(() => {
    const map = new Map<number, string[]>();
    const add = (p: number, lbl: string) => {
      if (!Number.isInteger(p)) return;
      const arr = map.get(p) ?? [];
      arr.push(lbl);
      map.set(p, arr);
    };
    add(config.sda, 'OLED SDA');
    add(config.scl, 'OLED SCL');
    add(config.sck, 'Mic SCK');
    add(config.ws, 'Mic WS');
    add(config.sd, 'Mic SD');
    parsePinList(config.lowPins).forEach((p) => add(p, 'LOW'));
    parsePinList(config.highPins).forEach((p) => add(p, 'HIGH'));
    if (camValues.length === 14) {
      camValues.forEach((p, idx) => add(p, CAM_PIN_LABELS[idx]));
    }
    return map;
  }, [config, camValues]);

  const updateNum = (field: 'sda' | 'scl' | 'sck' | 'ws' | 'sd', raw: string) => {
    const n = parseInt(raw, 10);
    onChange({ ...config, [field]: Number.isNaN(n) ? 0 : n });
  };

  const updateCamPin = (idx: number, raw: string) => {
    const arr = camValues.length === 14 ? [...camValues] : parsePinList(DEFAULT_PIN_CONFIG.camPins);
    const n = parseInt(raw, 10);
    arr[idx] = Number.isNaN(n) ? 0 : n;
    onChange({ ...config, camPins: arr.join(',') });
  };

  const exportedSnippet = useMemo(() => {
    return JSON.stringify(
      {
        ssid: config.ssid,
        mac: config.mac,
        wake: config.wake,
        sh1106: config.sh1106,
        mirror: config.mirror,
        sda: config.sda,
        scl: config.scl,
        sck: config.sck,
        ws: config.ws,
        sd: config.sd,
        lowpins: config.lowPins,
        highpins: config.highPins,
        campins: config.camPins,
      },
      null,
      2
    );
  }, [config]);

  const handleCopy = async () => {
    try {
      await navigator.clipboard?.writeText(exportedSnippet);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1800);
    } catch (err) {
      console.error('Copiere în clipboard eșuată:', err);
    }
  };

  const gpioNumbers = Array.from({ length: 48 }, (_, i) => i + 1);

  return (
    <div className="flex flex-col gap-6">
      <div className="flex flex-wrap items-end justify-between gap-4">
        <div>
          <h1 className="text-xl font-semibold text-[#eceff3] tracking-tight">Configurator pini &amp; NVS (ESP32-S3 N16R8)</h1>
          <p className="text-sm text-[#94a0ad] mt-1">
            Validare în timp real identică cu regulile de siguranță din <span className="font-mono text-xs text-[#c5ced8]">firmware/idf/main/config.c</span>.
          </p>
        </div>
        <button
          type="button"
          onClick={() => onChange(DEFAULT_PIN_CONFIG)}
          className="px-3.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#15191e] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
        >
          <RotateCcw className="w-3.5 h-3.5" aria-hidden="true" />
          Resetează implicit
        </button>
      </div>

      {/* Validation summary */}
      <section
        className={`rounded-2xl border p-4 ${
          errorCount > 0
            ? 'bg-[#211416] border-[#e06c75]/50'
            : issues.length > 0
              ? 'bg-[#1f1a12] border-[#d99b38]/50'
              : 'bg-[#101f1b] border-[#4cc2a1]/40'
        }`}
        aria-live="polite"
      >
        <div className="flex items-start gap-3">
          {errorCount > 0 ? (
            <AlertTriangle className="w-5 h-5 text-[#e06c75] shrink-0 mt-0.5" aria-hidden="true" />
          ) : issues.length > 0 ? (
            <AlertTriangle className="w-5 h-5 text-[#d99b38] shrink-0 mt-0.5" aria-hidden="true" />
          ) : (
            <CheckCircle2 className="w-5 h-5 text-[#4cc2a1] shrink-0 mt-0.5" aria-hidden="true" />
          )}
          <div className="min-w-0 flex-1">
            <h2 className="text-sm font-semibold text-[#eceff3]">
              {errorCount > 0
                ? `${errorCount} ${errorCount === 1 ? 'eroare de pini detectată' : 'erori de pini detectate'}`
                : issues.length > 0
                  ? 'Pini valizi cu avertisment minor'
                  : 'Configurație validă — niciun conflict de pini GPIO'}
            </h2>
            {issues.length > 0 && (
              <ul className="mt-2 space-y-1 text-xs text-[#dce2ea]">
                {issues.map((iss, idx) => (
                  <li key={`${iss.field}-${iss.pin ?? idx}`} className={iss.severity === 'error' ? 'text-[#f29aa2]' : 'text-[#ecc57b]'}>
                    {iss.message}
                  </li>
                ))}
              </ul>
            )}
          </div>
        </div>
      </section>

      <div className="grid grid-cols-1 lg:grid-cols-12 gap-6 items-start">
        {/* Form controls */}
        <div className="lg:col-span-7 flex flex-col gap-6">
          <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
            <h2 className="text-sm font-semibold text-[#eceff3] mb-4">OLED, Microfon I2S &amp; Mod trezire</h2>
            <div className="grid grid-cols-2 sm:grid-cols-3 gap-4">
              <div>
                <label htmlFor="pin-sda" className="block text-xs text-[#94a0ad] mb-1.5">OLED SDA</label>
                <input
                  id="pin-sda"
                  type="number"
                  value={config.sda}
                  onChange={(e) => updateNum('sda', e.target.value)}
                  className="w-full px-3 py-2 text-sm font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="pin-scl" className="block text-xs text-[#94a0ad] mb-1.5">OLED SCL</label>
                <input
                  id="pin-scl"
                  type="number"
                  value={config.scl}
                  onChange={(e) => updateNum('scl', e.target.value)}
                  className="w-full px-3 py-2 text-sm font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="cfg-oled-type" className="block text-xs text-[#94a0ad] mb-1.5">Controller OLED</label>
                <select
                  id="cfg-oled-type"
                  value={config.sh1106}
                  onChange={(e) => onChange({ ...config, sh1106: Number(e.target.value) as 0 | 1 })}
                  className="w-full px-3 py-2 text-sm bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                >
                  <option value={0}>SSD1306</option>
                  <option value={1}>SH1106 (+2px)</option>
                </select>
              </div>
              <div>
                <label htmlFor="pin-sck" className="block text-xs text-[#94a0ad] mb-1.5">Mic SCK (BCLK)</label>
                <input
                  id="pin-sck"
                  type="number"
                  value={config.sck}
                  onChange={(e) => updateNum('sck', e.target.value)}
                  className="w-full px-3 py-2 text-sm font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="pin-ws" className="block text-xs text-[#94a0ad] mb-1.5">Mic WS (LRCK)</label>
                <input
                  id="pin-ws"
                  type="number"
                  value={config.ws}
                  onChange={(e) => updateNum('ws', e.target.value)}
                  className="w-full px-3 py-2 text-sm font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="pin-sd" className="block text-xs text-[#94a0ad] mb-1.5">Mic SD (DIN)</label>
                <input
                  id="pin-sd"
                  type="number"
                  value={config.sd}
                  onChange={(e) => updateNum('sd', e.target.value)}
                  className="w-full px-3 py-2 text-sm font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
            </div>

            <div className="grid grid-cols-1 sm:grid-cols-2 gap-4 mt-4 pt-4 border-t border-[#262c33]">
              <div>
                <label htmlFor="cfg-wake" className="block text-xs text-[#94a0ad] mb-1.5">Activare microfon</label>
                <select
                  id="cfg-wake"
                  value={config.wake}
                  onChange={(e) => onChange({ ...config, wake: Number(e.target.value) as 0 | 1 | 2 })}
                  className="w-full px-3 py-2 text-sm bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                >
                  <option value={0}>Wake word „Hi ESP” (WakeNet9)</option>
                  <option value={1}>Buton BOOT (GPIO 0)</option>
                  <option value={2}>Mereu ascult</option>
                </select>
              </div>
              <div>
                <label htmlFor="cfg-mirror" className="block text-xs text-[#94a0ad] mb-1.5">Cameră răsturnată</label>
                <select
                  id="cfg-mirror"
                  value={config.mirror}
                  onChange={(e) => onChange({ ...config, mirror: Number(e.target.value) as 0 | 1 })}
                  className="w-full px-3 py-2 text-sm bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                >
                  <option value={0}>Nu (normal)</option>
                  <option value={1}>Da (oglinzire X)</option>
                </select>
              </div>
              <div>
                <label htmlFor="cfg-low" className="block text-xs text-[#94a0ad] mb-1.5">Pini LOW (masă suplimentară)</label>
                <input
                  id="cfg-low"
                  type="text"
                  value={config.lowPins}
                  onChange={(e) => onChange({ ...config, lowPins: e.target.value })}
                  className="w-full px-3 py-2 text-sm font-mono bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="cfg-high" className="block text-xs text-[#94a0ad] mb-1.5">Pini HIGH (3.3V suplimentar)</label>
                <input
                  id="cfg-high"
                  type="text"
                  value={config.highPins}
                  onChange={(e) => onChange({ ...config, highPins: e.target.value })}
                  className="w-full px-3 py-2 text-sm font-mono bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="cfg-ssid" className="block text-xs text-[#94a0ad] mb-1.5">WiFi SSID (2.4 GHz, opțional)</label>
                <input
                  id="cfg-ssid"
                  type="text"
                  value={config.ssid}
                  onChange={(e) => onChange({ ...config, ssid: e.target.value })}
                  placeholder="Nume rețea WiFi"
                  className="w-full px-3 py-2 text-sm bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] placeholder:text-[#6f7b89] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
              <div>
                <label htmlFor="cfg-mac" className="block text-xs text-[#94a0ad] mb-1.5">MAC PC (Wake-on-LAN)</label>
                <input
                  id="cfg-mac"
                  type="text"
                  value={config.mac}
                  onChange={(e) => onChange({ ...config, mac: e.target.value })}
                  placeholder="aa:bb:cc:dd:ee:ff"
                  className="w-full px-3 py-2 text-sm font-mono bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] placeholder:text-[#6f7b89] focus:outline-none focus:border-[#4cc2a1]"
                />
              </div>
            </div>
          </section>

          <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
            <h2 className="text-sm font-semibold text-[#eceff3] mb-1">Pini cameră OV5640 (14 semnale)</h2>
            <p className="text-xs text-[#94a0ad] mb-4">Alocată pe I2C/SCCB Port 1 pentru a evita conflictul cu OLED pe Port 0.</p>
            <div className="grid grid-cols-4 sm:grid-cols-7 gap-2.5">
              {CAM_PIN_LABELS.map((label, idx) => (
                <div key={label}>
                  <label htmlFor={`cam-pin-${label}`} className="block text-[11px] font-mono text-[#94a0ad] mb-1">
                    {label}
                  </label>
                  <input
                    id={`cam-pin-${label}`}
                    type="number"
                    value={camValues[idx] ?? 0}
                    onChange={(e) => updateCamPin(idx, e.target.value)}
                    className="w-full px-2 py-1.5 text-xs font-mono tabular-nums bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] focus:outline-none focus:border-[#4cc2a1]"
                  />
                </div>
              ))}
            </div>
          </section>
        </div>

        {/* Right column: GPIO matrix & JSON export */}
        <div className="lg:col-span-5 flex flex-col gap-6">
          <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
            <div className="flex flex-wrap items-baseline justify-between gap-2 mb-3">
              <h2 className="text-sm font-semibold text-[#eceff3]">Harta GPIO ESP32-S3 (1–48)</h2>
              <div className="flex items-center gap-3 text-[11px] text-[#94a0ad]">
                <span className="text-[#4cc2a1]">Alocat</span>
                <span className="text-[#e06c75]">Interzis</span>
                <span>Liber</span>
              </div>
            </div>
            <div className="grid grid-cols-6 gap-1.5">
              {gpioNumbers.map((pin) => {
                const owners = pinUsage.get(pin) ?? [];
                const forbidden = isForbiddenEsp32S3Pin(pin);
                const conflict = owners.length > 1 || (owners.length > 0 && Boolean(forbidden));

                let cls = 'bg-[#0e1114] border-[#262c33] text-[#7c8794]';
                if (conflict) {
                  cls = 'bg-[#3a161a] border-[#e06c75] text-[#ffd1d5]';
                } else if (forbidden) {
                  cls = 'bg-[#1c1415] border-[#3d2326] text-[#9c6368]';
                } else if (owners.length === 1) {
                  cls = 'bg-[#122923] border-[#4cc2a1]/50 text-[#eceff3]';
                }

                return (
                  <div
                    key={pin}
                    title={
                      forbidden
                        ? `GPIO ${pin}: ${forbidden}`
                        : owners.length
                          ? `GPIO ${pin}: ${owners.join(', ')}`
                          : `GPIO ${pin}: liber`
                    }
                    className={`rounded-md border px-1.5 py-1 text-center ${cls}`}
                  >
                    <div className="text-[11px] font-mono tabular-nums font-medium leading-tight">{pin}</div>
                    <div className="text-[10px] leading-tight truncate mt-0.5 opacity-80">
                      {conflict ? 'ERR' : forbidden ? 'RSV' : owners[0] ? owners[0].replace('OLED ', '').replace('Mic ', '') : '—'}
                    </div>
                  </div>
                );
              })}
            </div>
          </section>

          <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
            <div className="flex items-center justify-between gap-2 mb-3">
              <h2 className="text-sm font-semibold text-[#eceff3]">Export parametri NVS</h2>
              <button
                type="button"
                onClick={() => void handleCopy()}
                className="px-2.5 py-1.5 text-xs font-medium rounded-md border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
              >
                {copied ? <Check className="w-3.5 h-3.5 text-[#4cc2a1]" aria-hidden="true" /> : <Copy className="w-3.5 h-3.5" aria-hidden="true" />}
                {copied ? 'Copiat' : 'Copiază JSON'}
              </button>
            </div>
            <pre className="p-3.5 rounded-xl bg-[#0e1114] border border-[#262c33] text-xs font-mono text-[#c5ced8] overflow-x-auto code-scroll leading-relaxed">
              {exportedSnippet}
            </pre>
          </section>
        </div>
      </div>
    </div>
  );
}
