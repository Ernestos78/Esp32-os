import { useState } from 'react';
import { Copy, Check, Download, FileJson, FileText, Terminal, Globe } from 'lucide-react';
import type { DeskbotBundle } from '../types';
import { downloadBundleZip, downloadLicenseFile, downloadPatchJson } from '../utils/downloadHelpers';

interface FlashingViewProps {
  bundle: DeskbotBundle;
}

function CommandBlock({ label, command }: { label: string; command: string }) {
  const [copied, setCopied] = useState(false);

  const handleCopy = async () => {
    await navigator.clipboard.writeText(command);
    setCopied(true);
    window.setTimeout(() => setCopied(false), 1800);
  };

  return (
    <div className="rounded-xl bg-[#0e1114] border border-[#262c33] overflow-hidden">
      <div className="px-3.5 py-2 border-b border-[#20262d] flex items-center justify-between gap-2">
        <span className="text-xs text-[#94a0ad] inline-flex items-center gap-1.5">
          <Terminal className="w-3.5 h-3.5" aria-hidden="true" />
          {label}
        </span>
        <button
          type="button"
          onClick={() => void handleCopy()}
          className="px-2 py-1 text-[11px] font-medium rounded border border-[#262c33] bg-[#15191e] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1 whitespace-nowrap shrink-0"
        >
          {copied ? <Check className="w-3 h-3 text-[#4cc2a1]" aria-hidden="true" /> : <Copy className="w-3 h-3" aria-hidden="true" />}
          {copied ? 'Copiat' : 'Copiază'}
        </button>
      </div>
      <pre className="p-3.5 text-xs font-mono text-[#dce2ea] overflow-x-auto code-scroll leading-relaxed whitespace-pre-wrap break-all">
        {command}
      </pre>
    </div>
  );
}

