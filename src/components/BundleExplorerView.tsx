import { useMemo, useState } from 'react';
import { Search, Copy, Check, Download, FileCode } from 'lucide-react';
import type { BundleFile, DeskbotBundle } from '../types';
import { formatBytes } from '../utils/deskbotLogic';

interface BundleExplorerViewProps {
  bundle: DeskbotBundle;
}

const CATEGORIES = ['Toate', 'ESP-IDF Main', 'Configurare Build', 'Server Python & Web', 'CI/CD & Licență'];

export function BundleExplorerView({ bundle }: BundleExplorerViewProps) {
  const [category, setCategory] = useState('Toate');
  const [query, setQuery] = useState('');
  const [selectedPath, setSelectedPath] = useState<string>(
    bundle.files.find((f) => f.path.endsWith('main.cpp'))?.path ?? bundle.files[0]?.path ?? ''
  );
  const [copied, setCopied] = useState(false);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    return bundle.files.filter((f) => {
      const catOk = category === 'Toate' || f.category === category;
      const qOk = !q || f.path.toLowerCase().includes(q) || f.content.toLowerCase().includes(q);
      return catOk && qOk;
    });
  }, [bundle.files, category, query]);

  const activeFile: BundleFile | undefined = useMemo(() => {
    return bundle.files.find((f) => f.path === selectedPath) ?? filtered[0] ?? bundle.files[0];
  }, [bundle.files, filtered, selectedPath]);

  const handleCopy = async () => {
    if (!activeFile) return;
    try {
      await navigator.clipboard?.writeText(activeFile.content);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1800);
    } catch (err) {
      console.error('Copiere în clipboard eșuată:', err);
    }
  };

  const handleDownloadFile = () => {
    if (!activeFile) return;
    const blob = new Blob([activeFile.content], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = activeFile.name;
    a.click();
    // Defer the revoke so the browser can start the download before the blob URL
    // is released (revoking synchronously can cancel it in some browsers).
    window.setTimeout(() => URL.revokeObjectURL(url), 0);
  };

  const codeLines = useMemo(() => (activeFile ? activeFile.content.split('\n') : []), [activeFile]);

  return (
    <div className="flex flex-col gap-5">
      <div className="flex flex-wrap items-end justify-between gap-4">
        <div>
          <h1 className="text-xl font-semibold text-[#eceff3] tracking-tight">Fișiere pachet Deskbot</h1>
          <p className="text-sm text-[#94a0ad] mt-1 tabular-nums">
            {bundle.totalFiles} fișiere · {formatBytes(bundle.totalBytes)} · Licență {bundle.licenta}
          </p>
        </div>

        <div className="relative w-full sm:w-72">
          <Search className="w-4 h-4 text-[#7c8794] absolute left-3 top-1/2 -translate-y-1/2 pointer-events-none" aria-hidden="true" />
          <label htmlFor="bundle-search" className="sr-only">Caută fișier sau cod</label>
          <input
            id="bundle-search"
            type="search"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Caută nume fișier sau cod..."
            className="w-full pl-9 pr-3 py-2 text-sm bg-[#15191e] border border-[#262c33] rounded-lg text-[#eceff3] placeholder:text-[#6f7b89] focus:outline-none focus:border-[#4cc2a1]"
          />
        </div>
      </div>

      {/* Category tabs */}
      <div className="flex flex-wrap items-center gap-1.5" role="tablist" aria-label="Categorii fișiere">
        {CATEGORIES.map((cat) => (
          <button
            key={cat}
            type="button"
            role="tab"
            aria-selected={category === cat}
            onClick={() => setCategory(cat)}
            className={`px-3 py-1.5 text-xs font-medium rounded-lg border transition-colors whitespace-nowrap shrink-0 ${
              category === cat
                ? 'bg-[#122923] border-[#4cc2a1] text-[#4cc2a1]'
                : 'bg-[#15191e] border-[#262c33] text-[#94a0ad] hover:text-[#eceff3]'
            }`}
          >
            {cat}
          </button>
        ))}
      </div>

      <div className="grid grid-cols-1 lg:grid-cols-12 gap-5 items-stretch">
        {/* File list */}
        <aside className="lg:col-span-4 bg-[#15191e] border border-[#262c33] rounded-2xl overflow-hidden flex flex-col max-h-[640px]">
          <div className="px-4 py-3 border-b border-[#262c33] text-xs text-[#94a0ad] tabular-nums">
            {filtered.length} din {bundle.totalFiles} afișate
          </div>
          <div className="overflow-y-auto code-scroll divide-y divide-[#20262d] flex-1">
            {filtered.length === 0 ? (
              <p className="p-6 text-sm text-[#94a0ad] text-center">Niciun fișier nu corespunde căutării.</p>
            ) : (
              filtered.map((file) => {
                const isActive = activeFile?.path === file.path;
                return (
                  <button
                    key={file.path}
                    type="button"
                    onClick={() => setSelectedPath(file.path)}
                    className={`w-full text-left px-4 py-2.5 transition-colors flex items-start justify-between gap-3 ${
                      isActive ? 'bg-[#122923]' : 'hover:bg-[#1b2026]'
                    }`}
                  >
                    <div className="min-w-0">
                      <div className={`text-sm font-mono truncate ${isActive ? 'text-[#4cc2a1] font-medium' : 'text-[#eceff3]'}`}>
                        {file.name}
                      </div>
                      <div className="text-[11px] font-mono text-[#7c8794] truncate mt-0.5">{file.path}</div>
                    </div>
                    <div className="text-[11px] font-mono text-[#94a0ad] tabular-nums text-right shrink-0 mt-0.5">
                      <div>{file.lines} ln</div>
                      <div className="text-[#7c8794]">{formatBytes(file.bytes)}</div>
                    </div>
                  </button>
                );
              })
            )}
          </div>
        </aside>

        {/* Code viewer */}
        <section className="lg:col-span-8 bg-[#15191e] border border-[#262c33] rounded-2xl overflow-hidden flex flex-col max-h-[640px]">
          {activeFile ? (
            <>
              <div className="px-4 py-3 border-b border-[#262c33] flex flex-wrap items-center justify-between gap-3">
                <div className="min-w-0 flex items-center gap-2">
                  <FileCode className="w-4 h-4 text-[#4cc2a1] shrink-0" aria-hidden="true" />
                  <span className="text-sm font-mono text-[#eceff3] truncate">{activeFile.path}</span>
                </div>
                <div className="flex items-center gap-2 shrink-0">
                  <span className="text-xs font-mono text-[#94a0ad] tabular-nums hidden sm:inline">
                    {activeFile.lines} linii · {formatBytes(activeFile.bytes)}
                  </span>
                  <button
                    type="button"
                    onClick={() => void handleCopy()}
                    className="px-2.5 py-1.5 text-xs font-medium rounded-md border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
                  >
                    {copied ? <Check className="w-3.5 h-3.5 text-[#4cc2a1]" aria-hidden="true" /> : <Copy className="w-3.5 h-3.5" aria-hidden="true" />}
                    {copied ? 'Copiat' : 'Copiază'}
                  </button>
                  <button
                    type="button"
                    onClick={handleDownloadFile}
                    className="px-2.5 py-1.5 text-xs font-medium rounded-md border border-[#262c33] bg-[#0e1114] text-[#eceff3] hover:border-[#4cc2a1] transition-colors inline-flex items-center gap-1.5 whitespace-nowrap shrink-0"
                  >
                    <Download className="w-3.5 h-3.5" aria-hidden="true" />
                    Descarcă
                  </button>
                </div>
              </div>
              <div className="flex-1 overflow-auto code-scroll bg-[#0e1114] p-4">
                <table className="w-full border-collapse font-mono text-xs leading-5">
                  <tbody>
                    {codeLines.map((line, i) => (
                      <tr key={i} className="hover:bg-[#15191e]/60">
                        <td className="select-none pr-4 text-right text-[#596470] tabular-nums align-top w-10">
                          {i + 1}
                        </td>
                        <td className="whitespace-pre text-[#dce2ea]">{line || ' '}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            </>
          ) : (
            <div className="p-8 text-sm text-[#94a0ad] text-center">Selectează un fișier pentru vizualizare.</div>
          )}
        </section>
      </div>
    </div>
  );
}
