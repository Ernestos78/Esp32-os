import { useMemo } from 'react';
import { CheckCircle2, AlertTriangle, Info, HardDrive } from 'lucide-react';
import type { DeskbotBundle } from '../types';
import { buildPatchAudit, parsePartitionsCsv } from '../utils/deskbotLogic';

interface AuditViewProps {
  bundle: DeskbotBundle;
}

const FLASH_TOTAL_BYTES = 16 * 1024 * 1024;
const PART_COLORS: Record<string, string> = {
  nvs: 'bg-[#82929f]',
  phy_init: 'bg-[#9aa8b5]',
  factory: 'bg-[#58d6b0]',
  model: 'bg-[#8ab7ff]',
  storage: 'bg-[#e5b96f]',
};

export function AuditView({ bundle }: AuditViewProps) {
  const findings = useMemo(() => buildPatchAudit(bundle.files), [bundle.files]);
  const partitions = useMemo(() => {
    const csv = bundle.files.find((f) => f.path.endsWith('partitions.csv'))?.content ?? '';
    return parsePartitionsCsv(csv);
  }, [bundle.files]);

  const usedBytes = partitions.reduce((sum, p) => sum + p.sizeBytes, 0);
  const freeBytes = Math.max(0, FLASH_TOTAL_BYTES - usedBytes);
  const freeMb = (freeBytes / (1024 * 1024)).toFixed(2);

  const passCount = findings.filter((f) => f.severity === 'pass').length;
  const warnCount = findings.filter((f) => f.severity === 'warn').length;
  const infoCount = findings.filter((f) => f.severity === 'info').length;

  return (
    <div className="flex flex-col gap-6">
      <div className="flex flex-wrap items-end justify-between gap-4">
        <div>
          <h1 className="text-xl font-semibold text-[#f1f5f7] tracking-tight">Audit static pachet &amp; partiții Flash</h1>
          <p className="text-sm text-[#9aa8b5] mt-1">
            Verificări automate rulate direct pe cele {bundle.totalFiles} de fișiere din <span className="font-mono text-xs text-[#c7d2dc]">deskbot_patch.json</span>.
          </p>
        </div>
        <div className="flex items-center gap-3 text-xs tabular-nums">
          <span className="text-[#58d6b0]">{passCount} ok</span>
          <span aria-hidden="true" className="text-[#354654]">·</span>
          <span className="text-[#e5b96f]">{warnCount} atenționări</span>
          <span aria-hidden="true" className="text-[#354654]">·</span>
          <span className="text-[#9aa8b5]">{infoCount} note</span>
        </div>
      </div>

      {/* 16MB Flash Partition Visualizer */}
      <section className="bg-[#111820] border border-[#263441] rounded-2xl p-6">
        <div className="flex flex-wrap items-center justify-between gap-2 mb-4">
          <div className="flex items-center gap-2">
            <HardDrive className="w-4 h-4 text-[#58d6b0]" aria-hidden="true" />
            <h2 className="text-sm font-semibold text-[#f1f5f7]">Hartă Flash 16 MB (partitions.csv)</h2>
          </div>
          <span className="text-xs font-mono text-[#9aa8b5] tabular-nums">
            {(usedBytes / (1024 * 1024)).toFixed(2)} MB alocat · {freeMb} MB liber
          </span>
        </div>

        <div className="w-full h-8 rounded-lg overflow-hidden bg-[#0b1016] border border-[#263441] flex">
          {partitions.map((p) => {
            const pct = (p.sizeBytes / FLASH_TOTAL_BYTES) * 100;
            if (pct < 0.4) return null;
            return (
              <div
                key={p.name}
                style={{ width: `${pct}%` }}
                className={`${PART_COLORS[p.name] ?? 'bg-[#58d6b0]'} h-full border-r border-[#0b1016] flex items-center justify-center overflow-hidden`}
                title={`${p.name}: ${p.sizeLabel} @ ${p.offsetHex}`}
              >
                {pct >= 12 ? (
                  <span className="text-[11px] font-mono font-semibold text-[#06251d] truncate px-1">
                    {p.name} ({p.sizeLabel})
                  </span>
                ) : pct >= 5 ? (
                  <span className="text-[10px] font-mono font-semibold text-[#06251d] truncate px-0.5">
                    {p.sizeLabel.replace(' ', '')}
                  </span>
                ) : null}
              </div>
            );
          })}
          <div className="flex-1 flex items-center justify-center text-[11px] font-mono text-[#82929f]">
            Liber ({freeMb} MB)
          </div>
        </div>

        <div className="mt-3 flex flex-wrap items-center gap-x-4 gap-y-1 text-[11px] text-[#9aa8b5]">
          {partitions.map((p) => (
            <span key={p.name} className="inline-flex items-center gap-1.5 font-mono tabular-nums">
              <span className={`w-2.5 h-2.5 rounded-sm ${PART_COLORS[p.name] ?? 'bg-[#58d6b0]'}`} aria-hidden="true" />
              <span className="text-[#d7e0e7]">{p.name}</span>
              <span>{p.sizeLabel}</span>
            </span>
          ))}
        </div>

        <div className="mt-4 overflow-x-auto">
          <table className="w-full text-left border-collapse text-xs">
            <thead>
              <tr className="border-b border-[#263441] text-[#9aa8b5]">
                <th className="py-2 pr-4 font-medium">Partiție</th>
                <th className="py-2 pr-4 font-medium">Tip</th>
                <th className="py-2 pr-4 font-medium">SubTip</th>
                <th className="py-2 pr-4 font-medium font-mono">Offset</th>
                <th className="py-2 text-right font-medium">Dimensiune</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-[#263441] font-mono tabular-nums">
              {partitions.map((p) => (
                <tr key={p.name}>
                  <td className="py-2 pr-4 text-[#f1f5f7] font-medium">{p.name}</td>
                  <td className="py-2 pr-4 text-[#9aa8b5]">{p.type}</td>
                  <td className="py-2 pr-4 text-[#9aa8b5]">{p.subType}</td>
                  <td className="py-2 pr-4 text-[#58d6b0]">{p.offsetHex}</td>
                  <td className="py-2 text-right text-[#f1f5f7]">{p.sizeLabel}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </section>

      {/* Audit Findings */}
      <section className="bg-[#111820] border border-[#263441] rounded-2xl divide-y divide-[#263441]">
        {findings.map((item) => {
          const Icon =
            item.severity === 'pass'
              ? CheckCircle2
              : item.severity === 'warn'
                ? AlertTriangle
                : Info;
          const colorCls =
            item.severity === 'pass'
              ? 'text-[#58d6b0]'
              : item.severity === 'warn'
                ? 'text-[#e5b96f]'
                : 'text-[#9aa8b5]';

          return (
            <div key={item.id} className="p-5 flex items-start gap-3.5">
              <Icon className={`w-5 h-5 shrink-0 mt-0.5 ${colorCls}`} aria-hidden="true" />
              <div className="min-w-0 flex-1">
                <div className="flex flex-wrap items-baseline justify-between gap-2">
                  <h3 className="text-sm font-semibold text-[#f1f5f7]">{item.title}</h3>
                  <span className="text-xs font-mono text-[#82929f]">{item.file}</span>
                </div>
                <p className="text-sm text-[#c7d2dc] mt-1 leading-relaxed">{item.detail}</p>
                {item.action && (
                  <p className="text-xs text-[#58d6b0] mt-2 leading-relaxed">Recomandare: {item.action}</p>
                )}
              </div>
            </div>
          );
        })}
      </section>
    </div>
  );
}
