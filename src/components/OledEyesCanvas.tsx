import { useEffect, useRef } from 'react';
import type { DeskbotMood } from '../types';
import { wrapOledLines } from '../utils/deskbotLogic';

type Pose = [
  [number, number, number, number, number, number, number, number],
  [number, number, number, number, number, number, number, number],
  number,
  number,
  number,
  number,
];

const POSES: Record<DeskbotMood, Pose> = {
  neutral: [[26, 34, 10, 0, 0, 0, 0, 0], [26, 34, 10, 0, 0, 0, 0, 0], 10, 0.25, 0, 0],
  happy: [[28, 30, 13, 0, 0, 0.62, -2, 0], [28, 30, 13, 0, 0, 0.62, -2, 0], 24, 1, 0, 0],
  sad: [[24, 32, 10, 0.3, -0.9, 0, 3, 0], [24, 32, 10, 0.3, -0.9, 0, 3, 0], 16, -0.9, 0, 0],
  angry: [[30, 28, 5, 0.34, 1, 0, 1, 0], [30, 28, 5, 0.34, 1, 0, 1, 0], 22, -0.45, 0, 0],
  sleepy: [[28, 15, 7, 0.28, -0.2, 0, 4, 0], [28, 15, 7, 0.28, -0.2, 0, 4, 0], 9, 0, 0.55, 0],
  love: [[26, 26, 10, 0, 0, 0, 0, 1], [26, 26, 10, 0, 0, 0, 0, 1], 20, 0.9, 0, 0],
  surprised: [[30, 44, 15, 0, 0, 0, -2, 0], [30, 44, 15, 0, 0, 0, -2, 0], 12, 0, 1, 0],
  wink: [[28, 32, 12, 0, 0, 0.5, -1, 0], [28, 4, 2, 0, 0, 0, 0, 0], 22, 0.9, 0, 3],
  think: [[21, 26, 8, 0.18, 0.5, 0, 1, 0], [27, 36, 11, 0, 0, 0, -2, 0], 9, -0.1, 0, 12],
  cool: [[34, 14, 4, 0.14, 0.35, 0, 1, 0], [34, 14, 4, 0.14, 0.35, 0, 1, 0], 16, 0.65, 0, 4],
  dizzy: [[28, 28, 14, 0, 0, 0, -1, 0], [22, 22, 11, 0, 0, 0, 2, 0], 10, 0, 0.75, 0],
  shy: [[23, 28, 10, 0.08, -0.25, 0.38, 3, 0], [23, 28, 10, 0.08, -0.25, 0.38, 3, 0], 8, 0.35, 0, -2],
  excited: [[30, 38, 14, 0, 0, 0.48, -2, 0], [30, 38, 14, 0, 0, 0.48, -2, 0], 26, 1.15, 0, 0],
  party: [[28, 32, 12, 0, 0, 0.42, -1, 0], [28, 32, 12, 0, 0, 0.42, -1, 0], 22, 1, 0, 0],
  cyber: [[34, 11, 2, 0, 0, 0, 0, 0], [34, 11, 2, 0, 0, 0, 0, 0], 14, 0, 0, 0],
};

function flattenPose(mood: DeskbotMood): number[] {
  const p = POSES[mood] ?? POSES.neutral;
  return [...p[0], ...p[1], p[2], p[3], p[4], p[5]];
}

interface Particle {
  ty: number;
  x: number;
  y: number;
  vx: number;
  vy: number;
  l: number;
}

interface OledEyesCanvasProps {
  mood: DeskbotMood;
  subtitle: string;
  subtitleKey: number;
  trackCursor: boolean;
  mirror: boolean;
  pixelGrid: boolean;
  isSh1106: boolean;
  listening: boolean;
  onSubtitleDone?: () => void;
}

