import 'dotenv/config';
import express from 'express';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import JSZip from 'jszip';
import { GoogleGenAI } from '@google/genai';
// Single source of truth for mood-tag parsing (shared with the frontend tests).
import { parseMoodReply } from './src/utils/deskbotLogic.ts';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const PATCH_PATH = path.join(__dirname, 'data', 'deskbot_patch.json');

interface DeskbotPatch {
  status: string;
  licenta: string;
  rezumat_ro: string;
  pasi_aplicare: string[];
  cum_compilezi_si_flashezi: {
    github_actions: string;
    scriere_pe_placa: string;
    local_esp_idf: string;
  };
  files: Record<string, string>;
}

let cachedPatch: DeskbotPatch | null = null;
let cachedMtime = 0;
let patchRevision = 0;
function getPatch(): DeskbotPatch {
  const stat = fs.statSync(PATCH_PATH);
  if (!cachedPatch || stat.mtimeMs !== cachedMtime) {
    const raw = fs.readFileSync(PATCH_PATH, 'utf8');
    cachedPatch = JSON.parse(raw) as DeskbotPatch;
    cachedMtime = stat.mtimeMs;
    patchRevision++;
  }
  return cachedPatch;
}

let bundleCache: { revision: number; payload: unknown } | null = null;
let zipCache: { revision: number; buffer: Buffer } | null = null;
let zipPending: { revision: number; promise: Promise<Buffer> } | null = null;

function getBundlePayload(patch: DeskbotPatch) {
  if (!bundleCache || bundleCache.revision !== patchRevision) {
    const entries = Object.entries(patch.files).map(([filePath, content]) => {
      const meta = classifyFile(filePath);
      return {
        path: filePath,
        name: path.basename(filePath),
        category: meta.category,
        language: meta.language,
        bytes: Buffer.byteLength(content, 'utf8'),
        lines: content.split('\n').length,
        content,
      };
    });
    bundleCache = {
      revision: patchRevision,
      payload: {
        status: patch.status,
        licenta: patch.licenta,
        rezumat_ro: patch.rezumat_ro,
        pasi_aplicare: patch.pasi_aplicare,
        cum_compilezi_si_flashezi: patch.cum_compilezi_si_flashezi,
        totalFiles: entries.length,
        totalBytes: entries.reduce((sum, e) => sum + e.bytes, 0),
        files: entries,
      },
    };
  }
  return bundleCache.payload;
}

async function getExportZip(patch: DeskbotPatch): Promise<Buffer> {
  if (zipCache?.revision === patchRevision) return zipCache.buffer;
  if (zipPending?.revision === patchRevision) return zipPending.promise;
  const revision = patchRevision;
  const promise = (async () => {
    const zip = new JSZip();
    for (const [filePath, content] of Object.entries(patch.files)) {
      zip.file(filePath, content, { compression: 'DEFLATE' });
    }
    return zip.generateAsync({
      type: 'nodebuffer',
      compression: 'DEFLATE',
      compressionOptions: { level: 6 },
      platform: 'DOS',
    });
  })();
  zipPending = { revision, promise };
  try {
    const buffer = await promise;
    if (patchRevision === revision) zipCache = { revision, buffer };
    return buffer;
  } finally {
    if (zipPending?.promise === promise) zipPending = null;
  }
}

const SYSTEM_PROMPT =
  'Esti un robot mic de birou, prietenos (Deskbot pe ESP32-S3). Raspunde in romana, in maximum doua propozitii scurte, ' +
  'fara emoji si fara liste. Incepe raspunsul cu una din etichetele [happy] [neutral] [think] [sad].';

function getGeminiClient(): GoogleGenAI {
  const apiKey = process.env.GEMINI_API_KEY;
  if (!apiKey) {
    throw new Error('Cheia GEMINI_API_KEY lipsește din mediul serverului.');
  }
  return new GoogleGenAI({
    apiKey,
    httpOptions: { headers: { 'User-Agent': 'aistudio-build' } },
  });
}


