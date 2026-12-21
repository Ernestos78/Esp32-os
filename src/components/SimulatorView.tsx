import { useRef, useState } from 'react';
import { Eye, Send, Monitor, Lock, Moon, Volume2, VolumeX, Volume1, Upload, Mic, Sparkles, Power, FileText } from 'lucide-react';
import { OledEyesCanvas } from './OledEyesCanvas';
import type { DeskbotEvent, DeskbotMood, PinConfigState } from '../types';
import { ALL_MOODS, MOOD_LABELS, routeLocalCommand, asciiFold, wrapOledLines } from '../utils/deskbotLogic';

interface SimulatorViewProps {
  pinConfig: PinConfigState;
  events: DeskbotEvent[];
  onLogEvent: (ev: Omit<DeskbotEvent, 'id' | 'time'>) => void;
}

const SAMPLE_HW_IMAGE = '/src/assets/images/deskbot_esp32s3_hardware_1797665577626.jpg';

export function SimulatorView({ pinConfig, events, onLogEvent }: SimulatorViewProps) {
  const [mood, setMood] = useState<DeskbotMood>('neutral');
  const [subtitle, setSubtitle] = useState('');
  const [subtitleKey, setSubtitleKey] = useState(0);
  const [lastReply, setLastReply] = useState('Salut! Alege o expresie sau scrie o comandă (ex: „cât e ceasul”, „trezește PC”).');
  const [input, setInput] = useState('');
  const [busy, setBusy] = useState(false);
  const [errorMsg, setErrorMsg] = useState('');
  const [trackCursor, setTrackCursor] = useState(true);
  const [pixelGrid, setPixelGrid] = useState(true);
  const [listening, setListening] = useState(false);
  const [previewImg, setPreviewImg] = useState<string>(SAMPLE_HW_IMAGE);
  const [previewMime, setPreviewMime] = useState<string>('image/jpeg');
  const fileInputRef = useRef<HTMLInputElement | null>(null);
  const chatHistoryRef = useRef<Array<{ role: 'user' | 'assistant'; text: string }>>([]);

  const showOnOled = (text: string, nextMood: DeskbotMood) => {
    setMood(nextMood);
    setSubtitle(text);
    setSubtitleKey((k) => k + 1);
    setLastReply(text);
  };

  const runVisionAnalysis = async (mode: 'see' | 'read') => {
    setErrorMsg('');
    setBusy(true);
    setMood('think');
    setLastReply(mode === 'read' ? 'Citesc textul din imagine...' : 'Analizez imaginea...');
    try {
      let base64 = '';
      let mime = previewMime;

      if (previewImg.startsWith('data:')) {
        const comma = previewImg.indexOf(',');
        mime = previewImg.slice(5, previewImg.indexOf(';')) || 'image/jpeg';
        base64 = previewImg.slice(comma + 1);
      } else {
        const imgResp = await fetch(previewImg);
        const blob = await imgResp.blob();
        mime = blob.type || 'image/jpeg';
        base64 = await new Promise<string>((resolve, reject) => {
          const reader = new FileReader();
          reader.onload = () => {
            const s = String(reader.result || '');
            resolve(s.includes(',') ? s.slice(s.indexOf(',') + 1) : s);
          };
          reader.onerror = () => reject(new Error('Nu pot citi imaginea selectată.'));
          reader.readAsDataURL(blob);
        });
      }

      const resp = await fetch('/api/deskbot/vision', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ imageBase64: base64, mimeType: mime, mode }),
      });
      const data = await resp.json();
      if (!resp.ok) {
        throw new Error(data.error || `Eroare HTTP ${resp.status}`);
      }
      const nextMood = (ALL_MOODS.includes(data.mood) ? data.mood : 'neutral') as DeskbotMood;
      showOnOled(data.text, nextMood);
      onLogEvent({
        source: 'vision',
        heard: mode === 'read' ? 'citește asta' : 'ce vezi?',
        text: data.text,
        mood: nextMood,
      });
    } catch (err) {
      const msg = err instanceof Error ? err.message : 'Eroare analiză imagine.';
      setErrorMsg(msg);
      setMood('sad');
      setLastReply(msg);
      onLogEvent({ source: 'eroare', text: msg, mood: 'sad' });
    } finally {
      setBusy(false);
    }
  };

  const handleSend = async (rawText?: string) => {
    const query = (rawText ?? input).trim();
    if (!query || busy) return;
    setErrorMsg('');
    if (!rawText) setInput('');

    const local = routeLocalCommand(query, { mac: pinConfig.mac });
    if (local.handled) {
      if (local.requiresVision) {
        await runVisionAnalysis(local.requiresVision);
        return;
      }
      const nextMood = local.mood ?? 'neutral';
      const replyText = local.text ?? '';
      showOnOled(replyText, nextMood);
      onLogEvent({
        source: local.source ?? 'local',
        heard: query,
        text: replyText,
        mood: nextMood,
      });
      return;
    }

    setBusy(true);
    setMood('think');
    setLastReply('Gândesc...');
    try {
      const resp = await fetch('/api/deskbot/chat', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ message: query, history: chatHistoryRef.current }),
      });
      const data = await resp.json();
      if (!resp.ok) {
        throw new Error(data.error || `Eroare HTTP ${resp.status}`);
      }
      const nextMood = (ALL_MOODS.includes(data.mood) ? data.mood : 'neutral') as DeskbotMood;
      chatHistoryRef.current = [
        ...chatHistoryRef.current.slice(-4),
        { role: 'user', text: query },
        { role: 'assistant', text: data.text },
      ];
      showOnOled(data.text, nextMood);
      onLogEvent({
        source: 'web',
        heard: query,
        text: data.text,
        mood: nextMood,
      });
    } catch (err) {
      const msg = err instanceof Error ? err.message : 'Eroare comunicare AI.';
      setErrorMsg(msg);
      setMood('sad');
      setLastReply(msg);
      onLogEvent({ source: 'eroare', heard: query, text: msg, mood: 'sad' });
    } finally {
      setBusy(false);
    }
  };

  const handleDisplayOnly = () => {
    const text = input.trim();
    if (!text) return;
    setErrorMsg('');
    showOnOled(text, mood);
    onLogEvent({ source: 'oled', text: asciiFold(text), mood });
    setInput('');
  };

  const handleWakePulse = () => {
    setListening(true);
    setMood('happy');
    setSubtitle('Hi ESP! Te ascult.');
    setSubtitleKey((k) => k + 1);
    setLastReply('Simulare declanșare WakeNet „Hi ESP” — microfon I2S activ 2.5 s.');
    onLogEvent({ source: 'local', heard: 'Hi ESP', text: 'Wake word detectat.', mood: 'happy' });
    window.setTimeout(() => setListening(false), 2600);
  };

  const handleFileUpload = (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    if (!file.type.startsWith('image/')) {
      setErrorMsg('Te rog încarcă un fișier imagine (JPG, PNG, WebP).');
      return;
    }
    setErrorMsg('');
    setPreviewMime(file.type);
    const reader = new FileReader();
    reader.onload = () => setPreviewImg(String(reader.result || ''));
    reader.readAsDataURL(file);
  };

  const pcAction = (label: string, cmd: string) => {
    void handleSend(cmd);
    if (!cmd) {
      onLogEvent({ source: 'pc', text: label, mood: 'neutral' });
    }
  };

  const wrappedCount = subtitle ? wrapOledLines(subtitle, 21).length : 0;

  return (
    <div className="grid grid-cols-1 lg:grid-cols-12 gap-5 items-start">
      {/* Left main column: OLED bezel + Command Bar + Expressions */}
      <div className="lg:col-span-7 flex flex-col gap-5">
        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-5">
          <div className="flex flex-wrap items-baseline justify-between gap-2 mb-3">
            <div>
              <h1 className="text-lg font-semibold text-[#eceff3] tracking-tight">Simulator OLED Deskbot</h1>
              <p className="text-xs text-[#94a0ad] mt-0.5">
                Fizică ochi din <span className="font-mono text-[#c5ced8]">index.html</span> · subtitru 21 col. din <span className="font-mono text-[#c5ced8]">textutil.h</span>
              </p>
            </div>
            <div className="flex items-center gap-2.5 text-xs text-[#94a0ad] tabular-nums">
              <span>{MOOD_LABELS[mood]}</span>
              <span aria-hidden="true">·</span>
              <span>{pinConfig.wake === 0 ? 'Hi ESP' : pinConfig.wake === 1 ? 'Buton BOOT' : 'Mereu ascult'}</span>
            </div>
          </div>

          <div className="max-w-[580px] mx-auto">
            <OledEyesCanvas
              mood={mood}
              subtitle={subtitle}
              subtitleKey={subtitleKey}
              trackCursor={trackCursor}
              mirror={pinConfig.mirror === 1}
              pixelGrid={pixelGrid}
              isSh1106={pinConfig.sh1106 === 1}
              listening={listening}
            />
          </div>

          <div className="mt-3 flex flex-wrap items-center justify-between gap-2 pt-3 border-t border-[#262c33]">
            <p className={`text-xs sm:text-sm ${errorMsg ? 'text-[#e06c75]' : 'text-[#dce2ea]'}`} aria-live="polite">
              {lastReply}
            </p>
            {wrappedCount > 0 && (
              <span className="text-xs font-mono text-[#94a0ad] tabular-nums whitespace-nowrap shrink-0">
                {wrappedCount} linii OLED
              </span>
            )}
          </div>

          <div className="mt-3 flex flex-wrap items-center gap-2">
            <button
              type="button"
              onClick={() => setTrackCursor((v) => !v)}
              className={`px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors whitespace-nowrap shrink-0 ${
                trackCursor
                  ? 'bg-[#122923] border-[#4cc2a1]/50 text-[#4cc2a1]'
                  : 'bg-[#0e1114] border-[#262c33] text-[#94a0ad] hover:text-[#eceff3]'
              }`}
            >
              Urmărire cursor: {trackCursor ? 'Pornită' : 'Oprită'}
            </button>
            <button
              type="button"
              onClick={() => setPixelGrid((v) => !v)}
              className={`px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors whitespace-nowrap shrink-0 ${
                pixelGrid
                  ? 'bg-[#122923] border-[#4cc2a1]/50 text-[#4cc2a1]'
                  : 'bg-[#0e1114] border-[#262c33] text-[#94a0ad] hover:text-[#eceff3]'
              }`}
            >
              Grilă pixeli OLED: {pixelGrid ? 'Da' : 'Nu'}
            </button>
            <button
              type="button"
              onClick={handleWakePulse}
              className="px-3 py-1.5 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Mic className="w-3.5 h-3.5" aria-hidden="true" />
              Simulează „Hi ESP”
            </button>
          </div>
        </section>

        {/* Expressions */}
        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-5">
          <h2 className="text-sm font-semibold text-[#eceff3] mb-3">Expresie ochi</h2>
          <div className="grid grid-cols-3 sm:grid-cols-5 gap-2">
            {ALL_MOODS.map((m) => (
              <button
                key={m}
                type="button"
                onClick={() => {
                  setMood(m);
                  setErrorMsg('');
                }}
                aria-pressed={mood === m}
                className={`px-3 py-2 text-xs font-medium rounded-lg border transition-colors whitespace-nowrap shrink-0 ${
                  mood === m
                    ? 'bg-[#122923] border-[#4cc2a1] text-[#4cc2a1]'
                    : 'bg-[#0e1114] border-[#262c33] text-[#c5ced8] hover:border-[#3c4652] hover:text-[#eceff3]'
                }`}
              >
                {MOOD_LABELS[m]}
              </button>
            ))}
          </div>
        </section>

        {/* Talk to bot */}
        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-5">
          <div className="flex items-baseline justify-between gap-2 mb-3">
            <h2 className="text-sm font-semibold text-[#eceff3]">Vorbește cu Deskbot</h2>
            <span className="text-xs text-[#94a0ad]">Comenzi locale sau Gemini server</span>
          </div>
          <form
            onSubmit={(e) => {
              e.preventDefault();
              void handleSend();
            }}
            className="flex flex-col sm:flex-row gap-2.5"
          >
            <label htmlFor="deskbot-prompt" className="sr-only">
              Mesaj sau comandă pentru Deskbot
            </label>
            <input
              id="deskbot-prompt"
              type="text"
              value={input}
              onChange={(e) => setInput(e.target.value)}
              placeholder="ex: cât e ceasul / trezește PC / spune o glumă scurtă"
              className="flex-1 min-w-0 px-3.5 py-2 text-sm bg-[#0e1114] border border-[#262c33] rounded-lg text-[#eceff3] placeholder:text-[#6f7b89] focus:outline-none focus:border-[#4cc2a1]"
            />
            <div className="flex gap-2 shrink-0">
              <button
                type="submit"
                disabled={busy || !input.trim()}
                className="px-4 py-2 text-sm font-semibold rounded-lg bg-[#4cc2a1] text-[#06201a] hover:bg-[#5ed1b1] disabled:opacity-50 disabled:cursor-not-allowed transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
              >
                <Send className="w-4 h-4" aria-hidden="true" />
                {busy ? 'Se trimite...' : 'Trimite'}
              </button>
              <button
                type="button"
                disabled={!input.trim()}
                onClick={handleDisplayOnly}
                className="px-3.5 py-2 text-sm font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] disabled:opacity-50 disabled:cursor-not-allowed transition-colors whitespace-nowrap shrink-0"
              >
                Pe OLED
              </button>
            </div>
          </form>

          <div className="mt-3 flex flex-wrap gap-2">
            {['Cât e ceasul?', 'Care e IP?', 'Trezește PC', 'Deschide Firefox', 'Salut, cine ești?'].map((preset) => (
              <button
                key={preset}
                type="button"
                onClick={() => void handleSend(preset)}
                className="px-2.5 py-1 text-xs rounded-md bg-[#1b2026] text-[#94a0ad] hover:text-[#eceff3] hover:bg-[#232a33] transition-colors whitespace-nowrap shrink-0"
              >
                {preset}
              </button>
            ))}
          </div>
        </section>
      </div>

      {/* Right side column: Vision Test + PC Actions + Event Log */}
      <div className="lg:col-span-5 flex flex-col gap-6">
        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
          <div className="flex items-baseline justify-between gap-2 mb-3">
            <h2 className="text-sm font-semibold text-[#eceff3]">Test cameră OV5640 (Vision)</h2>
            <span className="text-xs text-[#94a0ad]">Gemini Vision</span>
          </div>

          <div className="relative aspect-[16/10] w-full rounded-xl overflow-hidden bg-[#0e1114] border border-[#262c33]">
            <img
              src={previewImg}
              alt="Cadru cameră Deskbot pentru testare vizuală"
              referrerPolicy="no-referrer"
              className="w-full h-full object-cover"
            />
          </div>

          <input
            ref={fileInputRef}
            type="file"
            accept="image/*"
            onChange={handleFileUpload}
            className="hidden"
            aria-label="Încarcă o fotografie pentru analiza Deskbot"
          />

          <div className="mt-3 grid grid-cols-3 gap-2">
            <button
              type="button"
              onClick={() => fileInputRef.current?.click()}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Upload className="w-3.5 h-3.5" aria-hidden="true" />
              Încarcă
            </button>
            <button
              type="button"
              disabled={busy}
              onClick={() => void runVisionAnalysis('see')}
              className="px-2.5 py-2 text-xs font-semibold rounded-lg bg-[#4cc2a1] text-[#06201a] hover:bg-[#5ed1b1] disabled:opacity-50 transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Eye className="w-3.5 h-3.5" aria-hidden="true" />
              Ce vezi?
            </button>
            <button
              type="button"
              disabled={busy}
              onClick={() => void runVisionAnalysis('read')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] disabled:opacity-50 transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <FileText className="w-3.5 h-3.5" aria-hidden="true" />
              Citește
            </button>
          </div>
        </section>

        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
          <div className="flex items-baseline justify-between gap-2 mb-3">
            <h2 className="text-sm font-semibold text-[#eceff3]">Comenzi PC (simulare)</h2>
            <span className="text-xs font-mono text-[#94a0ad]">
              {pinConfig.mac ? `MAC: ${pinConfig.mac}` : 'MAC nesetat'}
            </span>
          </div>
          <div className="grid grid-cols-3 gap-2">
            <button
              type="button"
              onClick={() => pcAction('Wake-on-LAN', 'trezeste pc')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Power className="w-3.5 h-3.5" aria-hidden="true" />
              Trezește
            </button>
            <button
              type="button"
              onClick={() => pcAction('Blocare', 'blocheaza')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Lock className="w-3.5 h-3.5" aria-hidden="true" />
              Blochează
            </button>
            <button
              type="button"
              onClick={() => pcAction('Somn', 'somn')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Moon className="w-3.5 h-3.5" aria-hidden="true" />
              Somn
            </button>
            <button
              type="button"
              onClick={() => pcAction('Volum jos', 'volum jos')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Volume1 className="w-3.5 h-3.5" aria-hidden="true" />
              Vol -
            </button>
            <button
              type="button"
              onClick={() => pcAction('Mute', 'mute')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <VolumeX className="w-3.5 h-3.5" aria-hidden="true" />
              Mute
            </button>
            <button
              type="button"
              onClick={() => pcAction('Volum sus', 'volum sus')}
              className="px-2.5 py-2 text-xs font-medium rounded-lg border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center justify-center gap-1.5 whitespace-nowrap shrink-0"
            >
              <Volume2 className="w-3.5 h-3.5" aria-hidden="true" />
              Vol +
            </button>
          </div>
          <div className="mt-2.5 flex flex-wrap gap-2">
            {['Firefox', 'Terminal', 'Spotify', 'Discord'].map((appName) => (
              <button
                key={appName}
                type="button"
                onClick={() => pcAction(`Deschide ${appName}`, `deschide ${appName.toLowerCase()}`)}
                className="px-2.5 py-1 text-xs rounded-md bg-[#1b2026] text-[#94a0ad] hover:text-[#eceff3] inline-flex items-center gap-1 whitespace-nowrap shrink-0"
              >
                <Monitor className="w-3 h-3" aria-hidden="true" />
                {appName}
              </button>
            ))}
          </div>
        </section>

        <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-5">
          <div className="flex items-baseline justify-between gap-2 mb-3">
            <h2 className="text-sm font-semibold text-[#eceff3]">Jurnal evenimente</h2>
            <span className="text-xs font-mono text-[#94a0ad] tabular-nums">
              {events.length === 1 ? '1 intrare' : `${events.length} intrări`}
            </span>
          </div>
          {events.length === 0 ? (
            <p className="text-xs text-[#94a0ad] py-4 text-center">
              Nicio acțiune încă. Trimite o comandă sau testează o expresie.
            </p>
          ) : (
            <div className="divide-y divide-[#262c33] max-h-60 overflow-y-auto code-scroll pr-1">
              {events.slice(0, 15).map((ev) => (
                <div key={ev.id} className="py-2.5 first:pt-0 last:pb-0">
                  <div className="flex items-center justify-between gap-2 text-xs text-[#94a0ad]">
                    <span className="font-mono tabular-nums">
                      {ev.time} · {ev.source}
                    </span>
                    <span className="text-[#c5ced8]">{MOOD_LABELS[ev.mood]}</span>
                  </div>
                  {ev.heard && (
                    <div className="text-xs text-[#4cc2a1] mt-0.5 flex items-center gap-1">
                      <Sparkles className="w-3 h-3 shrink-0" aria-hidden="true" />
                      <span>{ev.heard}</span>
                    </div>
                  )}
                  <p className="text-xs text-[#eceff3] mt-0.5 leading-relaxed">{ev.text}</p>
                </div>
              ))}
            </div>
          )}
        </section>
      </div>
    </div>
  );
}