export function OledEyesCanvas({
  mood,
  subtitle,
  subtitleKey,
  trackCursor,
  mirror,
  pixelGrid,
  isSh1106,
  listening,
  onSubtitleDone,
}: OledEyesCanvasProps) {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const propsRef = useRef({ mood, trackCursor, mirror, isSh1106, listening, onSubtitleDone });
  propsRef.current = { mood, trackCursor, mirror, isSh1106, listening, onSubtitleDone };

  const pointerRef = useRef({ active: false, x: 0, y: 0 });
  const subRef = useRef<{ lines: string[]; page: number; startedAt: number; active: boolean }>({
    lines: [],
    page: 0,
    startedAt: 0,
    active: false,
  });

  useEffect(() => {
    const lines = wrapOledLines(subtitle, 21);
    if (lines.length > 0) {
      subRef.current = {
        lines,
        page: 0,
        startedAt: performance.now(),
        active: true,
      };
    } else {
      subRef.current.active = false;
    }
  }, [subtitle, subtitleKey]);

  useEffect(() => {
    const cv = canvasRef.current;
    if (!cv) return;
    const ctx = cv.getContext('2d');
    if (!ctx) return;

    const S = 4;
    const FG = '#e8f4ff';
    const ST = 8;
    const S_ = 8 / 33;
    const pw = (d: number) => Math.pow(d, S_);
    const dm_ = (a: number) => 1 - Math.pow(1 - a, S_);

    let m: DeskbotMood = propsRef.current.mood;
    const cur = flattenPose(m);
    const vel = cur.map(() => 0);

    let gx = 0;
    let gy = 0;
    let gX = 0;
    let gY = 0;
    let gvx = 0;
    let gvy = 0;
    let nextS = 1800;
    let nextB = 2600;
    let bl = 0;
    let blV = 1;
    let bT = 0;
    let sq = -1;
    let sqv = 0;
    let t = 0;
    let acc = 0;
    let last = 0;
    let pt: Particle[] = [];
    let emT = 0;
    let tear = 0;
    let dbl = 0;
    let emA = 0;
    let lg = 0;
    let yw = 0;
    let act = 0;
    let ywWait = 50000;
    let lastBl = -1e4;
    let trX = 0;
    let trT = 0;
    let drT = 0;
    let dX = 0;
    let dY = 0;

    const sp = (i: number, tg: number[], K: number, D: number) => {
      vel[i] = vel[i] * pw(D) + (tg[i] - cur[i]) * K * S_;
      cur[i] += vel[i] * S_;
    };

    const emit = () => {
      if (t - emT <= 120) return;
      const r = Math.random();
      let add: [number, number, number, number, number, number] | null = null;
      if (m === 'love' && r < 0.18) {
        add = [1, 64 + (Math.random() - 0.5) * 30, 24, (Math.random() - 0.5) * 0.4, -0.9, 28];
      } else if (m === 'sleepy' && r < 0.09) {
        add = [2, 103, 22, 0.35, -0.45, 38];
      } else if (m === 'sad' && t - tear > 3200) {
        tear = t;
        add = [3, 30, 43, 0, 0.2, 30];
      } else if (m === 'happy' && r < 0.07) {
        add = [4, (Math.random() < 0.5 ? 8 : 118) + Math.random() * 6, 8 + Math.random() * 14, 0, 0, 9];
      } else if (m === 'think' && t - tear > 2500) {
        tear = t;
        add = [5, 108, 14, 0, -0.05, 70];
      } else if (m === 'surprised' && t - tear > 1200) {
        tear = t;
        add = [6, 110, 12, 0, 0, 36];
      } else if ((m === 'excited' || m === 'party') && r < 0.24) {
        add = [4, 10 + Math.random() * 108, 12 + Math.random() * 34, (Math.random() - 0.5) * 0.3, -0.45, 16];
      } else if (m === 'dizzy' && r < 0.18) {
        add = [4, 22 + Math.random() * 84, 10 + Math.random() * 16, (Math.random() - 0.5) * 0.5, -0.25, 14];
      }
      if (add && pt.length < 8) {
        emT = t;
        pt.push({ ty: add[0], x: add[1], y: add[2], vx: add[3], vy: add[4], l: add[5] });
      }
    };

    const step = () => {
      const compact = subRef.current.active;
      const tg = flattenPose(m);

      if (compact) {
        for (const o of [0, 8]) {
          tg[o] *= 0.82;
          tg[o + 1] *= 0.72;
          tg[o + 6] -= 7;
        }
        tg[16] = 0; // hide mouth during subtitle pages
      }

      if (!compact && m === 'neutral' && yw <= 0 && t - act > ywWait) {
        yw = 1700;
        act = t;
        ywWait = 40000 + Math.random() * 30000;
      }
      if (yw > 0) {
        let a = Math.sin((1 - yw / 1700) * Math.PI);
        a = a * a * (3 - 2 * a);
        for (const o of [0, 8]) {
          tg[o + 3] += 0.32 * a;
          tg[o + 1] *= 1 - 0.22 * a;
          tg[o + 6] += 2 * a;
        }
        tg[16] = 12 + 2 * a;
        tg[17] = 0;
        tg[18] = 0.25 + 0.75 * a;
        yw -= ST;
        if (yw <= 0) {
          yw = 0;
          bl = 1;
          bT = 0;
          lastBl = t;
        }
      }

      if (lg > 0) lg -= S_;
      for (let i = 0; i < tg.length; i++) sp(i, tg, 0.26, 0.62);
      sqv = sqv * pw(0.7) + (0 - sq) * 0.35 * S_;
      sq += sqv * S_;

      if (propsRef.current.trackCursor && pointerRef.current.active) {
        gx = pointerRef.current.x * (propsRef.current.mirror ? -1 : 1);
        gy = pointerRef.current.y;
      } else if (t >= nextS) {
        nextS = t + 1200 + Math.random() * 3200;
        const ngx = Math.random() < 0.3 ? 0 : (Math.random() * 2 - 1) * 0.8;
        const ngy = (Math.random() * 2 - 1) * 0.35;
        if (Math.abs(ngx - gx) + Math.abs(ngy - gy) > 0.9 && t - lastBl > 700) {
          bl = 1;
          bT = 0;
          lastBl = t;
        }
        gx = ngx;
        gy = ngy;
      }

      let tx = gx;
      let ty = gy;
      if (m === 'think' && !(propsRef.current.trackCursor && pointerRef.current.active)) {
        tx = 0.75;
        ty = -0.7;
      } else if (m === 'dizzy') {
        tx = Math.cos(t * 0.009) * 0.85;
        ty = Math.sin(t * 0.009) * 0.75;
      } else if (m === 'shy' && !(propsRef.current.trackCursor && pointerRef.current.active)) {
        tx = -0.55 + Math.sin(t * 0.003) * 0.15;
        ty = 0.55;
      } else if (m === 'party') {
        tx = Math.sin(t * 0.007) * 0.65;
        ty = Math.sin(t * 0.014) * 0.35;
      } else if (m === 'cyber') {
        tx = Math.sin(t * 0.0055) * 0.9;
        ty = 0;
      }
      if (t >= drT) {
        drT = t + 160;
        dX = (Math.random() - 0.5) * 0.05;
        dY = (Math.random() - 0.5) * 0.05;
      }
      tx += dX;
      ty += dY;
      gvx = gvx * pw(0.46) + (tx - gX) * 0.38 * S_;
      gX += gvx * S_;
      gvy = gvy * pw(0.5) + (ty - gY) * 0.3 * S_;
      gY += gvy * S_;

      if (m === 'angry' && t >= trT) {
        trT = t + 45;
        trX = Math.random() * 1.6 - 0.8;
      }
      if (t >= nextB) {
        bl = 1;
        bT = 0;
        lastBl = t;
        nextB = t + 2200 + Math.random() * 3800;
        if (!dbl && Math.random() < 0.18) {
          nextB = t + 260;
          dbl = 1;
        } else {
          dbl = 0;
        }
      }
      bT += ST;
      if (bT > (m === 'sleepy' ? 700 : 90)) bl = 0;
      let b = m === 'sleepy' && t % 6000 < 1500 ? 0.55 : bl;
      if (t < 1400) {
        let u = t < 350 ? 0 : (t - 350) / 1000;
        u = Math.min(1, u);
        u = u * u * (3 - 2 * u);
        let bo = 1 - u * 0.9;
        if (t > 900) bo = 0;
        if (bo > b) b = bo;
      }
      blV += (b - blV) * dm_(b > blV ? 0.75 : 0.5);
      emA += ST;
      if (emA >= 33) {
        emA = 0;
        emit();
      }
      pt.forEach((p) => {
        p.x += p.vx * S_;
        p.y += p.vy * S_;
        p.l -= S_;
        if (p.ty === 3) p.vy += 0.12 * S_;
      });
      pt = pt.filter((p) => p.l > 0);
    };

    const heart = (x: number, y: number, r: number) => {
      ctx.beginPath();
      ctx.moveTo(x, y + r + 2);
      ctx.bezierCurveTo(x - r * 1.9, y - r * 0.2, x - r * 0.9, y - r * 1.4, x, y - r * 0.35);
      ctx.bezierCurveTo(x + r * 0.9, y - r * 1.4, x + r * 1.9, y - r * 0.2, x, y + r + 2);
      ctx.fill();
    };

    const drawEye = (i: number, x: number, y: number, w: number, h: number, p: number[], full: number) => {
      const X = x - w / 2;
      const Y = y - h / 2;
      const R = Math.min(p[2] * (h < full ? h / full : 1), h / 2, w / 2);
      ctx.save();
      ctx.shadowColor = 'rgba(150,210,255,0.45)';
      ctx.shadowBlur = p[5] > 0.02 || p[3] > 0.02 ? 0 : 8 * S;
      ctx.fillStyle = FG;
      ctx.beginPath();
      ctx.roundRect(X, Y, w, h, Math.max(0, R));
      ctx.fill();
      ctx.restore();

      ctx.save();
      ctx.beginPath();
      ctx.roundRect(X, Y, w, h, Math.max(0, R));
      ctx.clip();
      ctx.fillStyle = '#000';
      const lid = p[3] * full;
      if (lid > 0.6 && h > 6) {
        const s = p[4] * 0.22 * w * 0.5;
        const inn = i ? -1 : 1;
        const aL = Math.max(0, lid + (inn === -1 ? s : -s));
        const aR = Math.max(0, lid + (inn === 1 ? s : -s));
        ctx.beginPath();
        ctx.moveTo(X - 2, Y - 2);
        ctx.lineTo(X + w + 2, Y - 2);
        ctx.lineTo(X + w + 2, Y + aR);
        ctx.lineTo(X - 2, Y + aL);
        ctx.fill();
      }
      if (p[5] > 0.02 && h > 6) {
        const Rr = w * 0.85;
        ctx.beginPath();
        ctx.arc(X + w / 2, Y + h + Rr - p[5] * h * 0.95, Rr, 0, Math.PI * 2);
        ctx.fill();
      }
      if (m === 'cool' && h > 6) {
        const sx = X + ((t * 0.03 + i * 16) % (w + 18)) - 9;
        ctx.strokeStyle = '#000';
        ctx.lineWidth = 3.2;
        ctx.beginPath();
        ctx.moveTo(sx - 5, Y + h + 2);
        ctx.lineTo(sx + 6, Y - 2);
        ctx.stroke();
      } else if (m === 'dizzy' && h > 10) {
        const ang = t * 0.011 + i * Math.PI;
        const rx = X + w / 2 + Math.cos(ang) * (w * 0.22);
        const ry = Y + h / 2 + Math.sin(ang) * (h * 0.22);
        ctx.beginPath();
        ctx.arc(rx, ry, 3.2, 0, Math.PI * 2);
        ctx.fill();
      } else if (m === 'cyber' && h > 4) {
        const scan = (Math.sin(t * 0.007) * 0.5 + 0.5) * (w - 8) + 4;
        ctx.fillStyle = '#000';
        ctx.fillRect(X, Y + h * 0.38, w, 2.2);
        ctx.fillStyle = FG;
        ctx.beginPath();
        ctx.arc(X + scan, Y + h / 2, 3.2, 0, Math.PI * 2);
        ctx.fill();
      } else if (h > 18 && p[3] < 0.2 && p[5] < 0.1 && m !== 'sleepy' && blV < 0.2) {
        const sx = X + w / 2 - gX * 3 - w / 4;
        const sy = Y + h / 4 - gY * 2;
        ctx.beginPath();
        ctx.roundRect(sx - 1, sy - 1, 5, 5, 2.2);
        ctx.fill();
        // Catchlight inside the pupil (was drawn black-on-black outside it).
        ctx.fillStyle = FG;
        ctx.fillRect(sx, sy, 2, 2);
        ctx.fillStyle = '#000';
      }
      ctx.restore();
    };

    const render = (nowTs: number) => {
      ctx.setTransform(S, 0, 0, S, 0, 0);
      ctx.fillStyle = '#000';
      ctx.fillRect(0, 0, 128, 64);

      const xShift = propsRef.current.isSh1106 ? 2 : 0;
      ctx.save();
      ctx.translate(xShift, 0);

      ctx.fillStyle = FG;
      ctx.strokeStyle = FG;
      const br = Math.sin(t * 0.0021);
      const ex = gX * 9 + Math.round(1.6 * Math.sin(t / 9000));
      const ey = gY * 5 + Math.round(Math.sin(t / 13000));
      const jx = m === 'angry' ? trX : 0;
      const jy =
        m === 'party'
          ? Math.abs(Math.sin(t * 0.014)) * -4.5
          : m === 'excited'
            ? Math.sin(t * 0.022) * 2.2
            : lg > 0
              ? (3 * Math.sin(t * 0.045) * lg) / 24
              : 0;

      for (let i = 0; i < 2; i++) {
        const p = cur.slice(i * 8, i * 8 + 8);
        const k = 1 - p[7];
        const w = p[0] * k * (1 + 0.04 * sq);
        let h = p[1] * (1 - 0.18 * sq) * k;
        h += br * 0.9 * (m === 'sleepy' ? 2.4 : 1);
        if (m === 'party') h *= 0.8 + 0.24 * Math.sin(t * 0.014 + i * 1.4);
        h *= 1 + 0.16 * gX * (i ? 1 : -1);
        h *= 1 - 0.1 * gY;
        const bh = Math.max(2, h * (1 - 0.93 * blV));
        const x = (i ? 90 : 38) + ex + jx;
        const y = 29 + p[6] + ey * 0.8 + jy + (m === 'party' ? Math.sin(t * 0.014 + i * 2) * 2.2 : 0);
        if (k > 0.04) drawEye(i, x, y, w, bh, p, h);
        if (m === 'shy') {
          ctx.strokeStyle = FG;
          ctx.lineWidth = 1.2;
          for (let b = -1; b <= 1; b++) {
            const bx = x + b * 4;
            const by = y + bh / 2 + 4;
            ctx.beginPath();
            ctx.moveTo(bx - 1.5, by + 2.5);
            ctx.lineTo(bx + 1.5, by);
            ctx.stroke();
          }
        }
        if (p[7] > 0.04) {
          ctx.fillStyle = FG;
          heart(x, y + 1, 6 + p[7] * (7 + 1.2 * sq + 1.2 * Math.sin(t * 0.011)));
        }
      }

      const mw = cur[16];
      const mc = cur[17];
      const mo = cur[18];
      const mdx = cur[19];
      const mx = 64 + mdx + ex * 0.5;
      const my = 54 + br * 0.6 + ey * 0.3;
      ctx.fillStyle = FG;
      ctx.lineWidth = 1.6;
      ctx.lineCap = 'round';
      if (mw > 2 && !subRef.current.active) {
        if (mo > 0.12) {
          const r = 2 + 3 * mo;
          ctx.beginPath();
          ctx.arc(mx, my + 1, r, 0, Math.PI * 2);
          ctx.lineWidth = 2;
          ctx.stroke();
        } else {
          ctx.beginPath();
          const h = mw / 2;
          ctx.moveTo(mx - h, my - mc);
          ctx.quadraticCurveTo(mx, my - mc + mc * 8, mx + h, my - mc);
          ctx.stroke();
        }
      }

      if (!subRef.current.active) {
        pt.forEach((p) => {
          ctx.fillStyle = FG;
          ctx.strokeStyle = FG;
          const { x, y } = p;
          if (p.ty === 1) {
            heart(x, y, p.l > 20 ? 3 : 2);
          } else if (p.ty === 2) {
            ctx.font = `bold ${p.l > 18 ? 9 : 7}px monospace`;
            ctx.fillText(p.l > 18 ? 'Z' : 'z', x, y + 7);
          } else if (p.ty === 3) {
            ctx.beginPath();
            ctx.ellipse(x, y + 2, 1.4, 2.2, 0, 0, Math.PI * 2);
            ctx.fill();
          } else if (p.ty === 4) {
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.moveTo(x - 3, y);
            ctx.lineTo(x + 3, y);
            ctx.moveTo(x, y - 3);
            ctx.lineTo(x, y + 3);
            ctx.stroke();
          } else {
            ctx.font = 'bold 14px monospace';
            ctx.fillText(p.ty === 5 ? '?' : '!', x, y + 12);
          }
        });
      }

      // Listening indicator ring in top-left corner matching ESP-IDF micListening
      if (propsRef.current.listening) {
        const pulse = 2 + Math.sin(nowTs * 0.012) * 1.1;
        ctx.fillStyle = '#4cc2a1';
        ctx.beginPath();
        ctx.arc(7, 7, pulse, 0, Math.PI * 2);
        ctx.fill();
      }

      // 21-column OLED subtitle paging matching main.cpp drawSubtitle()
      if (subRef.current.active) {
        const sub = subRef.current;
        if (nowTs - sub.startedAt > 4200) {
          sub.startedAt = nowTs;
          sub.page += 1;
          if (sub.page * 2 >= sub.lines.length) {
            sub.active = false;
            propsRef.current.onSubtitleDone?.();
          }
        }
        if (sub.active) {
          ctx.fillStyle = FG;
          ctx.font = 'bold 6.8px "JetBrains Mono", monospace';
          ctx.textBaseline = 'top';
          for (let l = 0; l < 2 && sub.page * 2 + l < sub.lines.length; l++) {
            const line = sub.lines[sub.page * 2 + l];
            const x = Math.max(0, (128 - line.length * 5.6) / 2);
            ctx.fillText(line, x, 46 + l * 9);
          }
          if ((sub.page + 1) * 2 < sub.lines.length) {
            ctx.fillRect(125, 61, 2, 2);
          }
        }
      }

      ctx.restore();
    };

    const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
    if (reducedMotion) {
      step();
      render(performance.now());
      return;
    }

    let raf = 0;
    const loop = (ts: number) => {
      if (document.hidden) {
        raf = 0;
        return;
      }
      if (!last) last = ts;
      acc += ts - last;
      last = ts;
      if (acc > 250) acc = 250;

      const dm = propsRef.current.mood;
      if (dm !== m) {
        m = dm;
        sq = -1;
        pt = [];
        tear = t;
        act = t;
        if (m === 'happy' || m === 'excited' || m === 'party') lg = 20;
      }

      while (acc >= ST) {
        acc -= ST;
        t += ST;
        step();
      }
      render(ts);
      raf = requestAnimationFrame(loop);
    };

    const onVis = () => {
      if (!document.hidden && !raf) {
        last = 0;
        raf = requestAnimationFrame(loop);
      }
    };
    document.addEventListener('visibilitychange', onVis);
    raf = requestAnimationFrame(loop);

    return () => {
      cancelAnimationFrame(raf);
      document.removeEventListener('visibilitychange', onVis);
    };
  }, []);

  const handlePointerMove = (e: React.PointerEvent<HTMLDivElement>) => {
    const rect = e.currentTarget.getBoundingClientRect();
    const nx = ((e.clientX - rect.left) / rect.width) * 2 - 1;
    const ny = ((e.clientY - rect.top) / rect.height) * 2 - 1;
    pointerRef.current = {
      active: true,
      x: Math.max(-1, Math.min(1, nx)),
      y: Math.max(-1, Math.min(1, ny)),
    };
  };

  const handlePointerLeave = () => {
    pointerRef.current.active = false;
  };

  return (
    <div
      className="relative w-full aspect-[2/1] bg-[#000000] rounded-xl border border-[#2a343d] overflow-hidden cursor-crosshair select-none"
      onPointerMove={handlePointerMove}
      onPointerLeave={handlePointerLeave}
      data-testid="oled-bezel"
    >
      <canvas
        ref={canvasRef}
        width={512}
        height={256}
        className="w-full h-full block"
        data-testid="oled-canvas"
        data-mood={mood}
        aria-label={`Ecran OLED Deskbot cu expresia ${mood}`}
      />
      {pixelGrid && <div className="pointer-events-none absolute inset-0 oled-grid-overlay" aria-hidden="true" />}
      <div
        className="pointer-events-none absolute top-2.5 right-3 text-[11px] font-mono text-[#94a0ad]/60 tabular-nums"
        aria-hidden="true"
      >
        128×64 {isSh1106 ? 'SH1106' : 'SSD1306'}
      </div>
    </div>
  );
}