function formatGeminiError(err: unknown): { status: number; message: string } {
  const msg = err instanceof Error ? err.message : String(err);
  if (msg.includes('GEMINI_API_KEY')) {
    return { status: 503, message: 'Serviciul AI nu are o cheie configurată pe server.' };
  }
  if (msg.includes('429') || msg.includes('RESOURCE_EXHAUSTED')) {
    return { status: 429, message: 'Limita API a fost atinsă temporar. Încearcă din nou mai târziu.' };
  }
  if (msg.includes('401') || msg.includes('403') || msg.includes('PERMISSION_DENIED') || msg.includes('API_KEY_INVALID')) {
    return { status: 403, message: 'Cheia API a serverului nu este validă sau nu are permisiuni.' };
  }
  if (msg.includes('timed out')) {
    return { status: 504, message: 'Serviciul AI a depășit timpul de răspuns; încearcă din nou.' };
  }
  // Never echo upstream error text to callers (it can carry key/quota details);
  // keep it in the server log for debugging instead.
  console.error('[deskbot-ai]', msg);
  return { status: 502, message: 'Eroare comunicare AI; încearcă din nou mai târziu.' };
}

async function withTimeout<T>(operation: Promise<T>, timeoutMs: number): Promise<T> {
  let timer: ReturnType<typeof setTimeout> | undefined;
  try {
    return await Promise.race([
      operation,
      new Promise<never>((_, reject) => {
        timer = setTimeout(() => reject(new Error('AI request timed out')), timeoutMs);
      }),
    ]);
  } finally {
    if (timer) clearTimeout(timer);
  }
}

function classifyFile(filePath: string): { category: string; language: string } {
  const ext = path.extname(filePath).toLowerCase();
  if (filePath.startsWith('firmware/idf/main/')) {
    const lang =
      ext === '.c' || ext === '.h'
        ? 'c'
        : ext === '.cpp'
          ? 'cpp'
          : ext === '.html'
            ? 'html'
            : ext === '.yml'
              ? 'yaml'
              : 'cmake';
    return { category: 'ESP-IDF Main', language: lang };
  }
  if (filePath.startsWith('firmware/idf/')) {
    const lang = ext === '.csv' ? 'csv' : ext === '.ini' ? 'ini' : ext === '.defaults' ? 'ini' : 'cmake';
    return { category: 'Configurare Build', language: lang };
  }
  if (ext === '.yml' || ext === '.yaml') {
    return { category: 'CI/CD & Licență', language: 'yaml' };
  }
  if (ext === '.sh') {
    return { category: 'CI/CD & Licență', language: 'bash' };
  }
  if (ext === '.csv') {
    return { category: 'Configurare Build', language: 'csv' };
  }
  if (ext === '.defaults') {
    return { category: 'Configurare Build', language: 'ini' };
  }
  if (ext === '.md') {
    return { category: 'CI/CD & Licență', language: 'markdown' };
  }
  return { category: 'CI/CD & Licență', language: 'text' };
}