export function FlashingView({ bundle }: FlashingViewProps) {
  const [dlBusy, setDlBusy] = useState<'zip' | 'json' | 'lic' | null>(null);
  const [dlErr, setDlErr] = useState('');

  const runDl = async (kind: 'zip' | 'json' | 'lic') => {
    if (dlBusy) return;
    setDlErr('');
    setDlBusy(kind);
    try {
      if (kind === 'zip') await downloadBundleZip(bundle);
      else if (kind === 'json') await downloadPatchJson(bundle);
      else await downloadLicenseFile(bundle);
    } catch (err) {
      setDlErr(err instanceof Error ? err.message : 'Eroare la descărcare.');
    } finally {
      setDlBusy(null);
    }
  };

  const preApplyCmd =
    'mkdir -p deskbot/original && cp deskbot/firmware/deskbot/deskbot.ino deskbot/original/deskbot.ino && cp deskbot/firmware/deskbot/eyes.h deskbot/original/eyes.h && cp deskbot/phone/web/index.html deskbot/original/index.html';

  const pythonApplyCmd =
    'python3 -c "import json,pathlib; d=json.load(open(\'deskbot_patch.json\',encoding=\'utf-8\')); [ (pathlib.Path(k).parent.mkdir(parents=True,exist_ok=True), pathlib.Path(k).write_text(v,encoding=\'utf-8\')) for k,v in d[\'files\'].items() ]; print(\'Scris\',len(d[\'files\']),\'fisiere!\')"';

  const gitPushCmd =
    "rm deskbot_patch.json && git add . && git commit -m 'Switch license to GPL-3.0 and add always-on ESP32-S3 web server + mDNS' && git push";

  return (
    <div className="flex flex-col gap-6">
      {/* Hero Banner with hardware photo */}
      <section className="grid grid-cols-1 lg:grid-cols-12 gap-6 bg-[#15191e] border border-[#262c33] rounded-2xl overflow-hidden items-stretch">
        <div className="lg:col-span-7 p-6 sm:p-8 flex flex-col justify-between gap-6">
          <div>
            <h1 className="text-2xl font-semibold text-[#eceff3] tracking-tight">Aplicare patch, compilare și flashing</h1>
            <p className="text-sm text-[#c5ced8] mt-3 leading-relaxed max-w-2xl">
              {bundle.rezumat_ro}
            </p>
          </div>
          <div className="flex flex-wrap items-center gap-3">
            <button
              type="button"
              onClick={() => void runDl('zip')}
              disabled={dlBusy !== null}
              className="px-4 py-2.5 text-sm font-semibold rounded-lg bg-[#4cc2a1] text-[#06201a] hover:bg-[#5ed1b1] disabled:opacity-60 transition-colors inline-flex items-center gap-2 whitespace-nowrap shrink-0 cursor-pointer"
            >
              <Download className="w-4 h-4" aria-hidden="true" />
              {dlBusy === 'zip' ? 'Se generează ZIP...' : `Descarcă ZIP (${bundle.totalFiles} fișiere)`}
            </button>
            <button
              type="button"
              onClick={() => void runDl('json')}
              disabled={dlBusy !== null}
              className="px-4 py-2.5 text-sm font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] disabled:opacity-60 transition-colors inline-flex items-center gap-2 whitespace-nowrap shrink-0 cursor-pointer"
            >
              <FileJson className="w-4 h-4" aria-hidden="true" />
              Descarcă deskbot_patch.json
            </button>
            <button
              type="button"
              onClick={() => void runDl('lic')}
              disabled={dlBusy !== null}
              className="px-4 py-2.5 text-sm font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] disabled:opacity-60 transition-colors inline-flex items-center gap-2 whitespace-nowrap shrink-0 cursor-pointer"
            >
              <FileText className="w-4 h-4" aria-hidden="true" />
              LICENSE ({bundle.licenta})
            </button>
          </div>
          {dlErr && (
            <p role="alert" className="text-xs text-[#f29aa2]">
              {dlErr}
            </p>
          )}
        </div>
        <div className="lg:col-span-5 relative min-h-[220px] bg-[#0e1114]">
          <img
            src="/src/assets/images/deskbot_esp32s3_hardware_1797665577626.jpg"
            alt="Prototip hardware Deskbot cu ESP32-S3, OLED și cameră OV5640"
            referrerPolicy="no-referrer"
            className="w-full h-full object-cover"
          />
        </div>
      </section>

      {/* Step-by-step commands */}
      <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6 flex flex-col gap-4">
        <h2 className="text-base font-semibold text-[#eceff3]">01. Pași de aplicare peste proiectul tău</h2>
        <CommandBlock label="Backup opțional al fișierelor vechi (eyes.h este acum inclus direct)" command={preApplyCmd} />
        <CommandBlock label={`Extragere automată pentru toate cele ${bundle.totalFiles} de fișiere`} command={pythonApplyCmd} />
        <CommandBlock label="Curățare și push pe GitLab / GitHub" command={gitPushCmd} />
      </section>

      <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6 flex flex-col gap-4">
        <h2 className="text-base font-semibold text-[#eceff3]">02. Compilare &amp; scriere pe placa ESP32-S3 N16R8</h2>
        <div className="grid grid-cols-1 md:grid-cols-2 gap-4 text-sm">
          <div className="p-4 rounded-xl bg-[#0e1114] border border-[#262c33]">
            <h3 className="font-semibold text-[#eceff3]">GitLab CI</h3>
            <p className="text-xs text-[#94a0ad] mt-1.5 leading-relaxed">{bundle.cum_compilezi_si_flashezi.gitlab_ci}</p>
          </div>
          <div className="p-4 rounded-xl bg-[#0e1114] border border-[#262c33]">
            <h3 className="font-semibold text-[#eceff3]">GitHub Actions</h3>
            <p className="text-xs text-[#94a0ad] mt-1.5 leading-relaxed">{bundle.cum_compilezi_si_flashezi.github_actions}</p>
          </div>
        </div>
        <CommandBlock label="Scriere pe placă (binar combinat)" command={bundle.cum_compilezi_si_flashezi.scriere_pe_placa} />
        <CommandBlock label="Compilare și flash local cu ESP-IDF" command={bundle.cum_compilezi_si_flashezi.local_esp_idf} />
      </section>

      <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6 flex flex-col gap-4">
        <div className="flex items-center gap-2">
          <Globe className="w-4 h-4 text-[#4cc2a1]" aria-hidden="true" />
          <h2 className="text-base font-semibold text-[#eceff3]">03. Server web mereu deschis în rețea &amp; portal captiv</h2>
        </div>
        <p className="text-sm text-[#c5ced8] leading-relaxed">
          După conectarea la WiFi, robotul păstrează serverul web <strong className="text-[#eceff3] font-semibold">mereu deschis pe portul 80</strong>. Deoarece <span className="font-mono text-xs text-[#eceff3]">http://localhost</span> indică doar dispozitivul de pe care deschizi browserul, în rețea accesezi robotul direct la <span className="font-mono text-xs text-[#4cc2a1]">http://&lt;IP-ul-robotului&gt;</span> (afișat pe OLED la pornire și când îl întrebi „care e IP?”) sau la <span className="font-mono text-xs text-[#4cc2a1]">http://deskbot.local</span> prin mDNS, indiferent de IP-ul primit de la router.
        </p>
        <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-3 gap-2.5 text-xs font-mono">
          {[
            ['GET /', 'Panou OLED, expresii & cameră'],
            ['GET /config', 'WiFi, chei AI & pini NVS'],
            ['GET /api/status', 'IP, mDNS, RSSI, heap, mood'],
            ['POST /api/mood', 'Schimbă expresia ochilor'],
            ['POST /api/say', 'Afișează text pe ecranul OLED'],
            ['POST /api/chat', 'Comandă locală / chat AI'],
            ['POST /api/wake', 'Pornește ascultarea mic I2S'],
            ['GET /api/cam', 'Captură JPEG live OV5640'],
            ['GET /license', 'Notă licență GNU GPL v3.0'],
          ].map(([ep, desc]) => (
            <div key={ep} className="p-3 rounded-xl bg-[#0e1114] border border-[#262c33]">
              <div className="text-[#4cc2a1]">{ep}</div>
              <div className="text-[#94a0ad] font-sans mt-1">{desc}</div>
            </div>
          ))}
        </div>
        <p className="text-xs text-[#94a0ad] leading-relaxed">
          Dacă nu există WiFi salvat (sau ții apăsat <span className="font-mono text-[#eceff3]">BOOT</span> 3 secunde), Deskbot oprește temporar serverul de stație și pornește hotspot-ul <span className="font-mono text-[#4cc2a1]">Deskbot-Setup</span> la <span className="font-mono text-[#4cc2a1]">http://192.168.4.1</span>.
        </p>
      </section>
    </div>
  );
}
