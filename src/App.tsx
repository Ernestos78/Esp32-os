/**
 * @license
 * SPDX-License-Identifier: Apache-2.0
 */

import { useEffect, useState } from 'react';
import { Download } from 'lucide-react';
import type { DeskbotBundle, DeskbotEvent, PinConfigState } from './types';
import { DEFAULT_PIN_CONFIG } from './utils/deskbotLogic';
import { downloadBundleZip } from './utils/downloadHelpers';
import { SimulatorView } from './components/SimulatorView';
import { PinoutConfigView } from './components/PinoutConfigView';
import { BundleExplorerView } from './components/BundleExplorerView';
import { AuditView } from './components/AuditView';
import { FlashingView } from './components/FlashingView';

type ActiveTab = 'preview' | 'simulator' | 'pins' | 'files' | 'audit' | 'flash';

const NAV_ITEMS: Array<{ id: ActiveTab; label: string }> = [
  { id: 'preview', label: 'Preview HTML' },
  { id: 'simulator', label: 'Simulator' },
  { id: 'pins', label: 'Pini' },
  { id: 'files', label: 'Fișiere' },
  { id: 'audit', label: 'Audit' },
  { id: 'flash', label: 'Flashing' },
];

const PIN_STORAGE_KEY = 'deskbot-studio-pins-v1';

function loadSavedPins(): PinConfigState {
  try {
    const raw = localStorage.getItem(PIN_STORAGE_KEY);
    if (!raw) return DEFAULT_PIN_CONFIG;
    const parsed = JSON.parse(raw) as Partial<PinConfigState>;
    return { ...DEFAULT_PIN_CONFIG, ...parsed };
  } catch {
    return DEFAULT_PIN_CONFIG;
  }
}