async function createServer() {
  const app = express();
  app.use(express.json({ limit: '8mb' }));

  // Baseline hardening for the Studio (it serves the bundle JSON/ZIP and proxies AI).
  app.use((_req, res, next) => {
    res.setHeader('X-Content-Type-Options', 'nosniff');
    res.setHeader('Referrer-Policy', 'no-referrer');
    next();
  });

  // Simple per-IP sliding-window limiter for the AI proxy endpoints: they spend
  // the server's GEMINI_API_KEY quota, so a runaway tab (or a LAN neighbour)
  // must not drain it. 20 requests/minute/IP is generous for a human demo.
  function rateLimit(windowMs: number, max: number) {
    const hits = new Map<string, number[]>();
    return (req: express.Request, res: express.Response, next: express.NextFunction) => {
      const now = Date.now();
      const ip = req.ip || 'unknown';
      const arr = (hits.get(ip) || []).filter((t) => now - t < windowMs);
      if (arr.length >= max) {
        res.status(429).json({ error: 'Prea multe cereri AI; încearcă peste un minut.' });
        return;
      }
      arr.push(now);
      hits.set(ip, arr);
      if (hits.size > 512) {
        for (const [k, v] of hits) if (v.every((t) => now - t >= windowMs)) hits.delete(k);
      }
      next();
    };
  }
  const aiLimiter = rateLimit(60_000, 20);

  app.get('/api/bundle', (_req, res) => {
    try {
      const patch = getPatch();
      res.json(getBundlePayload(patch));
    } catch (err) {
      res.status(500).json({ error: err instanceof Error ? err.message : 'Nu pot citi pachetul Deskbot.' });
    }
  });

  app.get('/api/export-zip', async (_req, res) => {
    try {
      const patch = getPatch();
      const buffer = await getExportZip(patch);
      res.setHeader('Content-Type', 'application/zip');
      res.setHeader('Content-Disposition', 'attachment; filename="deskbot-esp32s3-idf-patch.zip"');
      res.setHeader('Content-Length', String(buffer.length));
      res.setHeader('Cache-Control', 'no-store');
      res.setHeader('X-Content-Type-Options', 'nosniff');
      res.status(200).end(buffer);
    } catch (err) {
      res.status(500).json({ error: err instanceof Error ? err.message : 'Eroare generare ZIP.' });
    }
  });

  app.get('/api/export-json', (_req, res) => {
    try {
      const data = fs.readFileSync(PATCH_PATH);
      res.setHeader('Content-Type', 'application/json; charset=utf-8');
      res.setHeader('Content-Disposition', 'attachment; filename="deskbot_patch.json"');
      res.setHeader('Content-Length', String(data.length));
      res.setHeader('Cache-Control', 'no-store');
      res.setHeader('X-Content-Type-Options', 'nosniff');
      res.status(200).end(data);
    } catch (err) {
      res.status(500).json({ error: err instanceof Error ? err.message : 'Eroare descărcare JSON.' });
    }
  });

  app.get('/api/export-license', (_req, res) => {
    try {
      const patch = getPatch();
      const lic = patch.files['LICENSE'] ?? '';
      if (!lic) {
        res.status(404).json({ error: 'Fișierul LICENSE nu există în pachet.' });
        return;
      }
      const buf = Buffer.from(lic, 'utf8');
      res.setHeader('Content-Type', 'text/plain; charset=utf-8');
      res.setHeader('Content-Disposition', 'attachment; filename="LICENSE"');
      res.setHeader('Content-Length', String(buf.length));
      res.setHeader('Cache-Control', 'no-store');
      res.setHeader('X-Content-Type-Options', 'nosniff');
      res.status(200).end(buf);
    } catch (err) {
      res.status(500).json({ error: err instanceof Error ? err.message : 'Eroare descărcare LICENSE.' });
    }
  });

  app.get('/api/preview-html', (_req, res) => {
    try {
      const diskHtmlPath = path.join(__dirname, 'firmware', 'idf', 'main', 'index.html');
      const html = fs.existsSync(diskHtmlPath)
        ? fs.readFileSync(diskHtmlPath, 'utf8')
        : getPatch().files['firmware/idf/main/index.html'] ?? '';
      if (!html) {
        res.status(404).type('text/plain').send('Fișierul firmware/idf/main/index.html nu există.');
        return;
      }
      // Leave firmware/idf/main/index.html untouched on disk/bundle;
      // only skip the initial same-origin auto-connect in preview so DEMO mode loads cleanly without an OFFLINE error toast.
      const previewHtml = html.replace(
        'if(hosted||saved!==null)setTimeout(connect,350);',
        'if(saved!==null)setTimeout(connect,350);',
      );
      res.setHeader('Content-Type', 'text/html; charset=utf-8');
      res.setHeader('Cache-Control', 'no-store');
      res.status(200).send(previewHtml);
    } catch (err) {
      res.status(500).type('text/plain').send(err instanceof Error ? err.message : 'Eroare preview HTML.');
    }
  });

  app.post('/api/deskbot/chat', aiLimiter, async (req, res) => {
    const message = typeof req.body?.message === 'string' ? req.body.message.trim() : '';
    const historyRaw = Array.isArray(req.body?.history) ? req.body.history : [];
    if (!message) {
      res.status(400).json({ error: 'Mesajul este gol.' });
      return;
    }

    try {
      const ai = getGeminiClient();
      const inputBlocks: Array<{ type: 'user_input' | 'model_output'; content: Array<{ type: 'text'; text: string }> }> = [];
      for (const turn of historyRaw.slice(-6)) {
        if (turn && (turn.role === 'user' || turn.role === 'assistant') && typeof turn.text === 'string') {
          inputBlocks.push({
            type: turn.role === 'user' ? 'user_input' : 'model_output',
            content: [{ type: 'text', text: turn.text.slice(0, 300) }],
          });
        }
      }
      inputBlocks.push({
        type: 'user_input',
        content: [{ type: 'text', text: message.slice(0, 500) }],
      });

      const interaction = await withTimeout(ai.interactions.create({
        model: 'gemini-helium',
        system_instruction: SYSTEM_PROMPT,
        input: inputBlocks.length > 1 ? inputBlocks : message.slice(0, 500),
        generation_config: { thinking_level: 'minimal' },
        store: false,
      }), 30_000);

      const rawText = interaction.output_text ?? '';
      const parsed = parseMoodReply(rawText);
      res.json({
        mood: parsed.mood,
        text: parsed.text || 'Nu am primit text de la model.',
        model: 'gemini-helium',
      });
    } catch (err) {
      const f = formatGeminiError(err);
      res.status(f.status).json({ error: f.message });
    }
  });

  app.post('/api/deskbot/vision', aiLimiter, async (req, res) => {
    const imageBase64 = typeof req.body?.imageBase64 === 'string' ? req.body.imageBase64.trim() : '';
    const mimeType = typeof req.body?.mimeType === 'string' ? req.body.mimeType.trim() : 'image/jpeg';
    const mode = req.body?.mode === 'read' ? 'read' : 'see';

    if (!imageBase64) {
      res.status(400).json({ error: 'Lipsește imaginea pentru analiză.' });
      return;
    }

    const prompt =
      mode === 'read'
        ? 'Citeste exact textul din imagine si spune-l pe scurt. Daca nu e niciun text, spune asta. Incepe cu [happy] [neutral] [think] sau [sad].'
        : 'Descrie ce se vede in imagine in romana, in 1-2 propozitii scurte; daca e o piesa electronica, rezistor sau cip, zi ce este si citeste valoarea/inscriptiile. Incepe cu [happy] [neutral] [think] sau [sad].';

    try {
      const ai = getGeminiClient();
      const interaction = await withTimeout(ai.interactions.create({
        model: 'gemini-helium',
        system_instruction: SYSTEM_PROMPT,
        input: [
          {
            type: 'image',
            mime_type: mimeType.startsWith('image/') ? mimeType : 'image/jpeg',
            data: imageBase64,
          },
          {
            type: 'text',
            text: prompt,
          },
        ],
        generation_config: { thinking_level: 'low' },
        store: false,
      }), 60_000);

      const rawText = interaction.output_text ?? '';
      const parsed = parseMoodReply(rawText);
      res.json({
        mood: parsed.mood,
        text: parsed.text || 'Nu am reușit să descriu imaginea.',
        model: 'gemini-helium',
      });
    } catch (err) {
      const f = formatGeminiError(err);
      res.status(f.status).json({ error: f.message });
    }
  });

  const isProd = process.env.NODE_ENV === 'production';
  if (!isProd) {
    const { createServer: createViteServer } = await import('vite');
    const vite = await createViteServer({
      server: { middlewareMode: true },
      appType: 'spa',
    });
    app.use(vite.middlewares);
  } else {
    const distPath = path.join(__dirname, 'dist');
    app.use(express.static(distPath));
    app.get('*', (req, res) => {
      // Unknown API routes must never fall through to the SPA HTML: API
      // consumers would get a 200 + index.html for a missing endpoint.
      if (req.path.startsWith('/api/')) {
        res.status(404).json({ error: 'Endpoint API inexistent.' });
        return;
      }
      res.sendFile(path.join(distPath, 'index.html'));
    });
  }

  const port = Number(process.env.PORT || 3000);
  const host = process.env.HOST || '127.0.0.1';
  app.listen(port, host, () => {
    console.log(`Deskbot Studio server listening on http://${host}:${port}`);
  });
}

createServer().catch((err) => {
  console.error('Failed to start Deskbot Studio server:', err);
  process.exit(1);
});
