import { useMemo } from 'react';
import { CheckCircle2, AlertTriangle, Info, HardDrive } from 'lucide-react';
import type { DeskbotBundle } from '../types';
import { buildPatchAudit, parsePartitionsCsv } from '../utils/deskbotLogic';

interface AuditViewProps {
  bundle: DeskbotBundle;
}

const FLASH_TOTAL_BYTES = 16 * 1024 * 1024;
const PART_COLORS: Record<string, string> = {
  nvs: 'bg-[#6b7b8c]',
  phy_init: 'bg-[#94a0ad]',
  factory: 'bg-[#4cc2a1]',
  model: 'bg-[#3b82f6]',
  storage: 'bg-[#d99b38]',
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
          <h1 className="text-xl font-semibold text-[#eceff3] tracking-tight">Audit static pachet &amp; partiții Flash</h1>
          <p className="text-sm text-[#94a0ad] mt-1">
            Verificări automate rulate direct pe cele {bundle.totalFiles} de fișiere din <span className="font-mono text-xs text-[#c5ced8]">deskbot_patch.json</span>.
          </p>
        </div>
        <div className="flex items-center gap-3 text-xs tabular-nums">
          <span className="text-[#4cc2a1]">{passCount} ok</span>
          <span aria-hidden="true" className="text-[#3c4652]">·</span>
          <span className="text-[#d99b38]">{warnCount} atenționări</span>
          <span aria-hidden="true" className="text-[#3c4652]">·</span>
          <span className="text-[#94a0ad]">{infoCount} note</span>
        </div>
      </div>

      {/* 16MB Flash Partition Visualizer */}
      <section className="bg-[#15191e] border border-[#262c33] rounded-2xl p-6">
        <div className="flex flex-wrap items-center justify-between gap-2 mb-4">
          <div className="flex items-center gap-2">
            <HardDrive className="w-4 h-4 text-[#4cc2a1]" aria-hidden="true" />
            <h2 className="text-sm font-semibold text-[#eceff3]">Hartă Flash 16 MB (partitions.csv)</h2>
          </div>
          <span className="text-xs font-mono text-[#94a0ad] tabular-nums">
            {(usedBytes / (1024 * 1024)).toFixed(2)} MB alocat · {freeMb} MB liber
          </span>
        </div>

        <div className="w-full h-8 rounded-lg overflow-hidden bg-[#0e1114] border border-[#262c33] flex">
          {partitions.map((p) => {
            const pct = (p.sizeBytes / FLASH_TOTAL_BYTES) * 100;
            if (pct < 0.4) return null;
            return (
              <div
                key={p.name}
                style={{ width: `${pct}%` }}
                className={`${PART_COLORS[p.name] ?? 'bg-[#4cc2a1]'} h-full border-r border-[#0e1114] flex items-center justify-center overflow-hidden`}
                title={`${p.name}: ${p.sizeLabel} @ ${p.offsetHex}`}
              >
                {pct >= 12 ? (
                  <span className="text-[11px] font-mono font-semibold text-[#06201a] truncate px-1">
                    {p.name} ({p.sizeLabel})
                  </span>
                ) : pct >= 5 ? (
                  <span className="text-[10px] font-mono font-semibold text-[#06201a] truncate px-0.5">
                    {p.sizeLabel.replace(' ', '')}
                  </span>
                ) : null}
              </div>
            );
          })}
          <div className="flex-1 flex items-center justify-center text-[11px] font-mono text-[#7c8794]">
            Liber ({freeMb} MB)
          </div>
        </div>

        <div className="mt-3 flex flex-wrap items-center gap-x-4 gap-y-1 text-[11px] text-[#94a0ad]">
          {partitions.map((p) => (
            <span key={p.name} className="inline-flex items-center gap-1.5 font-mono tabular-nums">
              <span className={`w-2.5 h-2.5 rounded-sm ${PART_COLORS[p.name] ?? 'bg-[#4cc2a1]'}`} aria-hidden="true" />
              <span className="text-[#dce2ea]">{p.name}</span>
              <span>{p.sizeLabel}</span>
            </span>
          ))}
        </div>

        <div className="mt-4 overflow-x-auto">
          <table className="w-full text-left border-collapse text-xs">
            <thead>
              <tr className="border-b border-[#262c33] text-[#94a0ad]">
                <th className="py-2 pr-4 font-medium">Partiție</th>
                <th className="py-2 pr-4 font-medium">Tip</th>
                <th className="py-2 pr-4 font-medium">SubTip</th>
                <th className="py-2 pr-4 font-medium font-mono">Offset</th>
                <th className="py-2 text-right font-medium">Dimensiune</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-[#20262d] font-mono tabular-nums">
              {partitions.map((p) => (
                <tr key={p.name}>
                  <td className="py-2 pr-4 text-[#eceff3] font-medium">{p.name}</td>
                  <td className="py-2 pr-4 text-[#94a0ad]">{p.type}</td>
                  <td className="py-2 pr-4 text-[#94a0ad]">{p.subType}</td>
                  <td className="py-2 pr-4 text-[#4cc2a1]">{p.offsetHex}</td>
                  <td className="py-2 text-right text-[#eceff3]">{p.sizeLabel}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </section>

      {/* Audit Findings */}
      <section className="bg-[#15191e] border border-[#262c33] rounded-2xl divide-y divide-[#262c33]">
        {findings.map((item) => {
          const Icon =
            item.severity === 'pass'
              ? CheckCircle2
              : item.severity === 'warn'
                ? AlertTriangle
                : Info;
          const colorCls =
            item.severity === 'pass'
              ? 'text-[#4cc2a1]'
              : item.severity === 'warn'
                ? 'text-[#d99b38]'
                : 'text-[#94a0ad]';

          return (
            <div key={item.id} className="p-5 flex items-start gap-3.5">
              <Icon className={`w-5 h-5 shrink-0 mt-0.5 ${colorCls}`} aria-hidden="true" />
              <div className="min-w-0 flex-1">
                <div className="flex flex-wrap items-baseline justify-between gap-2">
                  <h3 className="text-sm font-semibold text-[#eceff3]">{item.title}</h3>
                  <span className="text-xs font-mono text-[#7c8794]">{item.file}</span>
                </div>
                <p className="text-sm text-[#c5ced8] mt-1 leading-relaxed">{item.detail}</p>
                {item.action && (
                  <p className="text-xs text-[#4cc2a1] mt-2 leading-relaxed">Recomandare: {item.action}</p>
                )}
              </div>
            </div>
          );
        })}
      </section>
    </div>
  );
}