export default function App() {
  const [tab, setTab] = useState<ActiveTab>('preview');
  const [pinConfig, setPinConfig] = useState<PinConfigState>(loadSavedPins);
  const [bundle, setBundle] = useState<DeskbotBundle | null>(null);
  const [bundleError, setBundleError] = useState('');
  const [zipBusy, setZipBusy] = useState(false);
  const [dlError, setDlError] = useState('');
  const [events, setEvents] = useState<DeskbotEvent[]>([
    {
      id: 'init-1',
      time: new Date().toLocaleTimeString('ro-RO', { hour12: false }),
      source: 'local',
      text: 'Pachet Deskbot ESP-IDF încărcat și gata de simulare.',
      mood: 'happy',
    },
  ]);

  useEffect(() => {
    try {
      localStorage.setItem(PIN_STORAGE_KEY, JSON.stringify(pinConfig));
    } catch {
      // ignore storage quota errors
    }
  }, [pinConfig]);

  useEffect(() => {
    let active = true;
    fetch('/api/bundle')
      .then(async (res) => {
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        return (await res.json()) as DeskbotBundle;
      })
      .then((data) => {
        if (active) setBundle(data);
      })
      .catch((err) => {
        if (active) {
          setBundleError(err instanceof Error ? err.message : 'Nu pot încărca pachetul Deskbot.');
        }
      });
    return () => {
      active = false;
    };
  }, []);

  const handleLogEvent = (ev: Omit<DeskbotEvent, 'id' | 'time'>) => {
    const now = new Date();
    setEvents((prev) => [
      {
        ...ev,
        id: `${now.getTime()}-${Math.random().toString(36).slice(2, 6)}`,
        time: now.toLocaleTimeString('ro-RO', { hour12: false }),
      },
      ...prev.slice(0, 39),
    ]);
  };

  const handleTabChange = (next: ActiveTab) => {
    setTab(next);
    window.scrollTo({ top: 0, behavior: 'auto' });
  };

  const handleDownloadZip = async () => {
    if (zipBusy) return;
    setDlError('');
    setZipBusy(true);
    try {
      await downloadBundleZip(bundle);
    } catch (err) {
      setDlError(err instanceof Error ? err.message : 'Nu am putut genera arhiva ZIP.');
    } finally {
      setZipBusy(false);
    }
  };

  return (
    <div className="min-h-screen text-[#eceff3] flex flex-col">
      {/* Exact 3-zone Top Bar Contract */}
      <header className="sticky top-0 z-20 bg-[#0e1114]/95 backdrop-blur-sm border-b border-[#262c33]">
        <div className="max-w-[1200px] mx-auto px-4 sm:px-6 h-16 flex items-center justify-between gap-8">
          {/* Zone 1: Single text element wordmark */}
          <button
            type="button"
            onClick={() => handleTabChange('preview')}
            className="flex items-center gap-2.5 text-lg font-bold tracking-tight text-[#eceff3] whitespace-nowrap shrink-0 hover:text-[#4cc2a1] transition-colors"
            style={{ fontFamily: 'var(--font-display)' }}
          >
            {/* Ochii Deskbot care clipesc (aceeași animație ca în panoul robotului) */}
            <svg className="deskbot-eyes shrink-0" width="27" height="19" viewBox="0 0 38 26" aria-hidden="true">
              <rect x="2" y="6" width="13" height="15" rx="4" fill="#4cc2a1" />
              <rect x="23" y="6" width="13" height="15" rx="4" fill="#4cc2a1" />
              <rect className="lid" x="2" y="6" width="13" height="15" rx="4" />
              <rect className="lid" x="23" y="6" width="13" height="15" rx="4" />
              <rect x="16" y="22" width="6" height="2" rx="1" fill="#4cc2a1" />
            </svg>
            Deskbot Studio
          </button>

          {/* Zone 2: concise single-line nav links */}
          <nav className="hidden md:flex items-center gap-6" aria-label="Navigare principală">
            {NAV_ITEMS.map((item) => {
              const active = tab === item.id;
              return (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => handleTabChange(item.id)}
                  aria-current={active ? 'page' : undefined}
                  className={`py-1 text-sm font-medium transition-colors whitespace-nowrap shrink-0 border-b-2 ${
                    active
                      ? 'text-[#eceff3] border-[#4cc2a1]'
                      : 'text-[#94a0ad] border-transparent hover:text-[#eceff3]'
                  }`}
                >
                  {item.label}
                </button>
              );
            })}
          </nav>

          {/* Zone 3: Single primary action */}
          <button
            type="button"
            onClick={() => void handleDownloadZip()}
            disabled={zipBusy}
            className="px-4 py-2 text-xs font-semibold rounded-lg bg-[#4cc2a1] text-[#06201a] hover:bg-[#5ed1b1] disabled:opacity-60 transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0 cursor-pointer"
          >
            <Download className="w-3.5 h-3.5" aria-hidden="true" />
            {zipBusy ? 'Se generează...' : 'Descarcă ZIP'}
          </button>
        </div>

        {/* Mobile secondary row only (< md) */}
        <nav
          className="md:hidden border-t border-[#1e242b] px-4 flex items-center gap-4 overflow-x-auto h-11"
          aria-label="Navigare mobilă"
        >
          {NAV_ITEMS.map((item) => {
            const active = tab === item.id;
            return (
              <button
                key={item.id}
                type="button"
                onClick={() => handleTabChange(item.id)}
                aria-current={active ? 'page' : undefined}
                className={`py-1.5 text-xs font-medium whitespace-nowrap shrink-0 border-b-2 transition-colors ${
                  active ? 'text-[#eceff3] border-[#4cc2a1]' : 'text-[#94a0ad] border-transparent'
                }`}
              >
                {item.label}
              </button>
            );
          })}
        </nav>
      </header>

      {tab === 'preview' ? (
        <main className="flex-1 w-full flex flex-col min-h-0">
          <div className="bg-[#11151a] border-b border-[#262c33] px-4 sm:px-6 h-10 flex items-center justify-between gap-4 text-xs text-[#94a0ad]">
            <span className="truncate">
              Preview live: <code className="text-[#eceff3]">firmware/idf/main/index.html</code> (oglinda din <code className="text-[#eceff3]">webserver.cpp</code>)
            </span>
            <a
              href="/api/preview-html"
              target="_blank"
              rel="noopener noreferrer"
              className="text-[#4cc2a1] hover:underline whitespace-nowrap shrink-0 font-medium"
            >
              Deschide pe ecran complet
            </a>
          </div>
          <iframe
            src="/api/preview-html"
            title="Deskbot Web UI Preview"
            className="w-full flex-1 border-0 bg-[#0b0e12]"
            style={{ minHeight: 'calc(100vh - 6.5rem)' }}
          />
        </main>
      ) : (
        <main className="flex-1 w-full max-w-[1200px] mx-auto px-4 sm:px-6 py-6 sm:py-8">
          {dlError && (
            <div role="alert" className="mb-4 rounded-xl border border-[#e06c75]/50 bg-[#211416] px-4 py-3 text-xs text-[#f29aa2] flex items-center justify-between gap-3">
              <span>{dlError}</span>
              <button type="button" onClick={() => setDlError('')} className="text-[#eceff3] hover:underline shrink-0">
                Închide
              </button>
            </div>
          )}
          {tab === 'simulator' && (
            <SimulatorView pinConfig={pinConfig} events={events} onLogEvent={handleLogEvent} />
          )}

          {tab === 'pins' && (
            <PinoutConfigView config={pinConfig} onChange={setPinConfig} />
          )}

          {(tab === 'files' || tab === 'audit' || tab === 'flash') && (
            <>
              {bundleError ? (
                <div className="rounded-2xl border border-[#e06c75]/50 bg-[#211416] p-6 text-sm text-[#f29aa2]">
                  Nu am putut încărca pachetul de fișiere: {bundleError}
                </div>
              ) : !bundle ? (
                <div className="rounded-2xl border border-[#262c33] bg-[#15191e] p-12 text-center text-sm text-[#94a0ad]">
                  Se încarcă fișierele Deskbot...
                </div>
              ) : tab === 'files' ? (
                <BundleExplorerView bundle={bundle} />
              ) : tab === 'audit' ? (
                <AuditView bundle={bundle} />
              ) : (
                <FlashingView bundle={bundle} />
              )}
            </>
          )}
        </main>
      )}

      {tab !== 'preview' && (
        <footer className="border-t border-[#1e242b] py-5">
          <div className="max-w-[1200px] mx-auto px-4 sm:px-6 flex flex-wrap items-center justify-between gap-2 text-xs text-[#7c8794]">
            <span>Deskbot ESP-IDF · Licență {bundle?.licenta ?? 'GPL-3.0'} · Studio local · robot: http://deskbot.local</span>
            <span className="tabular-nums">
              {bundle ? `${bundle.totalFiles} fișiere verificate` : 'ESP32-S3 N16R8'}
            </span>
          </div>
        </footer>
      )}
    </div>
  );
}
