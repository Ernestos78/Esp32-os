import JSZip from 'jszip';
import type { DeskbotBundle } from '../types';

export function triggerBlobDownload(blob: Blob, filename: string): void {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  a.rel = 'noopener';
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  // Delay revoke so Chromium/Safari finish streaming the blob to disk
  window.setTimeout(() => URL.revokeObjectURL(url), 1500);
}

export async function ensureBundle(existing: DeskbotBundle | null): Promise<DeskbotBundle> {
  if (existing && Array.isArray(existing.files) && existing.files.length > 0) {
    return existing;
  }
  const res = await fetch('/api/bundle', { cache: 'no-store' });
  if (!res.ok) {
    throw new Error(`Nu pot încărca pachetul (HTTP ${res.status}).`);
  }
  const data = (await res.json()) as DeskbotBundle;
  if (!data || !Array.isArray(data.files) || data.files.length === 0) {
    throw new Error('Pachetul primit este gol.');
  }
  return data;
}

export async function buildZipBlobFromBundle(bundle: DeskbotBundle): Promise<Blob> {
  const zip = new JSZip();
  for (const file of bundle.files) {
    zip.file(file.path, file.content, { compression: 'DEFLATE' });
  }
  const bytes = await zip.generateAsync({
    type: 'uint8array',
    compression: 'DEFLATE',
    compressionOptions: { level: 6 },
    platform: 'DOS',
  });
  // Verify standard ZIP local file header signature ("PK\x03\x04")
  if (bytes.length < 100 || bytes[0] !== 0x50 || bytes[1] !== 0x4b || bytes[2] !== 0x03 || bytes[3] !== 0x04) {
    throw new Error('Arhiva ZIP generată nu are un antet valid.');
  }
  // Copy into a plain ArrayBuffer slice for strict DOM Blob typing
  const copy = new Uint8Array(bytes.byteLength);
  copy.set(bytes);
  return new Blob([copy.buffer], { type: 'application/zip' });
}

export async function downloadBundleZip(existing: DeskbotBundle | null): Promise<number> {
  const bundle = await ensureBundle(existing);
  const blob = await buildZipBlobFromBundle(bundle);
  triggerBlobDownload(blob, 'deskbot-esp32s3-idf-patch.zip');
  return blob.size;
}

export async function downloadPatchJson(existing: DeskbotBundle | null): Promise<number> {
  const bundle = await ensureBundle(existing);
  const filesMap: Record<string, string> = {};
  for (const f of bundle.files) {
    filesMap[f.path] = f.content;
  }
  const payload = {
    status: bundle.status,
    licenta: bundle.licenta,
    rezumat_ro: bundle.rezumat_ro,
    pasi_aplicare: bundle.pasi_aplicare,
    cum_compilezi_si_flashezi: bundle.cum_compilezi_si_flashezi,
    files: filesMap,
  };
  const json = JSON.stringify(payload, null, 2);
  const blob = new Blob([json], { type: 'application/json;charset=utf-8' });
  triggerBlobDownload(blob, 'deskbot_patch.json');
  return blob.size;
}

export async function downloadLicenseFile(existing: DeskbotBundle | null): Promise<number> {
  const bundle = await ensureBundle(existing);
  const lic = bundle.files.find((f) => f.path === 'LICENSE')?.content ?? '';
  if (!lic) {
    throw new Error('Fișierul LICENSE nu există în pachet.');
  }
  const blob = new Blob([lic], { type: 'text/plain;charset=utf-8' });
  triggerBlobDownload(blob, 'LICENSE');
  return blob.size;
}
