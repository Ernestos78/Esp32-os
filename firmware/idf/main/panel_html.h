#pragma once

static const char INDEX_HTML[] = R"DESKBOT_HTML(<!doctype html>
<html lang="ro">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b1016">
<meta name="color-scheme" content="dark">
<title>Deskbot · Consolă ESP32-S3</title>
<style>
:root{
--bg-0:#0a0a0c;--bg-1:#101014;--bg-2:#16161c;--bg-3:#1e1e25;--bg-4:#26262e;
--bd-1:#1c1c22;--bd-2:#262630;--bd-3:#34343f;
--tx-1:#ebebef;--tx-2:#9a9aa5;--tx-3:#6a6a75;--tx-4:#484852;
--ok:#8fb4ff;--ok-hi:#b3ccff;--ok-lo:#3aa87a;--ok-bg:rgba(143,180,255,.09);--ok-bd:rgba(143,180,255,.28);
--warn:#e0b567;--warn-bg:rgba(224,181,103,.09);--warn-bd:rgba(224,181,103,.28);
--err:#e85558;--err-bg:rgba(232,85,88,.11);--err-bd:rgba(232,85,88,.32);
--info:#5b9bd9;--info-bg:rgba(91,155,217,.09);--info-bd:rgba(91,155,217,.28);
--nav:56px;--rail:320px;--r-sm:4px;--r-md:6px;--r-lg:8px;
--font-sans:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"Helvetica Neue",Arial,sans-serif;
--font-mono:ui-monospace,SFMono-Regular,Menlo,Consolas,"Liberation Mono",monospace;
--ink:var(--bg-0);--ink2:var(--bg-1);--surf:var(--bg-1);--surf2:var(--bg-2);--surf3:var(--bg-3);
--line:var(--bd-1);--line2:var(--bd-2);--fg:var(--tx-1);--warm:var(--tx-1);--mut:var(--tx-2);--dim:var(--tx-3);
--acc:var(--ok);--acc2:var(--ok-hi);--teal:var(--ok);--cyan:var(--info);--lime:var(--ok);--amber:var(--warn);
--magenta:var(--err);--red:var(--err);--violet:var(--info);--sans:var(--font-sans);--mono:var(--font-mono)}
body[data-sec="vision"],body[data-sec="brain"],body[data-sec="pins"],body[data-sec="audit"]{--acc:var(--ok);--acc2:var(--ok-hi)}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{scroll-behavior:smooth}
body{margin:0;background:var(--bg-0);color:var(--tx-1);font:14px/1.5 var(--font-sans);-webkit-font-smoothing:antialiased;-moz-osx-font-smoothing:grayscale;letter-spacing:0;min-height:100vh;padding-bottom:env(safe-area-inset-bottom)}
::selection{background:var(--ok-bg);color:var(--tx-1)}
:where(a,button,input,select,textarea,[tabindex]):focus-visible{outline:2px solid var(--ok);outline-offset:2px}
.bg{position:fixed;inset:0;z-index:0;pointer-events:none;overflow:hidden}
.bg-mesh,.bg-scan,.bg-grain{display:none}
.bg-grid{position:absolute;inset:0;opacity:.05;background-image:linear-gradient(var(--bd-2) 1px,transparent 1px),linear-gradient(90deg,var(--bd-2) 1px,transparent 1px);background-size:64px 64px;-webkit-mask-image:radial-gradient(80% 60% at 50% 30%,#000 20%,transparent 85%);mask-image:radial-gradient(80% 60% at 50% 30%,#000 20%,transparent 85%)}
.bg-vig{position:absolute;inset:0;background:radial-gradient(120% 90% at 50% 0%,transparent 50%,rgba(0,0,0,.55) 100%)}
header{position:fixed;top:0;left:0;right:0;z-index:60;height:var(--nav);background:rgba(10,10,12,.85);backdrop-filter:blur(16px) saturate(1.2);-webkit-backdrop-filter:blur(16px) saturate(1.2);border-bottom:1px solid var(--bd-1)}
.nav{max-width:1400px;margin:0 auto;height:100%;padding:0 24px;display:flex;align-items:center;gap:24px}
.mark{display:flex;align-items:center;gap:10px;background:none;border:0;padding:0;cursor:pointer;color:var(--tx-1);font-family:inherit}
.mark svg{width:30px;height:20px}
.mark .eye{fill:var(--ok)}
.mark .lid{fill:#0a0a0c;transform-box:fill-box;transform-origin:center;transform:scaleY(0);animation:mkblink 5.6s infinite}
@keyframes mkblink{0%,90%,100%{transform:scaleY(0)}93%,97%{transform:scaleY(1)}}
@media (prefers-reduced-motion:reduce){.mark .lid{animation:none}}
.mark b{font-size:13px;font-weight:700;letter-spacing:.02em;line-height:1}
.mark i{display:block;font-style:normal;font-size:10px;letter-spacing:.14em;color:var(--tx-3);font-family:var(--font-mono);margin-top:3px;font-weight:500}
.links{display:flex;gap:2px;margin-left:8px}
.links a{padding:7px 12px;border-radius:var(--r-md);font-size:13px;font-weight:500;color:var(--tx-2);text-decoration:none;transition:color .15s,background .15s;white-space:nowrap}
.links a:hover{color:var(--tx-1);background:var(--bg-3)}.links a.on{color:var(--tx-1);background:var(--bg-3)}
.links a span{font-family:var(--font-mono);font-size:10px;opacity:.55;margin-right:6px}
.nav-r{margin-left:auto;display:flex;align-items:center;gap:8px}
.pill{display:inline-flex;align-items:center;gap:6px;padding:5px 10px;border-radius:var(--r-md);font:500 11px/1 var(--font-mono);letter-spacing:.03em;border:1px solid var(--bd-2);background:var(--bg-2);color:var(--tx-2);cursor:pointer;transition:border-color .15s}
.pill:hover{border-color:var(--bd-3)}
.pill i{width:6px;height:6px;border-radius:50%;background:currentColor}
.pill.live{color:var(--ok);border-color:var(--ok-bd);background:var(--ok-bg)}
.pill.demo{color:var(--warn);border-color:var(--warn-bd);background:var(--warn-bg)}
.pill.off{color:var(--err);border-color:var(--err-bd);background:var(--err-bg)}
.btn{font:500 12.5px/1 var(--font-sans);padding:9px 14px;border-radius:var(--r-md);border:1px solid var(--bd-2);background:var(--bg-2);color:var(--tx-1);cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:6px;transition:border-color .15s,background .15s;white-space:nowrap}
.btn:hover{border-color:var(--bd-3);background:var(--bg-3)}
.btn:disabled{opacity:.4;cursor:not-allowed}
.btn.pri{background:var(--ok);border-color:var(--ok);color:#0b1630;font-weight:600}
.btn.pri:hover{background:var(--ok-hi);border-color:var(--ok-hi)}
.btn.dan{border-color:var(--err-bd);color:var(--err);background:var(--err-bg)}
.btn.dan:hover{border-color:var(--err);background:rgba(232,85,88,.16)}
.btn.sm{padding:6px 10px;font-size:11.5px}
.btn.on{background:var(--ok-bg);border-color:var(--ok-bd);color:var(--ok)}
.burger{display:none}
.conn{position:fixed;top:calc(var(--nav) + 8px);right:16px;z-index:70;width:min(340px,calc(100vw - 32px));background:var(--bg-1);border:1px solid var(--bd-2);border-radius:var(--r-lg);padding:16px;box-shadow:0 24px 60px rgba(0,0,0,.7);display:none}
.conn.on{display:block}.conn h4{margin:0 0 4px;font-size:13px}.conn p{margin:0 0 12px;font-size:11.5px;color:var(--tx-2);line-height:1.5}
main{position:relative;z-index:10;max-width:1400px;margin:0 auto;padding:calc(var(--nav) + 24px) 24px 40px}
section{scroll-margin-top:calc(var(--nav) + 16px);margin-bottom:56px}
.sec-head{display:flex;align-items:flex-end;gap:12px;flex-wrap:wrap;margin-bottom:16px;padding-bottom:16px;border-bottom:1px solid var(--bd-1)}
.sec-idx{font:500 11px/1 var(--font-mono);letter-spacing:.08em;color:var(--tx-3);padding:4px 8px;border-radius:var(--r-sm);border:1px solid var(--bd-2)}
.sec-head h2{margin:0;font-size:clamp(20px,2.8vw,28px);font-weight:600;letter-spacing:-.02em;line-height:1.1}
.sec-head p{margin:4px 0 0;font-size:13px;color:var(--tx-2);max-width:60ch;line-height:1.5}
.sec-head .grow{flex:1}
.card{background:var(--bg-1);border:1px solid var(--bd-1);border-radius:var(--r-lg);padding:16px;min-width:0}
.ch{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap;margin-bottom:12px}
.ch h3{margin:0;font:500 11px/1 var(--font-mono);letter-spacing:.08em;text-transform:uppercase;color:var(--tx-3)}
.ch h3 b{color:var(--tx-1);font-weight:600}
.meta{font:11.5px/1.5 var(--font-mono);color:var(--tx-3)}
.mono{font-family:var(--font-mono)}.hl{color:var(--ok)}
.reveal{opacity:1;transform:none}
.console{display:grid;grid-template-columns:minmax(0,1fr) var(--rail);gap:16px;align-items:start}
.stage{display:flex;flex-direction:column;gap:14px;min-width:0}
.bezel-wrap{padding:12px;border-radius:var(--r-lg);background:var(--bg-2);border:1px solid var(--bd-2)}
.bezel-wrap::before{display:none}
.bezel{position:relative;width:100%;aspect-ratio:2/1;background:#000;border-radius:var(--r-md);overflow:hidden;cursor:crosshair;touch-action:none}
.bezel canvas{display:block;width:100%;height:100%}
.ov{position:absolute;inset:0;pointer-events:none}
.ov.grid{opacity:.20;background-image:linear-gradient(rgba(0,0,0,.5) 1px,transparent 1px),linear-gradient(90deg,rgba(0,0,0,.5) 1px,transparent 1px)}
.ov.scan{opacity:.35;background:repeating-linear-gradient(180deg,rgba(0,0,0,.28) 0 1px,transparent 1px 3px)}
.ov.glass{background:linear-gradient(128deg,rgba(255,255,255,.04),transparent 42%,rgba(0,0,0,.14));z-index:4}
.ov.hide{display:none}
.tag{position:absolute;z-index:5;font:500 9.5px/1 var(--font-mono);letter-spacing:.04em;color:rgba(190,220,230,.4);pointer-events:none}
.tag.tr{top:8px;right:10px}.tag.bl{bottom:8px;left:10px}.tag.br{bottom:8px;right:10px;color:var(--ok);opacity:.7}
.strip{display:flex;align-items:center;gap:12px;flex-wrap:wrap;margin-top:12px;padding-top:12px;border-top:1px solid var(--bd-1)}
.strip .txt{flex:1;min-width:180px;font-size:13px;color:var(--tx-1);min-height:20px;line-height:1.5}
.chips{display:flex;flex-wrap:wrap;gap:6px}
.moods{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:6px}
.mood{padding:9px 6px 7px;border-radius:var(--r-md);border:1px solid var(--bd-2);background:var(--bg-2);color:var(--tx-2);cursor:pointer;font:500 11.5px/1.2 var(--font-sans);text-align:center;transition:border-color .15s,background .15s,color .15s}
.mood em{display:block;font-style:normal;font:500 9px/1 var(--font-mono);letter-spacing:.06em;opacity:.6;margin-bottom:4px}
.mood:hover{color:var(--tx-1);border-color:var(--bd-3);background:var(--bg-3)}
.mood.on{color:#0b1630;background:var(--ok);border-color:var(--ok);font-weight:600}
.mood.on em{opacity:.7}
.compose{display:flex;gap:8px;flex-wrap:wrap}.compose input{flex:1;min-width:180px}
input,select,textarea{width:100%;font:13.5px/1.4 var(--font-sans);color:var(--tx-1);background:var(--bg-2);border:1px solid var(--bd-2);border-radius:var(--r-md);padding:9px 12px;transition:border-color .15s,background .15s}
input:focus,select:focus,textarea:focus{outline:none;border-color:var(--ok);background:var(--bg-3)}
input::placeholder{color:var(--tx-3)}
select{appearance:none;background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='10' height='10' viewBox='0 0 10 10'%3E%3Cpath d='M1 3L5 7L9 3' fill='none' stroke='%236a6a75' stroke-width='1.5'/%3E%3C/svg%3E");background-repeat:no-repeat;background-position:calc(100% - 12px) 50%;padding-right:32px}
label{display:block;font:500 10px/1 var(--font-mono);letter-spacing:.08em;text-transform:uppercase;color:var(--tx-3);margin-bottom:6px}
.rail{position:sticky;top:calc(var(--nav) + 16px);max-height:calc(100vh - var(--nav) - 32px);overflow-y:auto;display:flex;flex-direction:column;gap:12px;padding-right:4px}
.rail::-webkit-scrollbar{width:8px}.rail::-webkit-scrollbar-track{background:transparent}.rail::-webkit-scrollbar-thumb{background:var(--bd-2);border-radius:4px}.rail::-webkit-scrollbar-thumb:hover{background:var(--bd-3)}
.tool{display:flex;flex-direction:column;gap:4px;margin-bottom:10px}
.tool .lab{display:flex;justify-content:space-between;align-items:baseline;font:500 10px/1 var(--font-mono);letter-spacing:.06em;text-transform:uppercase;color:var(--tx-3)}
.tool .val{color:var(--tx-1);font-size:11px}
input[type=range]{-webkit-appearance:none;appearance:none;height:20px;padding:0;background:transparent;border:0;cursor:pointer}
input[type=range]:focus{outline:none}
input[type=range]::-webkit-slider-runnable-track{height:3px;border-radius:99px;background:var(--bd-2)}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:12px;height:12px;margin-top:-4.5px;border-radius:50%;background:var(--ok);border:0;transition:transform .12s}
input[type=range]::-webkit-slider-thumb:hover{transform:scale(1.15)}
input[type=range]::-moz-range-track{height:3px;border-radius:99px;background:var(--bd-2)}
input[type=range]::-moz-range-thumb{width:12px;height:12px;border-radius:50%;background:var(--ok);border:0}
.toggles{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.tg{display:flex;align-items:center;gap:8px;padding:8px 9px;border-radius:var(--r-md);border:1px solid var(--bd-2);background:var(--bg-2);cursor:pointer;font:500 11px/1.15 var(--font-sans);color:var(--tx-2);transition:border-color .15s,background .15s,color .15s;text-align:left}
.tg:hover{border-color:var(--bd-3);color:var(--tx-1)}
.tg s{flex:none;width:24px;height:14px;border-radius:99px;background:var(--bd-2);position:relative;text-decoration:none;transition:background .15s}
.tg s::after{content:"";position:absolute;top:2px;left:2px;width:10px;height:10px;border-radius:50%;background:var(--tx-3);transition:left .15s,background .15s}
.tg.on{color:var(--tx-1);border-color:var(--ok-bd);background:var(--ok-bg)}
.tg.on s{background:var(--ok-lo)}.tg.on s::after{left:12px;background:var(--ok)}
.swatches{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}
.sw{height:30px;border-radius:var(--r-md);border:1px solid var(--bd-2);cursor:pointer;position:relative;transition:border-color .15s}
.sw.on{border-color:var(--tx-1)}
.sw span{position:absolute;bottom:3px;left:0;right:0;text-align:center;font:500 8px/1 var(--font-mono);letter-spacing:.06em;color:rgba(0,0,0,.65)}
.tele{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px}
.hbar{display:grid;grid-template-columns:66px 1fr 66px;align-items:center;gap:8px;margin-top:9px;font:500 10.5px var(--font-mono);color:var(--tx-2)}
.hbar u{text-decoration:none;color:var(--tx-3);letter-spacing:.04em}
.hbar b{font-weight:600;color:var(--tx-1);text-align:right}
.hfill{height:6px;border-radius:3px;background:var(--bg-3);overflow:hidden}
.hfill i{display:block;height:100%;width:0;border-radius:3px;background:linear-gradient(90deg,var(--ok),var(--ok-hi));transition:width .45s cubic-bezier(.22,1,.36,1),background .3s}
.hfill i.warn{background:linear-gradient(90deg,var(--warn),var(--err))}
.hfill i.err{background:linear-gradient(90deg,var(--err),var(--err))}
.stacks{display:grid;grid-template-columns:repeat(5,1fr);gap:6px;margin-top:13px}
.stk{background:var(--bg-2);border:1px solid var(--bd-1);border-radius:var(--r-sm);padding:7px 3px;text-align:center}
.stk u{display:block;font:500 8.5px var(--font-mono);color:var(--tx-3);text-decoration:none;letter-spacing:.06em;text-transform:uppercase}
.stk b{display:block;font:600 11px var(--font-mono);color:var(--tx-1);margin-top:4px}
.stk.warn b{color:var(--warn)}.stk.err b{color:var(--err)}
.tl{background:var(--bg-1);border:1px solid var(--bd-1);border-radius:var(--r-md);padding:10px 12px;min-width:0}
.tl::after{display:none}
.tl u{display:block;text-decoration:none;font:500 9.5px/1 var(--font-mono);letter-spacing:.06em;text-transform:uppercase;color:var(--tx-3);margin-bottom:6px}
.tl b{display:block;font:600 14px/1.15 var(--font-mono);color:var(--tx-1);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.tl small{display:block;font:10px/1.3 var(--font-mono);color:var(--tx-3);margin-top:3px}
.spark{display:block;width:100%;height:20px;margin-top:4px}
.log{max-height:220px;overflow-y:auto;display:flex;flex-direction:column}
.log::-webkit-scrollbar{width:6px}.log::-webkit-scrollbar-track{background:transparent}.log::-webkit-scrollbar-thumb{background:var(--bd-2);border-radius:3px}
.li{display:grid;grid-template-columns:60px 58px 1fr;gap:10px;padding:7px 4px;border-bottom:1px solid var(--bd-1);font-size:12px;align-items:baseline}
.li:last-child{border-bottom:0}
.li time{font:10.5px/1.4 var(--font-mono);color:var(--tx-3)}
.li em{font:500 9px/1.4 var(--font-mono);letter-spacing:.05em;font-style:normal;color:var(--tx-3);text-transform:uppercase}
.li span{color:var(--tx-2);word-break:break-word}
.li.err em{color:var(--err)}.li.err span{color:var(--err);opacity:.85}
.vision{display:grid;grid-template-columns:minmax(0,1.4fr) minmax(0,1fr);gap:16px;align-items:start}
.cam{position:relative;width:100%;aspect-ratio:4/3;border-radius:var(--r-md);overflow:hidden;background:#000;border:1px solid var(--bd-2)}
.cam img,.cam canvas{position:absolute;inset:0;width:100%;height:100%;object-fit:contain}
.cam .ph{position:absolute;inset:0;display:grid;place-content:center;text-align:center;gap:8px;padding:20px;font:12px/1.6 var(--font-mono);color:var(--tx-3)}
.cam .hud{position:absolute;inset:0;pointer-events:none}
.cam .hud b{position:absolute;width:16px;height:16px;border:1.5px solid rgba(143,180,255,.7)}
.cam .hud b:nth-child(1){top:8px;left:8px;border-right:0;border-bottom:0}
.cam .hud b:nth-child(2){top:8px;right:8px;border-left:0;border-bottom:0}
.cam .hud b:nth-child(3){bottom:8px;left:8px;border-right:0;border-top:0}
.cam .hud b:nth-child(4){bottom:8px;right:8px;border-left:0;border-top:0}
.cam .rec{position:absolute;top:10px;left:30px;display:flex;align-items:center;gap:5px;font:500 9.5px/1 var(--font-mono);letter-spacing:.08em;color:var(--err)}
.cam .rec i{width:6px;height:6px;border-radius:50%;background:var(--err)}
.cam .stamp{position:absolute;bottom:10px;left:30px;font:10px/1 var(--font-mono);color:rgba(190,190,200,.5)}
.cam .badge{position:absolute;bottom:10px;right:30px;font:500 9.5px/1 var(--font-mono);letter-spacing:.06em;color:var(--ok)}
.modes{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.mode{padding:10px;border-radius:var(--r-md);border:1px solid var(--bd-2);background:var(--bg-2);cursor:pointer;text-align:left;color:var(--tx-2);transition:border-color .15s,background .15s}
.mode:hover{border-color:var(--bd-3)}
.mode b{display:block;font:600 12px/1.2 var(--font-sans);color:var(--tx-1);margin-bottom:3px}
.mode small{display:block;font:10px/1.4 var(--font-mono);color:var(--tx-3)}
.mode .bar{height:3px;border-radius:99px;background:var(--bd-2);margin-top:8px;overflow:hidden}
.mode .bar i{display:block;height:100%;border-radius:99px}
.mode.on{border-color:var(--ok-bd);background:var(--ok-bg)}.mode.on b{color:var(--ok)}
.heat{width:100%;aspect-ratio:16/12;border-radius:var(--r-md);border:1px solid var(--bd-2);background:#000;display:block}
.ramp{display:flex;height:5px;border-radius:99px;overflow:hidden;margin-top:8px}.ramp i{flex:1}
.brain{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:16px;align-items:start}
.seg{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:12px}
.chain{display:flex;align-items:center;gap:8px;flex-wrap:wrap;padding:12px;border-radius:var(--r-md);background:var(--bg-1);border:1px solid var(--bd-1)}
.node{flex:1;min-width:100px;padding:10px;border-radius:var(--r-md);border:1px solid var(--bd-2);background:var(--bg-2);text-align:center}
.node b{display:block;font:600 11.5px/1.2 var(--font-mono);letter-spacing:.04em;color:var(--tx-1)}
.node small{display:block;font:10px/1.4 var(--font-mono);color:var(--tx-3);margin-top:2px}
.node.ok{border-color:var(--ok-bd);background:var(--ok-bg)}.node.ok b{color:var(--ok)}
.node.no{opacity:.5}
.arrow{position:relative;width:30px;height:1px;background:var(--bd-2);flex:none}
.arrow::after{content:"";position:absolute;right:-1px;top:-3px;border-left:5px solid var(--bd-2);border-top:3.5px solid transparent;border-bottom:3.5px solid transparent}
.arrow i{display:none}
.kv{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.kvi{background:var(--bg-1);border:1px solid var(--bd-1);border-radius:var(--r-md);padding:9px 11px;min-width:0}
.kvi u{display:block;text-decoration:none;font:500 9.5px/1 var(--font-mono);letter-spacing:.06em;text-transform:uppercase;color:var(--tx-3);margin-bottom:5px}
.kvi b{display:block;font:600 12px/1.3 var(--font-mono);color:var(--tx-1);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.badge{display:inline-flex;align-items:center;gap:5px;padding:3px 8px;border-radius:var(--r-sm);font:500 9.5px/1 var(--font-mono);letter-spacing:.04em;border:1px solid}
.b-ok{color:var(--ok);border-color:var(--ok-bd);background:var(--ok-bg)}
.b-no{color:var(--err);border-color:var(--err-bd);background:var(--err-bg)}
.b-w{color:var(--warn);border-color:var(--warn-bd);background:var(--warn-bg)}
.b-i{color:var(--tx-2);border-color:var(--bd-2);background:var(--bg-2)}
.pins{display:grid;grid-template-columns:minmax(0,1.3fr) minmax(0,1fr);gap:16px;align-items:start}
.grid3{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px}
.grid2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.grid7{display:grid;grid-template-columns:repeat(7,minmax(0,1fr));gap:8px}
.alert{border-radius:var(--r-md);padding:10px 12px;border:1px solid;margin-bottom:12px;font-size:12px;line-height:1.5}
.alert.ok{border-color:var(--ok-bd);background:var(--ok-bg);color:var(--ok)}
.alert.warn{border-color:var(--warn-bd);background:var(--warn-bg);color:var(--warn)}
.alert.err{border-color:var(--err-bd);background:var(--err-bg);color:var(--err)}
.alert ul{margin:6px 0 0 16px;padding:0;display:flex;flex-direction:column;gap:2px}
.gpio{display:grid;grid-template-columns:repeat(8,minmax(0,1fr));gap:4px}
.gp{border-radius:var(--r-sm);border:1px solid var(--bd-2);background:var(--bg-2);padding:5px 2px;text-align:center;min-width:0}
.gp b{display:block;font:600 11px/1 var(--font-mono);color:var(--tx-2)}
.gp small{display:block;font:500 8.5px/1.2 var(--font-mono);color:var(--tx-3);margin-top:2px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.gp.use{border-color:var(--ok-bd);background:var(--ok-bg)}.gp.use b{color:var(--ok)}.gp.use small{color:var(--ok);opacity:.75}
.gp.rsv{border-color:rgba(72,72,82,.5);background:rgba(72,72,82,.15)}.gp.rsv b{color:var(--tx-4)}
.gp.err{border-color:var(--err-bd);background:var(--err-bg)}.gp.err b{color:var(--err)}
pre.jout{margin:0;padding:12px;border-radius:var(--r-md);background:var(--bg-0);border:1px solid var(--bd-1);font:11px/1.6 var(--font-mono);color:var(--tx-2);overflow:auto;max-height:240px}
pre.jout::-webkit-scrollbar{width:6px;height:6px}pre.jout::-webkit-scrollbar-thumb{background:var(--bd-2);border-radius:3px}
.audit{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:16px;align-items:start}
.gauge{display:flex;align-items:baseline;justify-content:space-between;margin-bottom:6px}
.gauge b{font:700 20px/1 var(--font-mono);letter-spacing:-.02em}
.bar{height:8px;border-radius:99px;background:var(--bg-2);border:1px solid var(--bd-1);overflow:hidden}
.bar i{display:block;height:100%;transition:width .4s cubic-bezier(.2,.7,.3,1)}
.flash{display:flex;height:30px;border-radius:var(--r-md);overflow:hidden;border:1px solid var(--bd-1);background:var(--bg-2)}
.flash i{display:flex;align-items:center;justify-content:center;font:500 9px/1 var(--font-mono);color:var(--bg-0);border-right:1px solid var(--bg-0);overflow:hidden;white-space:nowrap}
.legend{display:flex;flex-wrap:wrap;gap:10px;margin-top:10px;font:10px/1 var(--font-mono);color:var(--tx-2)}
.legend span{display:inline-flex;align-items:center;gap:5px}
.legend s{width:8px;height:8px;border-radius:2px;text-decoration:none}
table{width:100%;border-collapse:collapse;font:11px/1.5 var(--font-mono)}
th,td{padding:6px 8px;text-align:left;border-bottom:1px solid var(--bd-1)}
th{color:var(--tx-3);font-weight:500;font-size:9.5px;letter-spacing:.06em;text-transform:uppercase}
td.r,th.r{text-align:right}td{color:var(--tx-2)}
.diag{display:flex;flex-direction:column}
.di{display:flex;gap:10px;padding:10px 2px;border-bottom:1px solid var(--bd-1);align-items:flex-start}
.di:last-child{border-bottom:0}
.di .bdg{flex:none;margin-top:1px}
.di b{display:block;font-size:12px;margin-bottom:2px;color:var(--tx-1)}
.di p{margin:0;font:11px/1.55 var(--font-mono);color:var(--tx-2)}
.di code{color:var(--tx-3);font-size:10px}
.confirm{display:none;align-items:center;justify-content:space-between;gap:10px;flex-wrap:wrap;padding:10px 12px;border-radius:var(--r-md);border:1px solid var(--err-bd);background:var(--err-bg);font-size:12px;margin-top:10px}
.confirm.on{display:flex}
footer{position:relative;z-index:10;border-top:1px solid var(--bd-1);background:var(--bg-0)}
.fin{max-width:1400px;margin:0 auto;padding:24px 24px 40px;display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.4fr);gap:24px}
.eps{display:grid;grid-template-columns:repeat(auto-fill,minmax(170px,1fr));gap:6px}
.ep{padding:8px 10px;border-radius:var(--r-md);border:1px solid var(--bd-1);background:var(--bg-1);font:10px/1.45 var(--font-mono)}
.ep b{display:block;color:var(--ok);font-weight:500}.ep span{color:var(--tx-3)}
.keys{display:flex;flex-wrap:wrap;gap:6px;margin-top:10px;align-items:center}
kbd{font:500 10px/1 var(--font-mono);padding:4px 6px;border-radius:var(--r-sm);border:1px solid var(--bd-2);background:var(--bg-2);color:var(--tx-2)}
.toasts{position:fixed;right:16px;bottom:16px;z-index:90;display:flex;flex-direction:column;gap:8px;max-width:min(360px,88vw)}
.toast{display:flex;gap:10px;align-items:flex-start;padding:10px 12px;border-radius:var(--r-md);font-size:12px;background:var(--bg-2);border:1px solid var(--bd-2);border-left:2px solid var(--ok)}
.toast.err{border-left-color:var(--err)}.toast.warn{border-left-color:var(--warn)}
.toast b{display:block;font:500 9.5px/1 var(--font-mono);letter-spacing:.06em;text-transform:uppercase;color:var(--ok);margin-bottom:3px}
.toast.err b{color:var(--err)}.toast.warn b{color:var(--warn)}
@media(max-width:1180px){:root{--rail:300px}.tele{grid-template-columns:repeat(3,1fr)}.vision,.brain,.pins,.audit{grid-template-columns:1fr}.fin{grid-template-columns:1fr}}
@media(max-width:900px){.links{display:none}.burger{display:inline-flex}.console{grid-template-columns:1fr}.rail{position:static;max-height:none;overflow:visible}.moods{grid-template-columns:repeat(3,1fr)}.grid7{grid-template-columns:repeat(4,1fr)}.gpio{grid-template-columns:repeat(6,1fr)}.mobmenu{position:fixed;top:var(--nav);left:0;right:0;z-index:59;display:none;flex-direction:column;background:var(--bg-1);border-bottom:1px solid var(--bd-1);padding:8px 16px 12px}.mobmenu.on{display:flex}.mobmenu a{padding:12px 6px;color:var(--tx-2);text-decoration:none;font-weight:500;font-size:14px;border-bottom:1px solid var(--bd-1)}.mobmenu a.on{color:var(--tx-1)}}
@media(max-width:620px){main{padding-left:16px;padding-right:16px}.tele{grid-template-columns:repeat(2,1fr)}.grid3,.grid2{grid-template-columns:1fr 1fr}.grid7{grid-template-columns:repeat(3,1fr)}.moods{grid-template-columns:repeat(3,1fr)}.modes{grid-template-columns:1fr}.seg{grid-template-columns:1fr}.kv{grid-template-columns:1fr}.nav{gap:10px;padding:0 16px}.mark i{display:none}.li{grid-template-columns:52px 1fr;gap:6px}.li em{grid-column:2;font-size:8.5px}.li span{grid-column:2}}
@media(prefers-reduced-motion:reduce){*{animation-duration:.001s!important;transition-duration:.06s!important}html{scroll-behavior:auto}}
/* Studio Calm refresh — CSS only; all existing markup and scripts remain intact. */
:root{
  --bg-0:#0e1015;--bg-1:#151922;--bg-2:#1c202a;--bg-3:#252a36;--bg-4:#2f3543;
  --bd-1:#252a36;--bd-2:#2c3240;--bd-3:#3d4556;
  --tx-1:#eef1f7;--tx-2:#a7aebd;--tx-3:#7b8394;--tx-4:#525a6b;
  --ok:#8fb4ff;--ok-hi:#b3ccff;--ok-lo:#3f5a94;--ok-bg:rgba(143,180,255,.12);--ok-bd:rgba(143,180,255,.30);
  --warn:#e9c887;--warn-bg:rgba(224,181,103,.10);--warn-bd:rgba(224,181,103,.28);
  --err:#ff8884;--err-bg:rgba(232,85,88,.11);--err-bd:rgba(232,85,88,.32);
  --info:#9bc9ed;--info-bg:rgba(91,155,217,.10);--info-bd:rgba(91,155,217,.28);
  --nav:64px;--rail:340px;--r-sm:9px;--r-md:13px;--r-lg:19px;
  --ink:#0e1015;--ink2:#151922;--surf:#151922;--surf2:#1c202a;--surf3:#252a36;
  --line:#252a36;--line2:#2c3240;--fg:#eef1f7;--warm:#eef1f7;--mut:#a7aebd;--dim:#7b8394;
  --acc:#8fb4ff;--acc2:#b3ccff;--teal:#8fb4ff;--cyan:#9bc9ed;--lime:#b9ed9a;--amber:#e9c887;
  --magenta:#e6a0d7;--red:#ff8884;--violet:#b5b3f2;
}
html{scroll-padding-top:calc(var(--nav) + 16px);overflow-x:clip}
body{overflow-x:clip;background:radial-gradient(1100px 560px at 50% -180px,rgba(80,110,180,.14),transparent 68%),var(--bg-0);line-height:1.55}
.bg-grid{opacity:.035}
header{background:rgba(14,16,21,.9);border-bottom-color:rgba(143,180,255,.12);box-shadow:0 8px 28px rgba(0,0,0,.18)}
.nav{max-width:1320px;gap:20px;padding-inline:clamp(14px,3vw,30px)}
.mark{min-height:44px;gap:11px}
.mark svg{width:34px;height:24px}
.mark .eye{fill:var(--ok)}
.mark b{font-size:13px;letter-spacing:.10em}
.mark i{color:var(--tx-3);letter-spacing:.18em}
.links{gap:4px;margin-left:4px}
.links a{min-height:44px;display:inline-flex;align-items:center;padding:0 13px;border-radius:12px;font-size:12.5px}
.links a:hover,.links a.on{background:#17251f;color:var(--tx-1)}
.links a.on{box-shadow:inset 0 0 0 1px rgba(143,180,255,.11)}
.nav-r{gap:8px}
.pill{min-height:44px;padding:0 12px;border-radius:99px}
.btn{min-height:44px;padding:0 15px;border-radius:12px;font-size:13px;font-weight:600;transition:border-color .15s,background .15s,transform .15s,box-shadow .15s}
.btn.sm{min-height:44px;padding:0 12px;font-size:12px}
.btn.pri{background:var(--ok);border-color:var(--ok);color:#0b1630;box-shadow:0 4px 14px rgba(143,180,255,.12)}
.btn.pri:hover{background:var(--ok-hi);border-color:var(--ok-hi);transform:translateY(-1px)}
.btn.dan{color:var(--err)}
.burger{min-height:44px}
.conn{top:calc(var(--nav) + 10px);border-radius:18px;border-color:var(--bd-2);box-shadow:0 24px 70px rgba(0,0,0,.55)}
main{max-width:1320px;padding:calc(var(--nav) + 30px) clamp(14px,3vw,30px) 52px}
section{margin-bottom:48px;scroll-margin-top:calc(var(--nav) + 18px)}
.sec-head{align-items:center;gap:14px;margin-bottom:20px;padding-bottom:18px;border-bottom-color:var(--bd-1)}
.sec-idx{border-radius:9px;background:rgba(255,255,255,.025);border-color:var(--bd-2);padding:6px 9px}
.sec-head h2{font-size:clamp(22px,2.5vw,30px);letter-spacing:-.035em;font-weight:650}
.sec-head p{margin-top:7px;font-size:13px;color:var(--tx-2);max-width:65ch}
.card{background:linear-gradient(145deg,rgba(255,255,255,.018),transparent 45%),var(--bg-1);border:1px solid var(--bd-1);border-radius:var(--r-lg);padding:clamp(14px,2vw,20px);box-shadow:0 10px 28px rgba(0,0,0,.13)}
.ch{margin-bottom:14px;gap:10px}
.ch h3{font-size:10.5px;letter-spacing:.11em;color:var(--tx-3)}
.meta{color:var(--tx-3)}
.badge{border-radius:999px;padding:6px 10px}
.stage{gap:14px}
.console{gap:18px}
.rail{gap:14px}
.bezel-wrap{border-radius:16px;padding:12px;background:#151922;border-color:#26352e}
/* Keep the OLED canvas, 128×64 rendering, pixel colors, and overlays exactly as supplied. */
.strip{gap:10px}
.strip .txt{font-size:13px}
.chips{gap:8px}
.chips .btn{min-height:44px}
.moods{gap:8px}
.mood{min-height:46px;border-radius:12px;padding:10px 7px 8px;background:var(--bg-2);border-color:var(--bd-2);color:var(--tx-2);font-size:12px}
.mood em{font-size:9px;color:var(--tx-3)}
.mood.on{background:var(--ok);border-color:var(--ok);color:#0b1630;box-shadow:0 5px 14px rgba(143,180,255,.12)}
input,select,textarea{min-height:46px;border-radius:12px;padding:11px 13px;background:#121c18;border-color:var(--bd-2)}
input:focus,select:focus,textarea:focus{background:#17231e;border-color:var(--ok);box-shadow:0 0 0 3px rgba(143,180,255,.09)}
label{font-size:10px;letter-spacing:.10em;color:var(--tx-3)}
.compose{gap:9px}
.compose input{min-width:0;flex:1 1 190px}
.tool{margin-bottom:13px;gap:7px}
.tool .lab{font-size:10px}
input[type=range]{min-height:44px;height:44px}
input[type=range]:focus-visible{outline:2px solid var(--ok);outline-offset:3px;border-radius:99px}
input[type=range]::-webkit-slider-runnable-track{height:5px}
input[type=range]::-webkit-slider-thumb{width:18px;height:18px;margin-top:-6.5px}
input[type=range]::-moz-range-track{height:5px}
input[type=range]::-moz-range-thumb{width:18px;height:18px}
.toggles{gap:8px}
.tg{min-height:46px;padding:9px 11px;border-radius:12px;background:var(--bg-2);border-color:var(--bd-2);font-size:12px}
.tg s{width:28px;height:16px}
.tg s::after{width:12px;height:12px}
.tg.on s::after{left:14px}
.swatches{gap:8px}
.sw{height:44px;border-radius:11px}
.tele{gap:9px}
.tl{border-radius:14px;padding:12px 13px;background:#151922}
.tl b{font-size:14px}
.log{max-height:280px}
.li{padding:9px 4px;gap:9px}
.cam{border-radius:14px}
.modes{gap:9px}
.mode{min-height:82px;padding:12px;border-radius:13px}
.heat{border-radius:14px}
.chain{gap:10px;padding:14px;border-radius:14px}
.node{border-radius:12px;padding:12px}
.kvi{border-radius:12px;padding:11px 12px;background:#151922}
.gp{padding:7px 3px;border-radius:8px}
.alert{border-radius:13px;padding:12px 14px}
pre.jout{border-radius:13px;white-space:pre-wrap;overflow-wrap:anywhere;word-break:break-word}
.gauge b{letter-spacing:-.04em}
.bar{height:9px;border-radius:99px}
.flash{border-radius:11px}
table{table-layout:fixed;overflow-wrap:anywhere;word-break:break-word;font-size:10.5px}
th,td{padding:8px 7px}
.di{padding:12px 2px}
.confirm{border-radius:13px;padding:12px 14px}
footer{border-top-color:var(--bd-1);background:#08100e}
.fin{max-width:1320px;padding:28px clamp(14px,3vw,30px) 42px;gap:22px}
.ep{border-radius:11px;padding:10px 12px;background:#151922}
kbd{border-radius:7px;padding:6px 8px}
.toasts{right:14px;bottom:calc(14px + env(safe-area-inset-bottom));gap:9px}
.toast{border-radius:13px;padding:12px 14px;box-shadow:0 12px 32px rgba(0,0,0,.28)}
.mobmenu{backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px)}
@media(max-width:1180px){
  :root{--rail:320px}
  .console{grid-template-columns:minmax(0,1fr)}
  .rail{position:static;max-height:none;overflow:visible;padding-right:0;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));align-items:start}
  .rail>.card:last-child{grid-column:1/-1}
  .vision,.brain,.pins,.audit{grid-template-columns:minmax(0,1fr)}
  .fin{grid-template-columns:1fr}
}
@media(max-width:900px){
  :root{--nav:60px}
  .links{display:none}
  .burger{display:inline-flex}
  .console{grid-template-columns:minmax(0,1fr)}
  .rail{display:flex;flex-direction:column;max-height:none;overflow:visible}
  .rail>.card:last-child{grid-column:auto}
  .mobmenu{padding:10px 16px 14px;border-radius:0 0 18px 18px}
  .mobmenu a{min-height:48px;display:flex;align-items:center;padding:10px 8px;border-color:var(--bd-1)}
}
@media(max-width:620px){
  body{font-size:14px}
  main{padding:calc(var(--nav) + 20px) 14px 36px}
  section{margin-bottom:34px;scroll-margin-top:calc(var(--nav) + 14px)}
  .nav{gap:7px;padding:0 12px}
  .mark{gap:8px}
  .mark svg{width:29px;height:22px}
  .mark b{font-size:12px}
  .mark i{display:none}
  .nav-r{gap:6px}
  .pill{min-height:44px;padding:0 9px;font-size:10px}
  .btn{padding-inline:12px}
  .btn.sm{min-height:44px}
  .burger{padding-inline:10px}
  .conn{right:10px;width:calc(100vw - 20px)}
  .sec-head{gap:9px;align-items:flex-start;margin-bottom:15px;padding-bottom:14px}
  .sec-head h2{font-size:23px}
  .sec-head p{font-size:12px;line-height:1.5}
  .sec-head .grow{display:none}
  .sec-head>.badge,.sec-head>.btn{margin-left:auto}
  .card{padding:14px;border-radius:17px}
  .ch{align-items:flex-start}
  .ch h3{font-size:10px}
  .meta{font-size:10px}
  .console{gap:12px}
  .stage{gap:11px}
  .bezel-wrap{padding:8px;border-radius:14px}
  /* No OLED canvas/overlay rules are changed at phone widths. */
  .strip{margin-top:9px;padding-top:10px;align-items:flex-start}
  .strip .txt{min-width:0;font-size:12px}
  .chips{gap:7px}
  .chips .btn{flex:1 1 calc(25% - 7px);padding-inline:6px;font-size:10.5px}
  .moods{grid-template-columns:repeat(3,minmax(0,1fr));gap:7px}
  .mood{min-height:48px;padding:9px 5px;font-size:11px;overflow-wrap:anywhere}
  .mood em{font-size:8px}
  .compose{gap:8px}
  .compose input{flex:1 1 170px}
  .grid3,.grid2{grid-template-columns:repeat(2,minmax(0,1fr));gap:9px}
  .grid7{grid-template-columns:repeat(3,minmax(0,1fr));gap:7px}
  .tele{grid-template-columns:repeat(2,minmax(0,1fr));gap:7px}
  .tl{padding:10px}
  .tl u{font-size:8px}
  .tl b{font-size:12px}
  .tl small{font-size:9px}
  .hbar{grid-template-columns:58px minmax(0,1fr) 62px;gap:6px;font-size:9px}
  .stacks{gap:5px}
  .stk{padding:7px 2px}
  .stk u{font-size:8px}
  .stk b{font-size:10px}
  .rail{gap:11px}
  .vision,.brain,.pins,.audit{grid-template-columns:minmax(0,1fr);gap:11px}
  .modes{grid-template-columns:repeat(3,minmax(0,1fr));gap:6px}
  .mode{min-height:74px;padding:9px 7px}
  .mode b{font-size:11px}
  .mode small{font-size:9px}
  .kv{grid-template-columns:repeat(2,minmax(0,1fr));gap:7px}
  .kvi{padding:9px}
  .kvi u{font-size:8px}
  .kvi b{font-size:11px}
  .seg{grid-template-columns:repeat(3,minmax(0,1fr));gap:6px}
  .chain{gap:7px;padding:10px}
  .node{min-width:80px;padding:9px 6px}
  .node b{font-size:10px}
  .node small{font-size:9px}
  .arrow{width:16px}
  .gpio{grid-template-columns:repeat(6,minmax(0,1fr));gap:4px}
  .gp b{font-size:10px}
  .gp small{font-size:7.5px}
  .audit{gap:10px}
  .audit>.card[style*="grid-column"]{grid-column:auto!important}
  .audit table{font-size:9px}
  .audit th,.audit td{padding:6px 4px}
  .fin{padding:24px 14px 32px;gap:18px}
  .eps{grid-template-columns:repeat(auto-fit,minmax(145px,1fr))}
  .ep{font-size:9px;overflow-wrap:anywhere}
  .li{grid-template-columns:48px 1fr;gap:6px;padding:8px 2px}
  .li em{grid-column:2;font-size:8px}
  .li span{grid-column:2}
  .toasts{right:10px;bottom:calc(10px + env(safe-area-inset-bottom));max-width:calc(100vw - 20px)}
}
@media(max-width:380px){
  .nav{padding-inline:9px;gap:4px}
  .mark svg{display:none}
  .nav-r{gap:4px}
  .pill{padding-inline:7px}
  .btn{padding-inline:10px;font-size:12px}
  .sec-idx{display:none}
  .grid3,.grid2{grid-template-columns:minmax(0,1fr)}
  .seg{grid-template-columns:minmax(0,1fr)}
  .hbar{grid-template-columns:52px minmax(0,1fr) 55px}
  .li{grid-template-columns:42px 1fr}
  table{font-size:8px}
  th,td{padding-inline:3px}
}
@media(prefers-reduced-motion:reduce){
  *,*::before,*::after{scroll-behavior:auto!important;animation-duration:.001s!important;transition-duration:.06s!important}
}

</style>
</head>
<body data-sec="console">

<div class="bg" aria-hidden="true">
<div class="bg-grid"></div><div class="bg-vig"></div>
</div>

<header>
<div class="nav">
<button class="mark" onclick="go('console')" aria-label="Deskbot">
<svg viewBox="0 0 38 26" aria-hidden="true">
<rect class="eye" x="2" y="6" width="13" height="15" rx="4"/>
<rect class="eye" x="23" y="6" width="13" height="15" rx="4"/>
<rect class="lid" x="2" y="6" width="13" height="15" rx="4"/>
<rect class="lid" x="23" y="6" width="13" height="15" rx="4"/>
<rect class="eye" x="16" y="22" width="6" height="2" rx="1"/>
</svg>
<span><b>DESKBOT</b><i>STUDIO</i></span>
</button>
<nav class="links" id="links">
<a href="#console" data-s="console"><span>01</span>Consolă</a>
<a href="#vision" data-s="vision"><span>02</span>Viziune</a>
<a href="#brain" data-s="brain"><span>03</span>Creier</a>
<a href="#pins" data-s="pins"><span>04</span>Pini</a>
<a href="#audit" data-s="audit"><span>05</span>Audit</a>
</nav>
<div class="nav-r">
<button class="pill demo" id="pill" onclick="toggleConn()"><i></i><span>DEMO</span></button>
<button class="btn sm burger" onclick="document.getElementById('mob').classList.toggle('on')">Meniu</button>
<button class="btn pri" id="wakeBtn" onclick="listen()">Ascultă</button>
</div>
</div>
</header>
<div class="mobmenu" id="mob">
<a href="#console" data-s="console" onclick="closeMob()">01 · Consolă</a>
<a href="#vision" data-s="vision" onclick="closeMob()">02 · Viziune</a>
<a href="#brain" data-s="brain" onclick="closeMob()">03 · Creier</a>
<a href="#pins" data-s="pins" onclick="closeMob()">04 · Pini</a>
<a href="#audit" data-s="audit" onclick="closeMob()">05 · Audit</a>
</div>
<div class="conn" id="conn">
<h4>Sursa de telemetrie</h4>
<p>Consola pornește în DEMO. Scrie adresa robotului pentru date reale.</p>
<label>Adresă robot</label>
<input id="baseUrl" placeholder="http://deskbot.local" spellcheck="false">
<div class="compose" style="margin-top:11px">
<button class="btn pri" style="flex:1" onclick="connect()">Conectează</button>
<button class="btn" onclick="useDemo()">Demo</button>
</div>
<p style="margin:11px 0 0">Servit de robot? Lasă câmpul gol și apasă <b class="hl">Conectează</b>.</p>
</div>

<main>

<section id="console">
<div class="sec-head">
<span class="sec-idx">01</span>
<div><h2>Consolă optică</h2><p>Motorul de ochi portat 1:1 din <code class="mono">eyes.h</code> + <code class="mono">gfx.h</code>. Fără difuzor: tot ce spune Deskbot, arată.</p></div>
<div class="grow"></div>
<span class="badge b-i" id="fpsBadge">— fps</span>
</div>
<div class="console">
<div class="stage">
<div class="card" style="padding:16px">
<div class="bezel-wrap">
<div class="bezel" id="bezel">
<canvas id="oled" width="1024" height="512" aria-label="Ecran OLED"></canvas>
<div class="ov grid" id="ovGrid"></div>
<div class="ov scan" id="ovScan"></div>
<div class="ov glass"></div>
<span class="tag tr" id="tagCtl">SSD1306 · I2C0</span>
<span class="tag bl">128 × 64 · 1-bit</span>
<span class="tag br" id="tagMood">NEUTRAL</span>
</div>
</div>
<div class="strip">
<div class="txt" id="subTxt">Consolă pornită. Alege o expresie sau scrie un subtitru.</div>
<span class="meta" id="subMeta"></span>
</div>
<div class="chips" style="margin-top:12px">
<button class="btn sm" onclick="listen()">Hi ESP</button>
<button class="btn sm" onclick="showIp()">Arată IP</button>
<button class="btn sm" onclick="say('')">Curăță</button>
<button class="btn sm" onclick="quick('Cât e ceasul?')">Ceas</button>
<button class="btn sm" onclick="quick('Care e IP?')">IP</button>
<button class="btn sm" onclick="quick('Trezește PC')">Wake PC</button>
<button class="btn sm" onclick="quick('Ce vezi acum?')">Ce vezi</button>
<button class="btn sm" onclick="quick('Citește asta')">Citește</button>
</div>
</div>
<div class="card">
<div class="ch"><h3>Expresii · <b>15</b></h3><span class="meta">POST /api/mood</span></div>
<div class="moods" id="moods"></div>
</div>
<div class="card">
<div class="ch"><h3>Animații · <b>22</b></h3><span class="meta">POST /api/anim · doar pe OLED-ul robotului</span></div>
<div class="moods" id="anims"></div>
</div>
<div class="card">
<div class="ch"><h3>Subtitru &amp; comandă</h3><span class="meta">21 col · 2 rânduri · 4000 ms/pagină</span></div>
<div class="compose">
<input id="sayIn" placeholder="Text afișat pe OLED (wrap automat la 21 coloane)" maxlength="220">
<button class="btn" onclick="sayInput()">Pe OLED</button>
</div>
<div class="compose" style="margin-top:9px">
<input id="askIn" placeholder="Întrebare pentru AI sau comandă locală…" maxlength="240">
<button class="btn pri" onclick="askInput()">Trimite</button>
</div>
</div>
<div class="tele" id="tele"></div>
<div class="card">
<div class="ch"><h3>Jurnal</h3><span class="meta" id="logCount">0</span></div>
<div class="log" id="log"></div>
</div>
</div>
<aside class="rail">
<div class="card" style="padding:16px">
<div class="ch"><h3>Banc optic</h3><span class="meta">live</span></div>
<div class="tool"><div class="lab"><span>Privire X</span><span class="val" id="vGX">0.00</span></div>
<input type="range" id="rGX" min="-100" max="100" value="0"></div>
<div class="tool"><div class="lab"><span>Privire Y</span><span class="val" id="vGY">0.00</span></div>
<input type="range" id="rGY" min="-100" max="100" value="0"></div>
<div class="tool"><div class="lab"><span>Scală ochi</span><span class="val" id="vScale">1.00×</span></div>
<input type="range" id="rScale" min="60" max="140" value="100"></div>
<div class="tool"><div class="lab"><span>Respirație</span><span class="val" id="vBreath">1.00×</span></div>
<input type="range" id="rBreath" min="0" max="250" value="100"></div>
<div class="tool"><div class="lab"><span>Ritm clipire</span><span class="val" id="vBlink">1.00×</span></div>
<input type="range" id="rBlink" min="30" max="260" value="100"></div>
<div class="tool"><div class="lab"><span>Bloom fosfor</span><span class="val" id="vGlow">0.70</span></div>
<input type="range" id="rGlow" min="0" max="150" value="70"></div>
<div class="tool"><div class="lab"><span>Luminozitate OLED</span><span class="val" id="vBright">auto</span></div>
<input type="range" id="rBright" min="0" max="100" value="100"></div>
<div class="tool"><div class="lab"><span>Persistență</span><span class="val" id="vTrail">0.18</span></div>
<input type="range" id="rTrail" min="0" max="85" value="18"></div>
<div class="tool"><div class="lab"><span>Zoom optic</span><span class="val" id="vZoom">1.00×</span></div>
<input type="range" id="rZoom" min="100" max="260" value="100"></div>
<div class="tool" style="margin-top:14px"><div class="lab"><span>Fosfor</span><span class="val" id="vPhos">ICE</span></div>
<div class="swatches" id="swatches"></div></div>
<div class="toggles" style="margin-top:12px">
<button class="tg" id="tgGrid"><s></s>Grilă</button>
<button class="tg" id="tgScan"><s></s>Scanlines</button>
<button class="tg on" id="tgAuto"><s></s>Privire auto</button>
<button class="tg on" id="tgCursor"><s></s>Cursor</button>
<button class="tg" id="tgSh"><s></s>SH1106</button>
<button class="tg" id="tgMirror"><s></s>Oglindă</button>
<button class="tg on" id="tgSpark"><s></s>Scintilei</button>
<button class="tg" id="tgCompact"><s></s>Compact</button>
</div>
<div class="compose" style="margin-top:13px">
<button class="btn sm" style="flex:1" onclick="resetOptics()">Reset</button>
<button class="btn sm" style="flex:1" onclick="randomize()">Aleator</button>
</div>
<button class="btn sm" style="width:100%;margin-top:7px" onclick="exportPng()">Export PNG · cadrul curent</button>
</div>
<div class="card" style="padding:16px">
<div class="ch"><h3>Sănătate sistem</h3><span class="meta" id="healthMeta">live</span></div>
<div class="hbar"><u>DRAM</u><div class="hfill"><i id="barDram"></i></div><b id="txtDram">—</b></div>
<div class="hbar"><u>PSRAM</u><div class="hfill"><i id="barPsram"></i></div><b id="txtPsram">—</b></div>
<div class="hbar"><u>Temp. SoC</u><div class="hfill"><i id="barTemp"></i></div><b id="txtTemp">—</b></div>
<div class="hbar"><u>OLED</u><div class="hfill"><i id="barOled"></i></div><b id="txtOled">—</b></div>
<div class="stacks" id="stacks"></div>
<p class="meta" style="margin:11px 0 0">Watermark-ul stivei FreeRTOS (bytes liberi la vârf). Sub 1 KB = risc de stack overflow.</p>
</div>
<div class="card" style="padding:16px">
<div class="ch"><h3>Stare robot</h3></div>
<div class="kv">
<div class="kvi"><u>IP</u><b id="kIp">—</b></div>
<div class="kvi"><u>mDNS</u><b id="kMdns">—</b></div>
<div class="kvi"><u>WiFi</u><b id="kSsid">—</b></div>
<div class="kvi"><u>Trezire</u><b id="kWake">—</b></div>
<div class="kvi"><u>Uptime</u><b id="kUp">—</b></div>
<div class="kvi"><u>Worker AI</u><b id="kWorker">—</b></div>
</div>
<p class="meta" style="margin:12px 0 0">Expresia, subtitrul, comenzile, camera, modelele și Bancul optic (privire, scală, respirație, clipire, scintilei, compact) se sincronizează live cu robotul. Efectele de lentilă (grilă, scanlines, bloom, fosfor) sunt locale.</p>
</div>
</aside>
</div>
</section>

<section id="vision">
<div class="sec-head">
<span class="sec-idx">02</span>
<div><h2>Viziune OV5640</h2><p>14 pini DVP, XCLK 10 MHz, standby hardware <code class="mono">0x3008</code> bit 6. Trei regimuri termice, presence pe grilă 16×12.</p></div>
<div class="grow"></div>
<span class="badge b-i" id="camBadge">—</span>
</div>
<div class="vision">
<div class="card">
<div class="ch"><h3>Senzor</h3><span class="meta" id="camStamp">—</span></div>
<div class="cam" id="camBox">
<img id="camImg" alt="Cadru OV5640" style="display:none">
<canvas id="camDemo" width="800" height="600" style="display:none"></canvas>
<div class="ph" id="camPh"><span>OV5640 · SVGA 800×600 · JPEG q6</span><span class="hl">Apasă „Captură”</span></div>
<div class="hud"><b></b><b></b><b></b><b></b></div>
<div class="rec" id="camRec" style="display:none"><i></i>LIVE</div>
<div class="stamp" id="camTime"></div>
<div class="badge" id="camModeTag">ECO</div>
</div>
<div class="chips" style="margin-top:12px">
<button class="btn sm pri" onclick="capture()">Captură</button>
<button class="btn sm" id="liveBtn" onclick="toggleLive()">Live</button>
<button class="btn sm" id="rotBtn" onclick="rotCam()">Rot 0°</button>
<button class="btn sm" id="invBtn" onclick="invCam()">Invert</button>
<button class="btn sm" id="vfBtn" onclick="flipCam('vf')">Flip V</button>
<button class="btn sm" id="hmBtn" onclick="flipCam('hm')">Oglindă H</button>
<button class="btn sm" onclick="quick('Ce vezi acum?')">Ce vezi?</button>
</div>
<div class="modes" style="margin-top:12px" id="modes"></div>
</div>
<div class="stage">
<div class="card">
<div class="ch"><h3>Presence · 16×12</h3><span class="meta" id="presMeta">—</span></div>
<canvas class="heat" id="heat" width="320" height="240"></canvas>
<div class="ramp"><i style="background:#0a1216"></i><i style="background:#12414f"></i><i style="background:#35d6ff"></i><i style="background:#c6ff4f"></i><i style="background:#ffb020"></i></div>
<div class="kv" style="margin-top:12px">
<div class="kvi"><u>Centroid X</u><b id="pX">0.00</b></div>
<div class="kvi"><u>Centroid Y</u><b id="pY">0.00</b></div>
<div class="kvi"><u>Celule diferite</u><b id="pDiff">0</b></div>
<div class="kvi"><u>Cadre decodate</u><b id="pFrames">0</b></div>
</div>
<p class="meta" style="margin:11px 0 0">Harta este derivată din centroidul și diff-ul raportate de <code>cam.c</code> (luma &gt; 15, 3…140 celule). Prag plecare: 35 s.</p>
</div>
<div class="card">
<div class="ch"><h3>Termic</h3></div>
<div class="gauge"><span class="meta">Duty-cycle senzor</span><b class="hl" id="dutyVal">5%</b></div>
<div class="bar"><i id="dutyBar" style="width:5%;background:linear-gradient(90deg,var(--ok),var(--ok-hi))"></i></div>
<p class="meta" style="margin:11px 0 0" id="thermalNote">Eco: standby 0x3008 între verificări, ~5% timp activ.</p>
</div>
</div>
</div>
</section>

<section id="brain">
<div class="sec-head">
<span class="sec-idx">03</span>
<div><h2>Creier &amp; modele</h2><p>Groq → Gemini cu fallback automat. Selectorul citește live cataloagele și scrie în NVS fără repornire.</p></div>
<div class="grow"></div>
<span class="badge b-i" id="catBadge">catalog neîncărcat</span>
</div>
<div class="brain">
<div class="card">
<div class="ch"><h3>Provider &amp; model</h3><span class="meta">POST /api/model</span></div>
<div class="seg" id="provSeg"></div>
<div class="grid2">
<div><label>Model chat</label><select id="selChat"></select></div>
<div><label>Model vision</label><select id="selVis"></select></div>
</div>
<div class="grid2" style="margin-top:11px">
<div><label>ID chat personalizat</label><input id="custChat" placeholder="ex: openai/gpt-oss-20b" maxlength="63"></div>
<div><label>ID vision personalizat</label><input id="custVis" placeholder="opțional" maxlength="63"></div>
</div>
<div class="compose" style="margin-top:13px">
<button class="btn pri" style="flex:1" onclick="applyModel()">Aplică în NVS</button>
<button class="btn" id="loadBtn" onclick="loadModels(true)">Încarcă catalogul</button>
</div>
<p class="meta" id="modelNote" style="margin:12px 0 0">Chat: openai/gpt-oss-120b → 20b. Vision: qwen/qwen3.8-27b. STT: Gemini 3.8 Flash (rezerva Whisper).</p>
</div>
<div class="stage">
<div class="card">
<div class="ch"><h3>Lanț de rezervă</h3></div>
<div class="chain">
<div class="node ok" id="nGroq"><b>GROQ</b><small>primar</small></div>
<div class="arrow"><i></i></div>
<div class="node ok" id="nGem"><b>GEMINI</b><small>rezervă</small></div>
<div class="arrow"><i style="animation-delay:.8s"></i></div>
<div class="node ok" id="nOut"><b>OLED</b><small>subtitru</small></div>
</div>
<div class="kv" style="margin-top:13px">
<div class="kvi"><u>Cheie Groq</u><b id="keyG">—</b></div>
<div class="kvi"><u>Cheie Gemini</u><b id="keyM">—</b></div>
<div class="kvi"><u>Provider activ</u><b id="provNow">—</b></div>
<div class="kvi"><u>MAC WoL</u><b id="macNow">—</b></div>
</div>
</div>
<div class="card">
<div class="ch"><h3>Răspunsuri</h3><span class="meta">etichete de dispoziție</span></div>
<p class="meta" style="margin:0 0 11px">Modelul prefixează răspunsul cu <code>[happy] [neutral] [think] [sad] …</code>. Parserul din <code>textutil.h</code> acceptă toate cele 15 etichete.</p>
<div class="chips" id="tagChips"></div>
</div>
</div>
</div>
</section>

<section id="pins">
<div class="sec-head">
<span class="sec-idx">04</span>
<div><h2>Pini &amp; NVS</h2><p>Validare identică cu <code class="mono">config.c</code>: GPIO 26–37 flash/PSRAM, 19–20 USB, 43–44 UART0. Salvarea repornește robotul.</p></div>
<div class="grow"></div>
<button class="btn sm" onclick="loadCfg(true)">Recitește NVS</button>
<button class="btn sm" onclick="defaultsPins()">Implicit</button>
</div>
<div class="alert ok" id="pinAlert"><b id="pinAlertT">Se citește configurația…</b><ul id="pinAlertL"></ul></div>
<div class="pins">
<form class="stage" id="pinForm" method="post" action="/save">
<div class="card">
<div class="ch"><h3>OLED · microfon I2S</h3><span class="meta">I2C0 dedicat, fără conflict SCCB</span></div>
<div class="grid3">
<div><label>OLED SDA</label><input name="sda" id="pSda" type="number"></div>
<div><label>OLED SCL</label><input name="scl" id="pScl" type="number"></div>
<div><label>Controller</label><select name="sh1106" id="pSh"><option value="0">SSD1306</option><option value="1">SH1106 (+2px)</option></select></div>
<div><label>Mic SCK</label><input name="sck" id="pSck" type="number"></div>
<div><label>Mic WS</label><input name="ws" id="pWs" type="number"></div>
<div><label>Mic SD</label><input name="sd" id="pSd" type="number"></div>
</div>
<div class="grid2" style="margin-top:13px;padding-top:13px;border-top:1px solid var(--bd-1)">
<div><label>Trezire microfon</label><select name="wake" id="pWake">
<option value="0">WakeNet „Hi ESP”</option><option value="1">Buton BOOT (GPIO 0)</option><option value="2">Mereu ascult</option></select></div>
<div><label>Cameră oglindită</label><select name="mirror" id="pMirror"><option value="0">Nu</option><option value="1">Da</option></select></div>
<div><label>Pini LOW (masă)</label><input name="lowpins" id="pLow"></div>
<div><label>Pini HIGH (3.3V)</label><input name="highpins" id="pHigh"></div>
<div><label>MAC PC (WoL)</label><input name="mac" id="pMac" placeholder="aa:bb:cc:dd:ee:ff"></div>
<div><label>Mod cameră</label><select name="cammode" id="pCamMode"><option value="0">Eco</option><option value="1">Doar poză</option><option value="2">Continuu</option></select></div>
</div>
</div>
<div class="card">
<div class="ch"><h3>Cameră DVP · 14 semnale</h3><span class="meta">SCCB pe port 1</span></div>
<input type="hidden" name="campins" id="pCamRaw">
<div class="grid7" id="camPins"></div>
</div>
<div class="card">
<div class="ch"><h3>WiFi &amp; chei</h3><span class="meta">gol = păstrează · „-” = șterge</span></div>
<div class="grid2">
<div><label>SSID 2.4 GHz</label><input name="ssid" id="pSsid"></div>
<div><label>Parolă WiFi</label><input name="pass" id="pPass" type="password" autocomplete="new-password"></div>
<div><label>Cheie Groq</label><input name="groq" id="pGroq" type="password" autocomplete="new-password" placeholder="gsk_…"></div>
<div><label>Cheie Gemini</label><input name="gemini" id="pGem" type="password" autocomplete="new-password" placeholder="AIza…"></div>
<div><label>Provider AI</label><select name="aiprov" id="pProv"><option value="auto">Auto</option><option value="groq">Groq</option><option value="gemini">Gemini</option></select></div>
<div><label>Model chat NVS</label><input name="aimodel" id="pAiModel" placeholder="gol = auto"></div>
<div><label>Oraș vreme (Open-Meteo)</label><input name="wxcity" id="pWxCity" maxlength="47" placeholder="Chisinau"></div>
</div>
<button class="btn pri" type="submit" id="saveBtn" style="width:100%;margin-top:14px">Salvează în NVS &amp; repornește</button>
</div>
</form>
<div class="stage">
<div class="card">
<div class="ch"><h3>Hartă GPIO 1–48</h3><span class="meta">alocat · interzis · liber</span></div>
<div class="gpio" id="gpio"></div>
</div>
<div class="card">
<div class="ch"><h3>Export NVS</h3><button class="btn sm" id="copyBtn" onclick="copyJson()">Copiază</button></div>
<pre class="jout" id="json">{}</pre>
</div>
</div>
</div>
</section>

<section id="remote">
<div class="sec-head">
<span class="sec-idx">06</span>
<div><h2>Telecomandă</h2><p>MQTT peste TLS + aplicația instalabilă din <code class="mono">docs/</code> (GitHub Pages). Oprită implicit. Când RAM internă e puțină, o cerere AI are prioritate și MQTT se deconectează.</p></div>
<div class="grow"></div>
<span class="badge b-i" id="rmBadge">—</span>
</div>
<div class="card">
<div class="ch"><h3>Stare MQTT</h3><span class="meta">TLS 8883 · broker extern</span></div>
<div class="kv">
<div class="kvi"><u>Stare</u><b id="rmState">—</b></div>
<div class="kvi"><u>Detaliu</u><b id="rmDetail">—</b></div>
<div class="kvi"><u>RAM internă</u><b id="rmHeap">—</b></div>
<div class="kvi"><u>Dispozitiv</u><b id="rmDevNow">—</b></div>
</div>
<p class="meta" style="margin:11px 0 0">Când starea este „Deconectat: cerere AI prioritară” sau „RAM internă redusă”, robotul oprește MQTT ca să nu pice cererea AI; revine singur după ce memoria se eliberează.</p>
</div>
<div class="card">
<div class="ch"><h3>Broker MQTT</h3><span class="meta">NVS · parola nu se afișează</span></div>
<div class="grid2">
<div><label>Telecomandă</label><select id="rmOn"><option value="0">Oprită (implicit)</option><option value="1">Pornită</option></select></div>
<div><label>Host broker (fără scheme)</label><input id="rmHost" placeholder="abc123.s1.eu.hivemq.cloud" spellcheck="false" maxlength="96" autocomplete="off"></div>
<div><label>Utilizator</label><input id="rmUser" maxlength="64" spellcheck="false" autocomplete="off"></div>
<div><label>Parolă (gol = păstrează, „-” = șterge)</label><input id="rmPass" type="password" maxlength="128" autocomplete="new-password"></div>
<div><label>ID dispozitiv (litere mici, cifre, -)</label><input id="rmDev" maxlength="24" spellcheck="false" autocomplete="off" placeholder="deskbot-xxxxxx"></div>
</div>
<button class="btn pri" type="button" id="rmSave" onclick="saveRemote()" style="width:100%;margin-top:12px">Salvează &amp; aplică</button>
<p class="meta" style="margin:9px 0 0">Subiecte: <code id="rmTopics">—</code></p>
<p class="meta" style="margin:6px 0 0">Aplicația din <code>docs/</code> se conectează la același broker prin <code>wss://</code> (HiveMQ: port 8884, cale <code>/mqtt</code>) cu aceleași date și același ID de dispozitiv.</p>
</div>
</section>

<section id="audit">
<div class="sec-head">
<span class="sec-idx">05</span>
<div><h2>Audit memorie &amp; flash</h2><p>Telemetrie reală din <code class="mono">heap_caps_*</code>, harta partițiilor de 16 MB și decodorul motivului de reset.</p></div>
<div class="grow"></div>
<span class="badge b-i" id="auditSum">—</span>
<button class="btn sm dan" onclick="toggleReboot(true)">Repornește</button>
</div>
<div class="confirm" id="rebBox">
<span>Repornești ESP32-S3? Revine în ~6 secunde.</span>
<span style="display:flex;gap:8px"><button class="btn sm" onclick="toggleReboot(false)">Anulează</button>
<button class="btn sm dan" onclick="doReboot()">Da, repornește</button></span>
</div>
<div class="audit" style="margin-top:14px">
<div class="card">
<div class="ch"><h3>Internal SRAM</h3><span class="meta" id="heapTs">—</span></div>
<div class="gauge"><b class="hl" id="hFree">—</b><span class="meta" id="hPct">—</span></div>
<div class="bar"><i id="hBar" style="width:0%;background:linear-gradient(90deg,var(--ok),var(--ok-hi))"></i></div>
<div class="kv" style="margin-top:13px">
<div class="kvi"><u>Liber / total</u><b id="hTot">—</b></div>
<div class="kvi"><u>Minim istoric</u><b id="hMin">—</b></div>
<div class="kvi"><u>Bloc maxim</u><b id="hMax">—</b></div>
<div class="kvi"><u>Fragmentare</u><b id="hFrag">—</b></div>
</div>
</div>
<div class="card">
<div class="ch"><h3>Octal PSRAM · 8 MB</h3><span class="meta">OPI 80 MHz</span></div>
<div class="gauge"><b style="color:var(--info)" id="pFree">—</b><span class="meta" id="pPct">—</span></div>
<div class="bar"><i id="pBar" style="width:0%;background:linear-gradient(90deg,var(--info),var(--info))"></i></div>
<div class="kv" style="margin-top:13px">
<div class="kvi"><u>Liber / total</u><b id="pTot">—</b></div>
<div class="kvi"><u>Minim istoric</u><b id="pMin">—</b></div>
<div class="kvi"><u>Bloc maxim</u><b id="pMax">—</b></div>
<div class="kvi"><u>Utilizat</u><b id="pUse">—</b></div>
</div>
</div>
<div class="card" style="grid-column:1/-1">
<div class="ch"><h3>Flash 16 MB · partitions.csv</h3><span class="meta" id="flashMeta">—</span></div>
<div class="flash" id="flashBar"></div>
<div class="legend" id="flashLegend"></div>
<div style="overflow-x:auto;margin-top:12px">
<table><thead><tr><th>Partiție</th><th>Tip</th><th>SubTip</th><th>Offset</th><th class="r">Mărime</th></tr></thead>
<tbody id="partBody"></tbody></table>
</div>
</div>
<div class="card" style="grid-column:1/-1">
<div class="ch"><h3>Diagnostic</h3><span class="meta" id="resetInfo">—</span></div>
<div class="diag" id="diag"></div>
</div>
</div>
</section>

</main>

<footer>
<div class="fin">
<div>
<h3 style="margin:0 0 8px;font-size:15px">Deskbot · consolă silențioasă</h3>
<p class="meta" style="margin:0 0 10px">Robotul nu are și nu va avea difuzor, DAC sau ieșire audio I2S. Feedback-ul este exclusiv vizual: ochi procedurali și subtitrări pe 21 de coloane.</p>
<p class="meta" style="margin:0">Licență <a href="/license" style="color:var(--ok)">GNU GPL v3.0</a> · ESP-IDF 5.4.x · ESP32-S3 N16R8</p>
<div class="keys"><kbd>L</kbd><span class="meta">ascultă</span><kbd>G</kbd><span class="meta">grilă</span><kbd>/</kbd><span class="meta">comandă</span><kbd>R</kbd><span class="meta">aleator</span></div>
</div>
<div>
<h3 style="margin:0 0 10px;font:500 11px/1 var(--font-mono);letter-spacing:.08em;color:var(--tx-3);text-transform:uppercase">RUTE FIRMWARE</h3>
<div class="eps" id="eps"></div>
</div>
</div>
</footer>

<div class="toasts" id="toasts" aria-live="polite"></div>

<script>
"use strict";
/* ============================ paletă / constante ============================ */
const PHOS={ice:{n:"ICE",c:[232,244,255],hex:"#e8f4ff"},mint:{n:"MINT",c:[159,255,216],hex:"#9fffd8"},
amber:{n:"AMBER",c:[255,196,107],hex:"#ffc46b"},lime:{n:"LIME",c:[214,255,138],hex:"#d6ff8a"}};
const MOODS=[["neutral","Neutru"],["happy","Vesel"],["sad","Trist"],["think","Gând"],["angry","Furios"],
["sleepy","Somnoros"],["love","Îndrăgostit"],["surprised","Mirat"],["wink","Clipit"],["cool","Șmecher"],
["dizzy","Amețit"],["shy","Rușinat"],["excited","Entuziast"],["party","Petrecere"],["cyber","Scanner"]];
const MLAB=Object.fromEntries(MOODS);
const CAMLBL=["XCLK","SIOD","SIOC","D0","D1","D2","D3","D4","D5","D6","D7","VSYNC","HREF","PCLK"];
const DEFCAM="15,4,5,11,9,8,10,12,18,17,16,6,7,13";
const RESETS={0:"Necunoscut",1:"Power-On",2:"Pin extern",3:"Software (esp_restart)",4:"Panic / Crash",
5:"Interrupt WDT",6:"Task WDT",7:"Watchdog general",8:"Deep Sleep",9:"Brownout",10:"SDIO",11:"USB"};
const PARTS=[["nvs","data","nvs","0x9000","24 KB"],["otadata","data","ota","0xF000","8 KB"],["phy_init","data","phy","0x11000","4 KB"],
["ota_0","app","ota_0","0x20000","3 MB"],["ota_1","app","ota_1","0x320000","3 MB"],
["model","data","spiffs","0x620000","4 MB"],["storage","data","spiffs","0xA20000","1 MB"]];
const EPS=[["GET /","panou"],["GET /config","configurare"],["POST /save","NVS + reboot"],["GET /license","GPL v3"],
["GET /api/status","telemetrie"],["GET /api/config","NVS json"],["GET /api/models","catalog live"],
["POST /api/model","provider + modele"],["POST /api/mood","expresie"],["POST /api/say","subtitru"],
["POST /api/wake","ascultare"],["POST /api/show-ip","IP pe OLED"],["POST /api/anim","animații OLED"],["POST /api/chat","comandă / AI"],
["GET /api/cam","JPEG SVGA / 202 pending"],["GET /api/cam-flip","stare flip"],["POST /api/cam-flip","vflip / hmirror"],
["POST /api/cam-mode","0 / 1 / 2"],["POST /api/reboot","restart"],["OPTIONS /api/*","CORS"],
["GET /api/thermal","SoC + duty"],["POST /api/ota","stream firmware (X-OTA-Token)"],
["POST /api/eyes","ochi live (banc optic)"],["POST /api/time","sincronizare ceas"],
["GET /api/telemetry","telemetrie sistem"],["POST /api/brightness","luminozitate OLED"]];

const POSE={
neutral:[[26,34,12,0,0,0,0,0],[26,34,12,0,0,0,0,0],12,.35,0],
happy:[[28,30,12,0,0,.62,-2,0],[28,30,12,0,0,.62,-2,0],20,1,0],
sad:[[24,32,10,.30,-.90,0,3,0],[24,32,10,.30,-.90,0,3,0],14,-.85,0],
angry:[[30,28,5,.34,1,0,1,0],[30,28,5,.34,1,0,1,0],18,-.45,0],
sleepy:[[28,15,7,.28,-.20,0,4,0],[28,15,7,.28,-.20,0,4,0],8,0,.55],
love:[[26,26,10,0,0,0,0,1],[26,26,10,0,0,0,0,1],18,.90,0],
surprised:[[30,42,14,0,0,0,-2,0],[30,42,14,0,0,0,-2,0],10,0,1],
wink:[[28,32,11,0,0,.50,-1,0],[28,4,2,0,0,0,0,0],18,.90,0],
think:[[21,26,8,.18,.50,0,1,0],[27,36,10,0,0,0,-2,0],9,-.10,0],
cool:[[34,14,4,.14,.35,0,1,0],[34,14,4,.14,.35,0,1,0],16,.65,0],
dizzy:[[28,28,14,0,0,0,-1,0],[22,22,11,0,0,0,2,0],10,0,.75],
shy:[[23,28,10,.08,-.25,.38,3,0],[23,28,10,.08,-.25,.38,3,0],8,.35,0],
excited:[[30,38,14,0,0,.48,-2,0],[30,38,14,0,0,.48,-2,0],24,1.10,0],
party:[[28,32,12,0,0,.42,-1,0],[28,32,12,0,0,.42,-1,0],22,1,0],
cyber:[[34,11,2,0,0,0,0,0],[34,11,2,0,0,0,0,0],14,0,0]};
const flat=m=>{const p=POSE[m]||POSE.neutral;return p[0].concat(p[1],[p[2],p[3],p[4]]);};

const FHEX=("0000000000 00005F0000 0007000700 147F147F14 242A7F2A12 2313086462 3649562050 0008070300 "+
"001C224100 0041221C00 2A1C7F1C2A 08083E0808 0080703000 0808080808 0000606000 2010080402 "+
"3E5149453E 00427F4000 7249494946 2141494D33 1814127F10 2745454539 3C4A494931 4121110907 "+
"3649494936 464949291E 0000140000 0040340000 0008142241 1414141414 0041221408 0201590906 "+
"3E415D594E 7C1211127C 7F49494936 3E41414122 7F4141413E 7F49494941 7F09090901 3E41415173 "+
"7F0808087F 00417F4100 2040413F01 7F08142241 7F40404040 7F021C027F 7F0408107F 3E4141413E "+
"7F09090906 3E4151215E 7F09192946 2649494932 03017F0103 3F4040403F 1F2040201F 3F4038403F "+
"6314081463 0304780403 6159494D43 007F414100 0204081020 0041417F00 0402010204 4040404040 "+
"0003070800 2054545478 7F48444438 3844444428 384444487F 3854545418 087E090200 18A4A4A47C "+
"7F08040478 00447D4000 4080847D00 7F10284400 00417F4000 7C04180478 7C08040478 3844444438 "+
"FC24242418 18242418FC 7C08040408 4854545420 043F444020 3C4040207C 1C2040201C 3C4030403C "+
"4428102844 1CA0A0A07C 4464544C44 0008364100 00007F0000 0041360800 0804081008").split(" ");
const FONT=FHEX.map(g=>[0,2,4,6,8].map(i=>parseInt(g.substr(i,2),16)));

/* ============================ port gfx.h ============================ */
const W=128,H=64,FB=new Uint8Array(W*H);let COL=1;
function px(x,y){x=x|0;y=y|0;if(x<0||x>=W||y<0||y>=H)return;FB[y*W+x]=COL;}
function gline(x0,y0,x1,y1){x0|=0;y0|=0;x1|=0;y1|=0;
let dx=Math.abs(x1-x0),sx=x0<x1?1:-1,dy=-Math.abs(y1-y0),sy=y0<y1?1:-1,e=dx+dy;
for(;;){px(x0,y0);if(x0===x1&&y0===y1)break;const e2=2*e;
if(e2>=dy){e+=dy;x0+=sx;}if(e2<=dx){e+=dx;y0+=sy;}}}
function gbox(x,y,w,h){if(w<=0||h<=0)return;for(let j=0;j<h;j++)for(let i=0;i<w;i++)px(x+i,y+j);}
function grbox(x,y,w,h,r){if(w<=0||h<=0)return;r=Math.min(r,w>>1,h>>1);
for(let j=0;j<h;j++)for(let i=0;i<w;i++){
const dx=i<r?r-1-i:(i>=w-r?i-(w-r):-1),dy=j<r?r-1-j:(j>=h-r?j-(h-r):-1);
if(dx>=0&&dy>=0&&dx*dx+dy*dy>r*r-r+1)continue;px(x+i,y+j);}}
function gdisc(cx,cy,r){for(let j=-r;j<=r;j++)for(let i=-r;i<=r;i++)if(i*i+j*j<=r*r)px(cx+i,cy+j);}
function gtri(x0,y0,x1,y1,x2,y2){
const mnx=Math.min(x0,x1,x2),mxx=Math.max(x0,x1,x2),mny=Math.min(y0,y1,y2),mxy=Math.max(y0,y1,y2);
const E=(ax,ay,bx,by,x,y)=>(x-ax)*(by-ay)-(y-ay)*(bx-ax);
for(let y=mny;y<=mxy;y++)for(let x=mnx;x<=mxx;x++){
const a=E(x0,y0,x1,y1,x,y),b=E(x1,y1,x2,y2,x,y),d=E(x2,y2,x0,y0,x,y);
if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0))px(x,y);}}
function gtext(x,y,s){COL=1;for(const ch of String(s)){let k=ch.charCodeAt(0);if(k<32||k>126)k=63;
const g=FONT[k-32];for(let c=0;c<5;c++){const bits=g[c];for(let r=0;r<7;r++)if(bits&(1<<r))px(x+c,y+r);}x+=6;}}
function gheart(cx,cy,r){COL=1;const hr=Math.max(3,(r>>1)+1);
gdisc(cx-hr+1,cy-(hr>>1),hr);gdisc(cx+hr-1,cy-(hr>>1),hr);
gtri(cx-hr*2+1,cy-1,cx+hr*2-1,cy-1,cx,cy+r+2);}

/* port textutil.h */
const FOLD={"ă":"a","Ă":"A","â":"a","Â":"A","î":"i","Î":"I","ș":"s","ş":"s","Ș":"S","Ş":"S",
"ț":"t","ţ":"t","Ț":"T","Ţ":"T","–":"-","—":"-","„":'"',"”":'"',"’":"'","«":'"',"»":'"'};
function asciiFold(s){let o="";for(const ch of String(s||"")){if(FOLD[ch])o+=FOLD[ch];else if(ch.charCodeAt(0)<128)o+=ch;}return o;}
function wrap21(raw){const t=asciiFold(raw).replace(/\s+/g," ").trim();if(!t)return[];
const out=[];let cur="";
for(let w of t.split(" ")){
while(w.length>21){if(cur){out.push(cur);cur="";}if(out.length>=24)return out;out.push(w.slice(0,21));w=w.slice(21);}
if(out.length>=24)break;
if(cur.length+w.length+(cur?1:0)>21){if(cur)out.push(cur);cur=w;}else cur=cur?cur+" "+w:w;}
if(cur&&out.length<24)out.push(cur);return out;}
const esc=s=>String(s==null?"":s).replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]));
const $=id=>document.getElementById(id);
const clamp=(v,a,b)=>v<a?a:v>b?b:v;
const kb=b=>b>=1048576?(b/1048576).toFixed(2)+" MB":Math.round(b/1024)+" KB";

/* ============================ stare ============================ */
const DEF_OPT={gx:0,gy:0,scale:1,breath:1,blink:1,glow:.7,trail:.18,zoom:1,phos:"ice",
grid:false,scan:false,auto:true,cursor:true,sh:false,mirror:false,spark:true,compact:false};
let opt=Object.assign({},DEF_OPT);
try{const s=localStorage.getItem("deskbot.optics");if(s)opt=Object.assign(opt,JSON.parse(s));}catch(e){}
if(!PHOS[opt.phos])opt.phos=DEF_OPT.phos;   /* valoare veche/necunoscută în localStorage nu mai blochează bucla */
const saveOptics=()=>{try{localStorage.setItem("deskbot.optics",JSON.stringify(opt));}catch(e){}};

/* live = a robot address is configured (we WANT real telemetry)
   online = the last poll reached the robot
   demo = simulated data, only when the user (or a file:// preview) asks for it */
const S={live:false,online:false,demo:false,base:"",st:null,cfg:null,cat:{groq:[],gemini:[]},fetched:false,
prov:"auto",model:"",vis:"",mood:"neutral",manualMood:false};
let events=[],lastSub="",wakeUntil=0,liveCam=false,liveTimer=0,camRot=0,camInv=false,camVf=false,camHm=false;
let rssiHist=[],fps=0,frames=0,fpsT=0,visible=true,moodTimer=0,wasBusy=false;
function holdMood(m,ms){clearTimeout(moodTimer);S.manualMood=true;S.mood=m;
moodTimer=setTimeout(()=>{S.manualMood=false;},ms||9000);}
function releaseMood(){clearTimeout(moodTimer);S.manualMood=false;}
function syncClock(){if(!S.live)return Promise.resolve();
return api("/api/time",{method:"POST",headers:{"Content-Type":"application/json"},
body:JSON.stringify({epoch:Math.floor(Date.now()/1000)})}).catch(()=>{});}

/* telemetrie demo */
const D={t0:Date.now(),rssi:-54,frames:0,diff:0,x:0,y:0,moving:false,away:false,lastMove:Date.now(),
mood:"neutral",busy:false,listening:false,sub:"",subOn:false,mode:0,sleep:true,vf:false,hm:false,
heap:76000,psram:6300000};
function demoStatus(){
const now=Date.now();
D.rssi=clamp(D.rssi+(Math.random()-.5)*2.2,-78,-42);
if(Math.random()<.045)D.moving=!D.moving;
if(D.moving){D.x=clamp(D.x+(Math.random()-.5)*.34,-1,1);D.y=clamp(D.y+(Math.random()-.5)*.22,-1,1);
D.diff=Math.round(14+Math.random()*70);D.lastMove=now;D.away=false;}
else{D.diff=Math.round(Math.random()*3);if(now-D.lastMove>35000)D.away=true;}
D.frames+=D.mode===1?0:1;
D.sleep=D.mode!==2;
D.heap=clamp(D.heap+(Math.random()-.5)*1400,52000,104000);
D.psram=clamp(D.psram+(Math.random()-.5)*26000,5.6e6,6.9e6);
let face=D.mood;
if(D.busy)face="think";else if(D.away&&face==="neutral")face="sleepy";
return{ip:"192.168.1.42",mdns:"deskbot.local",url:"http://192.168.1.42",mdns_url:"http://deskbot.local",
ssid:"Atelier-2.4G",rssi:Math.round(D.rssi),wake_mode:0,mood:face,subtitle:D.sub,sub_on:D.subOn,
cam_ok:true,cam_vflip:D.vf,cam_hmirror:D.hm,mic_ok:true,listening:D.listening,busy:D.busy,
away:D.away,moving:D.moving,pres_ok:D.mode!==1,pres_diff:D.diff,pres_frames:D.frames,
pres_x:D.x,pres_y:D.y,sh1106:false,mirror:false,ask_worker_ok:true,has_groq:true,has_gemini:true,
has_mac:true,ai_provider:S.prov,ai_model:S.model,vis_model:S.vis,cam_mode:D.mode,cam_sleeping:D.sleep,
free_heap:Math.round(D.heap),total_heap:339000,min_heap:51200,largest_heap:43000,
free_psram:Math.round(D.psram),total_psram:8388608,min_psram:5760000,largest_psram:4194304,
uptime_s:Math.floor((now-D.t0)/1000),reset_reason:1,last_stage:"IDLE",license:"GPL-3.0-or-later",
cam_state:D.mode===2?(Math.random()<.9?"ok":"warn"):"ok",
soc_temp_c:40+Math.random()*8+(D.mode===2?6:0),
cam_active_ms_60s:D.mode===2?Math.round(D.frames*100):(D.mode===0?Math.round(Math.random()*4000):0),
behavior:D.busy?"thinking":(D.listening?"listening":(D.away?"paused":(D.moving?"attention":"idle"))),
ota_pending:false};
}
const NEUTRAL_CFG={ssid:"",has_pass:false,has_groq:false,has_gemini:false,ai_provider:"auto",
ai_model:"",vis_model:"",cam_mode:0,mac:"",wx_city:"Chisinau",wake:0,sh1106:0,mirror:0,
sda:41,scl:42,sck:1,ws:2,sd:14,low_pins:"47,21",high_pins:"3",cam_pins:DEFCAM};
const DEMO_CFG={ssid:"Atelier-2.4G",has_pass:true,has_groq:true,has_gemini:true,ai_provider:"auto",
ai_model:"",vis_model:"",cam_mode:0,mac:"a4:bb:6d:11:22:33",wx_city:"Chisinau",wake:0,sh1106:0,mirror:0,
sda:41,scl:42,sck:1,ws:2,sd:14,low_pins:"47,21",high_pins:"3",cam_pins:DEFCAM};

/* ============================ transport ============================ */
async function apiOnce(path,init,ms){
const ctl=new AbortController();const to=setTimeout(()=>ctl.abort(),ms);
try{return await fetch((S.base||"")+path,Object.assign({cache:"no-store",signal:ctl.signal},init||{}));}
finally{clearTimeout(to);}
}
/* the robot handles one HTTP request at a time (AI/camera can hold the socket):
   GET requests get 6 s and one retry; other methods fail immediately. */
async function api(path,init){
try{return await apiOnce(path,init,6000);}
catch(e){
if(((init||{}).method||"GET").toUpperCase()!=="GET")throw e;
await new Promise(r=>setTimeout(r,400));return await apiOnce(path,init,6000);
}
}
async function post(path,body){
if(S.demo)return demoEffect(path,body);
if(!S.live){toast("Neconectat","Configurează adresa robotului din pastila DEMO/LIVE.","warn");return null;}
if(!S.online){toast("Robot offline","Verifică conexiunea înainte de comandă.","warn");return null;}
try{
const r=await api(path,{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(body||{})});
if(!r.ok){if(r.status===409)return await r.json().catch(()=>({ok:false,busy:true}));throw new Error("HTTP "+r.status);}
setTimeout(poll,150);
return await r.json().catch(()=>({ok:true}));
}catch(e){toast("Cerere eșuată",path+" · "+e.message,"err");return null;}
}
function normCmd(s){return asciiFold(s||"").toLowerCase().replace(/[^a-z0-9]+/g," ").trim();}
function demoEffect(path,b){
b=b||{};
let res={ok:true,demo:true};
if(path==="/api/mood"){D.mood=b.mood;D.away=false;D.lastMove=Date.now();}
else if(path==="/api/say"){D.sub=b.text||"";D.subOn=!!D.sub;if(b.mood)D.mood=b.mood;}
else if(path==="/api/wake"){D.listening=true;setTimeout(()=>{D.listening=false;},2600);}
else if(path==="/api/show-ip"){
D.sub="http://192.168.1.42 | deskbot.local";D.subOn=true;D.mood="happy";
res={ok:true,demo:true,ip:"192.168.1.42",mdns:"deskbot.local",text:D.sub};}
else if(path==="/api/cam-mode"){D.mode=b.mode;D.sleep=D.mode!==2;}
else if(path==="/api/cam-flip"){D.vf=!!b.vflip;D.hm=!!b.hmirror;}
else if(path==="/api/eyes"||path==="/api/time"){/* aplicat deja in simulator */}
else if(path==="/api/chat"){
const n=normCmd(b.message||"");
if(n==="ceas"||n==="ora"||n.indexOf("cat e ceasul")>=0||n.indexOf("ce ora")>=0||n.indexOf("cat este ora")>=0){
const now=new Date(),hh=String(now.getHours()).padStart(2,"0"),mm=String(now.getMinutes()).padStart(2,"0");
const txt="Este ora "+hh+":"+mm+".";
D.busy=false;D.mood="neutral";D.sub=txt;D.subOn=true;
res={ok:true,demo:true,local:true,text:txt,mood:"neutral"};
}else if(n==="ip"||n.indexOf("care e ip")>=0||n.indexOf("adresa ip")>=0||n.indexOf("ce ip")>=0||n.indexOf("ce retea")>=0||n.indexOf("show ip")>=0||n.indexOf("arata ip")>=0){
const txt="IP: 192.168.1.42 (deskbot.local)";
D.busy=false;D.mood="happy";D.sub=txt;D.subOn=true;
res={ok:true,demo:true,local:true,text:txt,mood:"happy"};
}else if(n==="wol"||n.indexOf("trezeste pc")>=0||n.indexOf("porneste pc")>=0||n.indexOf("wake pc")>=0||n.indexOf("wake on lan")>=0){
const txt="Trezesc PC-ul.";
D.busy=false;D.mood="happy";D.sub=txt;D.subOn=true;
res={ok:true,demo:true,local:true,text:txt,mood:"happy"};
}else{
const r="[happy] Demo: "+(n.indexOf("vezi")>=0?"văd un birou luminat și o siluetă în cadru.":
n.indexOf("citeste")>=0?"textul din cadru este clar și lizibil.":"te ascult, sunt în mod demonstrativ.");
const tag=r.match(/^\[(\w+)\]\s*/);if(tag&&POSE[tag[1]])D.mood=tag[1];
const txt=r.replace(/^\[\w+\]\s*/,"");
D.busy=false;D.sub=txt;D.subOn=true;
res={ok:true,demo:true,local:true,text:txt,mood:D.mood};
}
}
setTimeout(poll,120);
return res;
}
async function connect(){
const v=$("baseUrl").value.trim().replace(/\/+$/,"");
S.base=v;S.live=true;S.demo=false;S.online=false;failN=0;nextTryT=0;
try{localStorage.setItem("deskbot.base",v);}catch(e){}
try{
const r=await api("/api/status");
if(!r.ok)throw new Error("HTTP "+r.status);
S.st=await r.json();S.online=true;setPill("live");
toast("Conectat","Telemetrie reală de la "+(S.st.ip||"robot"),"ok");
log("net","Conectat la "+(S.base||"same-origin"));
$("conn").classList.remove("on");
syncClock();loadCfg();loadModels(false);loadRemote(true);poll();
}catch(e){
S.online=false;setPill("off");nextTryT=Date.now()+4000;
/* IMPORTANT: no auto-DEMO here. Demo values must never overwrite the real settings. */
toast("Robotul nu răspunde",(v||"same-origin")+" · "+e.message+". Reîncerc automat, rămân pe date reale.","err");
log("net","Conectare eșuată — reîncerc, fără mod demo","err");
}
}
function useDemo(){S.live=false;S.online=false;S.demo=true;S.base="";
try{localStorage.removeItem("deskbot.base");}catch(e){}
setPill("demo");$("conn").classList.remove("on");S.cfg=Object.assign({},DEMO_CFG);fillPins(S.cfg);
loadRemote(false);
toast("Mod demo","Telemetrie simulată, toate comenzile răspund local.","warn");}
function setPill(k){const p=$("pill");p.className="pill "+k;
p.innerHTML='<i></i><span>'+(k==="live"?"LIVE":k==="demo"?"DEMO":"OFFLINE")+"</span>";}
function toggleConn(){$("conn").classList.toggle("on");}

/* toasts + jurnal */
function toast(title,msg,kind){
const d=document.createElement("div");d.className="toast"+(kind==="err"?" err":kind==="warn"?" warn":"");
d.innerHTML="<div><b>"+esc(title)+"</b>"+esc(msg)+"</div>";
$("toasts").appendChild(d);
setTimeout(()=>{d.style.transition="opacity .3s,transform .3s";d.style.opacity="0";d.style.transform="translateX(16px)";
setTimeout(()=>d.remove(),320);},3200);
}
function log(src,txt,kind){
events.unshift({t:new Date().toLocaleTimeString("ro-RO",{hour12:false}),src,txt,kind:kind||""});
if(events.length>60)events.pop();
$("logCount").textContent=events.length+" intrări";
$("log").innerHTML=events.slice(0,40).map(e=>
'<div class="li'+(e.kind==="err"?" err":"")+'"><time>'+esc(e.t)+'</time><em>'+esc(e.src)+'</em><span>'+esc(e.txt)+"</span></div>").join("");
}

/* motor OLED */
const disp=$("oled"),dctx=disp.getContext("2d",{alpha:false});
const fbc=document.createElement("canvas");fbc.width=W;fbc.height=H;
const fctx=fbc.getContext("2d");const img=fctx.createImageData(W,H);
const acc=document.createElement("canvas");const actx=acc.getContext("2d",{alpha:false});
const canFilter=(typeof dctx.filter==="string");
let accW=0,accH=0;
function sizeCanvas(){
const r=disp.getBoundingClientRect();
const dpr=Math.min(window.devicePixelRatio||1,2);
const w=Math.max(256,Math.min(1024,Math.round(r.width*dpr)));
const h=Math.round(w/2);
if(disp.width!==w||disp.height!==h){disp.width=w;disp.height=h;acc.width=w;acc.height=h;
actx.fillStyle="#000";actx.fillRect(0,0,w,h);accW=w;accH=h;}
$("ovGrid").style.backgroundSize=(r.width/128)+"px "+(r.height/64)+"px";
}
window.addEventListener("resize",sizeCanvas);

const E={cur:flat("neutral"),mood:"neutral",gX:0,gY:0,idleX:0,idleY:0,
nextSac:1800,nextBlink:2600,blink:0,blinkT:0,blinkStart:0,dbl:false,bounce:0,
seed:0x5A3C9E17,confusedUntil:0};
const rng=()=>{E.seed=(E.seed*1664525+1013904223)>>>0;return E.seed;};
let sub={lines:[],page:0,t0:0,on:false};
function setSub(txt){const l=wrap21(txt);
if(l.length){sub={lines:l,page:0,t0:performance.now(),on:true};$("subTxt").textContent=asciiFold(txt);
$("subMeta").textContent=l.length+" rânduri · "+Math.ceil(l.length/2)+" pagini";}
else{sub.on=false;$("subTxt").textContent="Fără text activ pe OLED.";$("subMeta").textContent="";}}

let ptr={on:false,x:0,y:0};
const bez=$("bezel");
bez.addEventListener("pointermove",e=>{const r=bez.getBoundingClientRect();
ptr={on:true,x:clamp(((e.clientX-r.left)/r.width)*2-1,-1,1),y:clamp(((e.clientY-r.top)/r.height)*2-1,-1,1)};});
bez.addEventListener("pointerleave",()=>{ptr.on=false;});

function tickEyes(now,dt){
const st=S.st||{};
let m=S.manualMood?S.mood:(st.busy?"think":(POSE[st.mood]?st.mood:"neutral"));
if(!POSE[m])m="neutral";
if(m!==E.mood){E.mood=m;
if(m==="happy"||m==="excited"||m==="party")E.bounce=1;
$("tagMood").textContent=m.toUpperCase();
document.querySelectorAll(".mood").forEach(b=>b.classList.toggle("on",b.dataset.m===m));}
const compact=sub.on||opt.compact;
const tg=flat(m);
if(compact){for(const o of[0,8]){tg[o]*=.80;tg[o+1]*=.70;tg[o+6]-=8;}tg[16]=0;}
for(const o of[0,8]){tg[o]*=opt.scale;tg[o+1]*=opt.scale;}
/* same model as firmware/eyes.h: frame-rate independent smoothing */
const k=1-Math.exp(-dt*11);
for(let i=0;i<19;i++)E.cur[i]+=(tg[i]-E.cur[i])*k;
let tx,ty;
if(opt.cursor&&ptr.on){tx=ptr.x*(opt.mirror?-1:1);ty=ptr.y;}
else if(opt.auto&&st.moving&&typeof st.pres_x==="number"){
tx=clamp(st.pres_x,-1,1)*(opt.mirror?-1:1);ty=clamp(st.pres_y,-1,1);}
else if(m==="think"){tx=.75;ty=-.65;}
else if(m==="dizzy"){tx=Math.cos(now*.009)*.85;ty=Math.sin(now*.009)*.75;}
else if(m==="shy"){tx=-.55+Math.sin(now*.003)*.15;ty=.55;}
else if(m==="party"){tx=Math.sin(now*.007)*.65;ty=Math.sin(now*.014)*.35;}
else if(m==="cyber"){tx=Math.sin(now*.0055)*.90;ty=0;}
else if(Math.abs(opt.gx)>.02||Math.abs(opt.gy)>.02){tx=opt.gx;ty=opt.gy;}
else{
if(now>=E.nextSac){E.nextSac=now+(1400+rng()%2800)/opt.blink;
if(rng()%10<3){E.idleX=0;E.idleY=0;}
else{E.idleX=((rng()%200)/100-1)*.75;E.idleY=((rng()%200)/100-1)*.35;}}
tx=E.idleX;ty=E.idleY;}
/* velocity-limited chase: saccades, not teleports */
const vmax=(now<E.gazeUntil?7.5:4.2);
const chase=(cur,goal,v)=>{const d=goal-cur,st=v*dt;return cur+(d>st?st:d<-st?-st:d);};
E.gX=chase(E.gX,tx,vmax);E.gY=chase(E.gY,ty,vmax*.7);
/* asymmetric blink envelope + long/double/triple chains (eyes.h) */
if(!E.blinking&&now>=E.nextBlink){
E.blinking=true;E.blinkStart=now;
const sl=m==="sleepy";
E.bc=sl?200:90;E.bh=sl?120:40;E.bo=sl?320:150;
const r=rng()%100;
if(r<5)E.bh+=120;else if(r>=18&&r<30)E.chain=2;else if(r>=30&&r<34)E.chain=3;else E.chain=0;
}
if(E.blinking){
const e=now-E.blinkStart;
const cubic=t=>t<.5?4*t*t*t:1-Math.pow(-2*t+2,3)/2;
if(e<E.bc)E.blink=cubic(e/Math.max(1,E.bc));
else if(e<E.bc+E.bh)E.blink=1;
else if(e<E.bc+E.bh+E.bo)E.blink=1-cubic((e-E.bc-E.bh)/Math.max(1,E.bo));
else E.blink=0;
if(e>=E.bc+E.bh+E.bo){E.blinking=false;E.blink=0;
if(E.chain>1){E.chain--;E.nextBlink=now+130;}
else{E.chain=0;E.nextBlink=now+(2200+rng()%3800)/opt.blink;}}}
if(E.bounce>0)E.bounce=Math.max(0,E.bounce-dt*2.2);
return compact;
}

function renderEyes(now,compact){
FB.fill(0);COL=1;
const t=now*.001,m=E.mood;
const breath=Math.sin(t*2.1)*(m==="sleepy"?1.8:.8)*opt.breath;
const ex=E.gX*9,ey=E.gY*4.5;
let shake=0;
if(now<E.confusedUntil)shake=Math.sin(t*36)*5;
else if(m==="angry")shake=((rng()%3)-1)*.7;
let by=E.bounce>0?-Math.sin(E.bounce*Math.PI)*2.5:0;
if(m==="party")by+=-Math.abs(Math.sin(t*14))*4.2;
else if(m==="excited")by+=Math.sin(t*22)*2;
const shift=opt.sh?2:0;
for(let i=0;i<2;i++){
const p=E.cur.slice(i*8,i*8+8);
const cx=Math.round((i?90:38)+ex+shake)+shift;
const cy=Math.round(29+p[6]+ey*.8+by);
if(p[7]>.45){gheart(cx,cy,Math.round(8+1.2*Math.sin(t*10)));continue;}
let fh=p[1]+breath;
if(m==="party")fh*=(.80+.24*Math.sin(t*14+i*1.4));
fh*=(1+.12*E.gX*(i?1:-1));
const w=Math.max(6,Math.round(p[0]));
const h=Math.max(2,Math.round(fh*(1-.90*E.blink)));
let r=Math.round(p[2]*(h<fh&&fh>1?h/fh:1));
r=Math.max(0,Math.min(r,Math.min(w>>1,h>>1)));
const x=cx-(w>>1),y=cy-(h>>1)+(m==="party"?Math.round(Math.sin(t*14+i*2)*2):0);
COL=1;grbox(x,y,w,h,r);
COL=0;
const lid=p[3]*fh;
if(lid>.8&&h>6){
const slope=p[4]*.24*w*.5,inn=i===0?1:-1;
const aL=Math.max(0,Math.round(lid+(inn===-1?slope:-slope)));
const aR=Math.max(0,Math.round(lid+(inn===1?slope:-slope)));
gtri(x-1,y-1,x+w+1,y-1,x+w+1,y+aR);gtri(x-1,y-1,x+w+1,y+aR,x-1,y+aL);}
if(p[5]>.08&&h>6){const rad=Math.round(w*.82);gdisc(cx,y+h+rad-Math.round(p[5]*h*.92),rad);}
if(m==="cool"&&h>6){
const sw=((Math.floor(t*30)+i*16)%(w+14))-7;
COL=0;gline(x+sw-4,y+h,x+sw+5,y);gline(x+sw-3,y+h,x+sw+6,y);}
else if(m==="dizzy"&&h>10){
const a=t*11+i*Math.PI;
COL=0;gdisc(cx+Math.round(Math.cos(a)*w*.22),cy+Math.round(Math.sin(a)*h*.22),3);}
else if(m==="cyber"&&h>4){
const sc=Math.round((Math.sin(t*7)*.5+.5)*(w-8))+4;
COL=0;gbox(x,y+(h>>1)-1,w,3);COL=1;gdisc(x+sc,y+(h>>1),3);}
else if(h>18&&p[3]<.20&&p[5]<.10&&E.blink<.20&&m!=="sleepy"){
const sx2=x+(w>>2)-Math.round(E.gX*2),sy2=y+(h>>2)-Math.round(E.gY*1.5);
COL=0;grbox(sx2,sy2,5,5,2);            /* elev, puțin mai mare (ca eyes.h) */
COL=1;grbox(sx2+1,sy2+1,2,2,1);}       /* catchlight */
if(m==="shy"){COL=1;for(let b=-1;b<=1;b++)gline(cx+b*4-1,y+h+5,cx+b*4+1,y+h+3);}
}
if(opt.spark&&!compact&&(m==="excited"||m==="party"||m==="dizzy")){
COL=1;for(let s=0;s<3;s++){const ph=(Math.floor(now/180)+s*37)>>>0;
const sx=12+((ph*53)%104)+shift,sy=8+((ph*29)%42);
gline(sx-2,sy,sx+2,sy);gline(sx,sy-2,sx,sy+2);}}
if(!compact&&E.cur[16]>3){
const mx=Math.round(64+ex*.45+shake*.5)+shift,my=Math.round(54+breath*.5+ey*.25);
COL=1;
if(E.cur[18]>.25){const mr=Math.round(2+E.cur[18]*2.5);gdisc(mx,my,mr);COL=0;gdisc(mx,my,Math.max(1,mr-1));}
else{const hw=Math.round(E.cur[16]*.5),drop=Math.round(E.cur[17]*4);
gline(mx-hw,my-(drop>>1),mx,my+drop);gline(mx,my+drop,mx+hw,my-(drop>>1));}}
const st=S.st||{};
if(st.listening||now<wakeUntil){COL=1;gdisc(6+shift,13,Math.sin(t*12)>0?3:2);}
if(sub.on){
if(now-sub.t0>4000){sub.t0=now;sub.page++;
if(sub.page*2>=sub.lines.length){sub.on=false;$("subMeta").textContent="";}}
if(sub.on){
for(let l=0;l<2&&sub.page*2+l<sub.lines.length;l++){
const ln=sub.lines[sub.page*2+l];
let x=Math.floor((128-ln.length*6)/2);if(x<0)x=0;
gtext(x+shift,47+l*9,ln);}
if((sub.page+1)*2<sub.lines.length){COL=1;px(126+shift,62);}}
}
}
function composite(){
const c=PHOS[opt.phos].c,d=img.data;
for(let i=0,j=0;i<W*H;i++,j+=4){
if(FB[i]){d[j]=c[0];d[j+1]=c[1];d[j+2]=c[2];}else{d[j]=0;d[j+1]=0;d[j+2]=0;}
d[j+3]=255;}
fctx.putImageData(img,0,0);
const dw=disp.width,dh=disp.height;
if(accW!==dw||accH!==dh){acc.width=dw;acc.height=dh;accW=dw;accH=dh;actx.fillStyle="#000";actx.fillRect(0,0,dw,dh);}
actx.globalCompositeOperation="source-over";
actx.fillStyle="rgba(0,0,0,"+(1-opt.trail).toFixed(3)+")";actx.fillRect(0,0,dw,dh);
const z=opt.zoom,w=dw*z,h=dh*z;
actx.imageSmoothingEnabled=false;
actx.drawImage(fbc,(dw-w)/2,(dh-h)/2,w,h);
dctx.globalCompositeOperation="source-over";dctx.globalAlpha=1;dctx.filter="none";
dctx.drawImage(acc,0,0);
if(opt.glow>.01&&canFilter){
dctx.globalCompositeOperation="lighter";
dctx.filter="blur("+(2.2*opt.glow).toFixed(2)+"px)";dctx.globalAlpha=.55*opt.glow;dctx.drawImage(acc,0,0);
dctx.filter="blur("+(8*opt.glow).toFixed(2)+"px)";dctx.globalAlpha=.34*opt.glow;dctx.drawImage(acc,0,0);
dctx.filter="none";dctx.globalAlpha=1;dctx.globalCompositeOperation="source-over";}
}
let lastT=0;
/* port hud.h: același HUD ca pe OLED (rândul 0..9), ca previzualizarea să fie 1:1 */
function wifiBars(r){return r>=-55?4:r>=-65?3:r>=-75?2:r>=-88?1:0;}
function renderHud(){
const st=S.st||{};
/* microfon (capsulă goală + bară de nivel, ca hud.h) */
COL=1;gline(4,1,5,1);gline(4,6,5,6);gline(3,2,3,5);gline(6,2,6,5);gline(4,7,6,7);px(5,8);
{const lv=Math.min(1,(st.mic_level||0)/2500),lit=Math.max(st.listening||st.mic_on?1:0,Math.round(lv*3));
for(let i=0;i<3;i++){const by=6-i*2;if(i<lit){px(8,by);px(9,by);}else px(8,by);}}
/* wifi */
const bars=(typeof st.rssi==="number"&&S.live)?wifiBars(st.rssi):0, known=S.live&&typeof st.rssi==="number";
for(let i=0;i<4;i++){const hh=2+i*2,bx=116+i*3,by=9-hh;
if(known&&i<bars){for(let k=0;k<hh;k++){px(bx,by+k);px(bx+1,by+k);}}else{for(let k=0;k<hh;k++)px(bx,by+k);}}
/* timer */
if(typeof st.timer_left_s==="number"&&st.timer_left_s>=0){
const m=Math.floor(st.timer_left_s/60),sc=st.timer_left_s%60;
const txt=String(Math.min(99,m)).padStart(2,"0")+":"+String(sc).padStart(2,"0");
gtext(64-((txt.length*6-1)>>1),0,txt);}
/* termic: exclamarea doar la limit/critical (ca hud.h thermometer) */
if(st.cam_state&&st.cam_state!=="ok"){COL=1;grbox(106,1,3,8,1);gdisc(107,9,2);
if(st.cam_state==="limit"||st.cam_state==="critical"){px(107,3);px(107,5);}}
/* puncte "busy" + Zzz (ca hud.h draw()) */
if(st.busy&&!(typeof st.timer_left_s==="number"&&st.timer_left_s>=0)){
const ph=Math.floor(performance.now()/220)%3;
for(let i=0;i<3;i++){const bx=58+i*6;COL=1;if(i===ph)gdisc(bx,4,2);else{px(bx,4);px(bx+1,4);}}}
if(st.away){const o=Math.floor(performance.now()/700)%3;
px(100+o,4+o);px(102+o,4+o);px(101+o,5+o);px(100+o,6+o);px(102+o,6+o);}
}

function loop(ts){
requestAnimationFrame(loop);
if(!visible||document.hidden){lastT=ts;return;}
if(!lastT)lastT=ts;
let dt=(ts-lastT)/1000;lastT=ts;
if(dt>.12)dt=.12;
const compact=tickEyes(ts,dt);
renderEyes(ts,compact);
renderHud();
composite();
frames++;if(ts-fpsT>1000){fps=Math.round(frames*1000/(ts-fpsT));frames=0;fpsT=ts;
$("fpsBadge").textContent=fps+" fps · 128×64";}
}
new IntersectionObserver(es=>{visible=es[0].isIntersecting;},{threshold:.02}).observe(bez);
renderHealth({});           /* placeholders until the first /api/status arrives */

/* banc optic */
let eyesTimer=0,eyesInFlight=false;
function pushEyes(immediate){
if(S.demo||!S.live||!S.online)return;
clearTimeout(eyesTimer);
const send=()=>{
if(eyesInFlight)return;
eyesInFlight=true;
apiOnce("/api/eyes",{method:"POST",headers:{"Content-Type":"application/json"},
body:JSON.stringify({gx:opt.gx,gy:opt.gy,scale:opt.scale,breath:opt.breath,
blink:opt.blink,spark:!!opt.spark,compact:!!opt.compact})},1500).catch(()=>{}).finally(()=>{eyesInFlight=false;});
};
if(immediate)send();
else eyesTimer=setTimeout(send,120);
}
const EYE_PROPS=new Set(["gx","gy","scale","breath","blink"]);
const ranges=[
["rGX","GX",v=>v.toFixed(2),v=>v/100,"gx"],
["rGY","GY",v=>v.toFixed(2),v=>v/100,"gy"],
["rScale","Scale",v=>v.toFixed(2)+"×",v=>v/100,"scale"],
["rBreath","Breath",v=>v.toFixed(2)+"×",v=>v/100,"breath"],
["rBlink","Blink",v=>v.toFixed(2)+"×",v=>v/100,"blink"],
["rGlow","Glow",v=>v.toFixed(2),v=>v/100,"glow"],
["rTrail","Trail",v=>v.toFixed(2),v=>v/100,"trail"],
["rZoom","Zoom",v=>v.toFixed(2)+"×",v=>v/100,"zoom"]];
const rangeUpd=[];
ranges.forEach(([id,key,fmt,map,prop])=>{
const el=$(id),out=$("v"+key);
const upd=fromUser=>{const raw=+el.value,v=map(raw);opt[prop]=v;
el.style.setProperty("--p",((raw-el.min)/(el.max-el.min)*100)+"%");
out.textContent=fmt(v);saveOptics();
if(fromUser&&EYE_PROPS.has(prop))pushEyes(false);};
el.addEventListener("input",()=>upd(true));
rangeUpd.push(()=>{el.value=Math.round(opt[prop]*100);upd(false);});
});
function syncRanges(){rangeUpd.forEach(f=>f());}
/* Luminozitate OLED: plafon persistat în NVS, peste auto-dim (firmware: power.h) */
(function(){
const el=$("rBright"),out=$("vBright");
if(!el)return;
const paint=()=>{const v=+el.value;el.style.setProperty("--p",v+"%");out.textContent=v>=100?"auto":v+"%";};
el.addEventListener("input",paint);
el.addEventListener("change",async()=>{
const v=+el.value;paint();
const r=await post("/api/brightness",{value:v});
if(r&&r.ok)toast("Luminozitate",v>=100?"auto · dimming adaptiv":v+"% aplicat","ok");
});
paint();
})();
const TGS=[["tgGrid","grid"],["tgScan","scan"],["tgAuto","auto"],["tgCursor","cursor"],
["tgSh","sh"],["tgMirror","mirror"],["tgSpark","spark"],["tgCompact","compact"]];
TGS.forEach(([id,k])=>{$(id).addEventListener("click",()=>{opt[k]=!opt[k];syncToggles();saveOptics();
if(k==="spark"||k==="compact")pushEyes(true);});});
function syncToggles(){
TGS.forEach(([id,k])=>$(id).classList.toggle("on",!!opt[k]));
$("ovGrid").classList.toggle("hide",!opt.grid);
$("ovScan").classList.toggle("hide",!opt.scan);
$("tagCtl").textContent=(opt.sh?"SH1106 +2px":"SSD1306")+" · I2C0";
}
$("swatches").innerHTML=Object.entries(PHOS).map(([k,v])=>
'<button class="sw" data-p="'+k+'" style="background:'+v.hex+'" aria-label="'+v.n+'"><span>'+v.n+"</span></button>").join("");
$("swatches").addEventListener("click",e=>{const b=e.target.closest(".sw");if(!b)return;
opt.phos=b.dataset.p;syncSw();saveOptics();});
function syncSw(){document.querySelectorAll(".sw").forEach(b=>b.classList.toggle("on",b.dataset.p===opt.phos));
$("vPhos").textContent=PHOS[opt.phos].n;}
function resetOptics(){opt=Object.assign({},DEF_OPT);syncRanges();syncToggles();syncSw();saveOptics();pushEyes(true);
toast("Banc optic","Parametri readuși la valorile din firmware.","ok");}
function randomize(){
const keys=Object.keys(POSE),m=keys[Math.floor(Math.random()*keys.length)];
opt.scale=+(0.8+Math.random()*.5).toFixed(2);
opt.breath=+(0.5+Math.random()*1.6).toFixed(2);
opt.blink=+(0.5+Math.random()*1.5).toFixed(2);
opt.glow=+(0.3+Math.random()*1.0).toFixed(2);
opt.trail=+(Math.random()*.5).toFixed(2);
opt.phos=Object.keys(PHOS)[Math.floor(Math.random()*4)];
syncRanges();syncSw();saveOptics();pushEyes(true);setMood(m);
toast("Aleator",MLAB[m]+" · fosfor "+PHOS[opt.phos].n,"ok");
}
function exportPng(){
try{const a=document.createElement("a");a.download="deskbot-oled-"+E.mood+".png";
a.href=disp.toDataURL("image/png");a.click();
toast("Export","Cadrul curent a fost salvat ca PNG.","ok");}
catch(e){toast("Export eșuat",e.message,"err");}
}

/* expresii & comenzi */
$("moods").innerHTML=MOODS.map(([m,l],i)=>
'<button class="mood" data-m="'+m+'"><em>'+String(i+1).padStart(2,"0")+"</em>"+l+"</button>").join("");
$("moods").addEventListener("click",e=>{const b=e.target.closest(".mood");if(b)setMood(b.dataset.m);});
/* ordinea = enum AnimId din anim_pack.h */
const ANIMS=["Scanare","Încărcare","WiFi","Puls","Amețeală","Glitch","Somn","Stele","Cucu","Ceas","Alarmă",
"Microfon","Ping","Idee","Muzică","Confetti","Clepsidră","Rotițe","Plictiseală","Ploaie","Val","Numărătoare"];
$("anims").innerHTML=ANIMS.map((l,i)=>'<button class="mood" data-a="'+i+'"><em>'+String(i+1).padStart(2,"0")+"</em>"+l+"</button>").join("");
$("anims").addEventListener("click",e=>{const b=e.target.closest("[data-a]");if(b)post("/api/anim",{id:+b.dataset.a});});
function setMood(m){holdMood(m,9000);post("/api/mood",{mood:m});
log("oled","Expresie: "+MLAB[m]);}
function listen(){wakeUntil=performance.now()+2800;setSub("Hi ESP! Te ascult.");
post("/api/wake",{});log("mic","Ascultare declanșată");toast("Ascultă","Fereastra de microfon este deschisă.","ok");}
async function showIp(){
lastSub="";
const r=await post("/api/show-ip",{});
if(r&&r.text){
holdMood("happy",6000);setSub(r.text);lastSub=r.text;
log("oled","IP: "+r.text);toast("IP pe OLED",r.text,"ok");
}else if(r){
log("oled","IP afișat pe ecran");toast("IP pe OLED","Comandă trimisă.","ok");
}
}
function say(t){lastSub="";post("/api/say",{text:t,mood:t?"happy":"neutral"});setSub(t);
log("oled",t||"Subtitru curățat");if(t)toast("Pe OLED",t.slice(0,60),"ok");}
function sayInput(){const v=$("sayIn").value.trim();if(!v){say("");return;}say(v);$("sayIn").value="";}
function askInput(){const v=$("askIn").value.trim();if(!v)return;$("askIn").value="";quick(v);}
async function quick(t){
lastSub="";
holdMood("think",9000);setSub("Gândesc…");log("ai","→ "+t);
const r=await post("/api/chat",{message:t});
if(!r){releaseMood();setSub("Comanda nu a putut fi trimisă.");return;}
if(r.local&&r.text){
const rm=r.mood&&POSE[r.mood]?r.mood:"neutral";
holdMood(rm,6000);setSub(r.text);lastSub=r.text;
log("ai","← "+r.text,rm==="sad"?"err":"");
toast(rm==="sad"?"Atenție":"Răspuns",r.text,rm==="sad"?"warn":"ok");
}else if(r&&(r.busy||r.ok===false)){
releaseMood();holdMood("think",4000);setSub("Încă răspund la mesajul anterior.");
log("ai","Robot ocupat — mesajul nu a fost suprascris","warn");
toast("Robot ocupat","Mai încearcă peste câteva secunde.","warn");
}
}
$("sayIn").addEventListener("keydown",e=>{if(e.key==="Enter")sayInput();});
$("askIn").addEventListener("keydown",e=>{if(e.key==="Enter")askInput();});

/* telemetrie */
const TILES=[["RSSI","rssi"],["DRAM liber","heap"],["PSRAM liber","psram"],["Bloc contiguu","lrg"],["Cadre/sec","fps"],["Uptime","up"],["Cameră","cam"],["Microfon","mic"]];
$("tele").innerHTML=TILES.map(([n,k])=>
'<div class="tl"><u>'+n+'</u><b id="t_'+k+'">—</b><small id="s_'+k+'"></small>'+
(k==="rssi"?'<canvas class="spark" id="spark" width="200" height="44"></canvas>':"")+"</div>").join("");
function drawSpark(){
const cv=$("spark");if(!cv)return;const c=cv.getContext("2d");
const w=cv.width,h=cv.height;c.clearRect(0,0,w,h);
if(rssiHist.length<2)return;
const min=-90,max=-35;
c.beginPath();
rssiHist.forEach((v,i)=>{const x=i/(rssiHist.length-1)*w,y=h-((v-min)/(max-min))*h;
i?c.lineTo(x,y):c.moveTo(x,y);});
c.strokeStyle="#4dc994";c.lineWidth=2;c.lineJoin="round";c.stroke();
c.lineTo(w,h);c.lineTo(0,h);c.closePath();
c.fillStyle="rgba(77,201,148,.18)";c.fill();
}
function pct(free,total){return total>0?Math.max(0,Math.min(100,Math.round(free/total*100))):0;}
function setBar(id,p,cls){
const el=$(id);if(!el)return;el.style.width=Math.max(2,p)+"%";
el.className=cls||"";
}
function renderHealth(s){
const dp=pct(s.free_heap||0,s.total_heap||0),pp=pct(s.free_psram||0,s.total_psram||0);
setBar("barDram",dp,dp<15?"err":dp<30?"warn":"");
$("txtDram").textContent=kb(s.free_heap||0)+" / "+kb(s.total_heap||0);
setBar("barPsram",pp,pp<10?"err":pp<25?"warn":"");
$("txtPsram").textContent=kb(s.free_psram||0)+" / "+kb(s.total_psram||0);
const t=(typeof s.soc_temp_c==="number")?s.soc_temp_c:null;
setBar("barTemp",t===null?0:Math.max(2,Math.min(100,(t/90)*100)),
t!==null&&t>72?"err":t!==null&&t>62?"warn":"");
$("txtTemp").textContent=t===null?"fără senzor":t.toFixed(1)+" °C";
const br=s.brightness||0;
setBar("barOled",Math.round(br/255*100),br<40?"warn":"");
$("txtOled").textContent=br?Math.round(br/255*100)+"%":"auto";
const st=[["ui",s.stack_ui],["mic",s.stack_mic],["ask",s.stack_ask],["cam",s.stack_cam],["soc",s.stack_thermal]];
$("stacks").innerHTML=st.map(([n,v])=>{
v=v||0;const cls=v&&v<1024?"err":v&&v<2048?"warn":"";
const shown=v?(v>=1024?(v/1024).toFixed(1)+"K":v+"B"):"—";
return '<div class="stk '+cls+'"><u>'+n+'</u><b>'+shown+'</b></div>';}).join("");
$("healthMeta").textContent=(s.fps||0)+" fps · "+(s.frames_skipped||0)+" skip";
}

function renderStatus(s){
rssiHist.push(s.rssi||-90);if(rssiHist.length>60)rssiHist.shift();drawSpark();
$("t_rssi").textContent=(s.rssi||0)+" dBm";
$("s_rssi").textContent=s.rssi>=-67?"excelent":s.rssi>=-80?"utilizabil":"slab";
$("t_heap").textContent=kb(s.free_heap||0);$("s_heap").textContent="max "+kb(s.largest_heap||0);
$("t_psram").textContent=kb(s.free_psram||0);$("s_psram").textContent="din "+kb(s.total_psram||0);
$("t_lrg").textContent=kb(s.largest_psram||s.largest_heap||0);$("s_lrg").textContent="PSRAM max";
$("t_fps").textContent=(s.fps||0)+" fps";
$("s_fps").textContent=s.brightness?("OLED "+s.brightness+"/255"):"randare";
const u=s.uptime_s||0;
$("t_up").textContent=Math.floor(u/60)+"m "+(u%60)+"s";$("s_up").textContent="de la boot";
$("t_cam").textContent=!s.cam_ok?"OFF":s.cam_sleeping?"STBY":"ON";
$("s_cam").textContent=["eco","doar poză","continuu"][s.cam_mode||0];
$("t_mic").textContent=s.mic_ok?(s.listening?"REC":"OK"):"OFF";
$("s_mic").textContent=["Hi ESP","BOOT","mereu"][s.wake_mode||0];
$("kIp").textContent=s.ip||"—";$("kMdns").textContent=s.mdns||"—";
$("kSsid").textContent=(s.ssid||"—")+" · "+(s.rssi||0);
$("kWake").textContent=["WakeNet","Buton BOOT","Mereu"][s.wake_mode||0];
$("kUp").textContent=Math.floor(u/60)+"m "+(u%60)+"s";
$("kWorker").textContent=s.ask_worker_ok?"activ 16 KB":"indisponibil";
$("keyG").textContent=s.has_groq?"salvată":"lipsă";
$("keyM").textContent=s.has_gemini?"salvată":"lipsă";
$("provNow").textContent=s.ai_provider||"auto";
$("macNow").textContent=s.has_mac?"configurat":"nesetat";
$("nGroq").className="node "+(s.has_groq?"ok":"no");
$("nGem").className="node "+(s.has_gemini?"ok":"no");
camVf=!!s.cam_vflip;camHm=!!s.cam_hmirror;applyCamFx();
$("vfBtn").classList.toggle("on",camVf);$("hmBtn").classList.toggle("on",camHm);
const cm=s.cam_mode||0;
document.querySelectorAll(".mode").forEach(b=>b.classList.toggle("on",+b.dataset.m===cm));
$("camModeTag").textContent=["ECO","DOAR POZĂ","CONTINUU"][cm];
$("camBadge").textContent=!s.cam_ok?"cameră indisponibilă":s.cam_sleeping?"standby 0x3008":"activ 10 MHz";
$("camBadge").className="badge "+(!s.cam_ok?"b-no":s.cam_sleeping?"b-ok":"b-w");

/* thermal block */
const ts=s.cam_state||null;
const socT=(typeof s.soc_temp_c==="number")?s.soc_temp_c:null;
const activeMs=(typeof s.cam_active_ms_60s==="number")?s.cam_active_ms_60s:null;
const duty=activeMs!==null?Math.min(100,Math.round(activeMs/600)):(cm===1?0:cm===2?100:5);
$("dutyVal").textContent=duty+"%";
$("dutyBar").style.width=Math.max(2,duty)+"%";
$("dutyBar").style.background=
ts==="critical"?"linear-gradient(90deg,var(--err),var(--err))":
ts==="limit"?"linear-gradient(90deg,var(--err),var(--warn))":
cm===2?"linear-gradient(90deg,var(--warn),var(--err))":
"linear-gradient(90deg,var(--ok),var(--ok-hi))";
const modeText=cm===1?"Doar poză: senzor în standby permanent, pornește doar la captură sau vision. Cel mai rece.":
cm===2?"Continuu: presence la ~2 fps, fără standby. Cel mai cald — folosește-l doar la nevoie.":
"Eco: standby 0x3008 între verificări, ~5% timp activ. Recomandat implicit.";
let extra="";
if(socT!==null)extra+=" SoC "+socT.toFixed(1)+" °C.";
if(activeMs!==null)extra+=" Activ "+activeMs+" ms / 60 s.";
if(ts==="warn")extra+=" ⚠ Buget înjumătățit.";
if(ts==="limit")extra+=" 🛑 Cameră forțată în standby.";
if(ts==="critical")extra+=" 🔥 Critic — răcire necesară!";
$("thermalNote").textContent=modeText+extra;

const bEl=$("kBehavior");
if(bEl)bEl.textContent=({idle:"Așteaptă",attention:"Privire activă",listening:"Ascultă",
thinking:"Gândește",paused:"Pauză"}[s.behavior]||"—");

$("pX").textContent=(s.pres_x>=0?"+":"")+(s.pres_x||0).toFixed(2);
$("pY").textContent=(s.pres_y>=0?"+":"")+(s.pres_y||0).toFixed(2);
$("pDiff").textContent=s.pres_diff||0;$("pFrames").textContent=s.pres_frames||0;
$("presMeta").textContent=!s.cam_ok?"offline":cm===1?"oprit (doar poză)":s.moving?"mișcare":s.away?"plecat → sleepy":"prezent";
drawHeat(s);
renderHealth(s);
if(wasBusy&&!s.busy)releaseMood();
wasBusy=!!s.busy;
if(s.sub_on&&s.subtitle&&s.subtitle!==lastSub){lastSub=s.subtitle;setSub(s.subtitle);}
else if(!s.sub_on){lastSub="";}
renderAudit(s);
if(typeof paint==="function")paint();
}
const heat=$("heat"),hctx=heat.getContext("2d");
function ramp(v){
const stops=[[10,18,22],[18,65,79],[53,214,255],[198,255,79],[255,176,32]];
const t=clamp(v,0,1)*(stops.length-1),i=Math.floor(t),f=t-i;
const a=stops[i],b=stops[Math.min(i+1,stops.length-1)];
return[a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f,a[2]+(b[2]-a[2])*f];
}
function drawHeat(s){
const cw=heat.width/16,ch=heat.height/12;
const cx=((s.pres_x||0)+1)/2*15,cy=((s.pres_y||0)+1)/2*11;
const amp=clamp((s.pres_diff||0)/110,0,1)*(s.moving?1:.22);
hctx.fillStyle="#03080b";hctx.fillRect(0,0,heat.width,heat.height);
for(let y=0;y<12;y++)for(let x=0;x<16;x++){
const d2=(x-cx)*(x-cx)+(y-cy)*(y-cy);
const v=amp*Math.exp(-d2/9)+(s.pres_ok?Math.random()*.045:0);
const c=ramp(v);
hctx.fillStyle="rgb("+(c[0]|0)+","+(c[1]|0)+","+(c[2]|0)+")";
hctx.fillRect(x*cw+1,y*ch+1,cw-2,ch-2);}
hctx.strokeStyle="rgba(255,255,255,.35)";hctx.lineWidth=1.5;
hctx.beginPath();hctx.arc((cx+.5)*cw,(cy+.5)*ch,7,0,Math.PI*2);hctx.stroke();
}

/* cameră */
const MODES=[["Eco","standby între cadre · ~5%",8,"linear-gradient(90deg,#4dc994,#62d5a4)"],
["Doar poză","standby permanent · 0% activ",2,"linear-gradient(90deg,#5b9bd9,#4dc994)"],
["Continuu","10 MHz · presence ~2 fps",100,"linear-gradient(90deg,#e0b567,#e85558)"]];
$("modes").innerHTML=MODES.map(([n,d,p,g],i)=>
'<button class="mode" data-m="'+i+'"><b>'+n+'</b><small>'+d+'</small><span class="bar"><i style="width:'+p+'%;background:'+g+'"></i></span></button>').join("");
$("modes").addEventListener("click",e=>{const b=e.target.closest(".mode");if(!b)return;
const m=+b.dataset.m;post("/api/cam-mode",{mode:m});
log("cam","Mod: "+MODES[m][0]);toast("Cameră",MODES[m][0]+" · "+MODES[m][1],"ok");});
function applyCamFx(){
const t="rotate("+camRot+"deg) scale("+(camRot%180?.75:1)+")";
const f=camInv?"invert(1) contrast(1.1)":"none";
[$("camImg"),$("camDemo")].forEach(el=>{el.style.transform=t;el.style.filter=f;});
$("rotBtn").textContent="Rot "+camRot+"°";$("rotBtn").classList.toggle("on",camRot!==0);
$("invBtn").classList.toggle("on",camInv);
}
function rotCam(){camRot=(camRot+90)%360;applyCamFx();}
function invCam(){camInv=!camInv;applyCamFx();}
async function flipCam(k){
const nv=k==="vf"?!camVf:camVf,nh=k==="hm"?!camHm:camHm;
const r=await post("/api/cam-flip",{vflip:nv,hmirror:nh});
if(r){camVf=nv;camHm=nh;applyCamFx();
$("vfBtn").classList.toggle("on",camVf);$("hmBtn").classList.toggle("on",camHm);
log("cam","Flip V="+(nv?1:0)+" H="+(nh?1:0));}
}
function demoFrame(){
const cv=$("camDemo"),c=cv.getContext("2d"),w=cv.width,h=cv.height;
const g=c.createLinearGradient(0,0,w,h);
g.addColorStop(0,"#071a22");g.addColorStop(.55,"#0b2b36");g.addColorStop(1,"#04121a");
c.fillStyle=g;c.fillRect(0,0,w,h);
c.fillStyle="rgba(91,155,217,.14)";c.fillRect(w*.06,h*.1,w*.3,h*.42);
c.fillStyle="rgba(77,201,148,.10)";c.fillRect(w*.62,h*.14,w*.3,h*.3);
c.fillStyle="#0a2029";c.fillRect(0,h*.68,w,h*.32);
c.fillStyle="#123240";c.fillRect(w*.42,h*.5,w*.26,h*.2);
const px2=(D.x+1)/2*w,py=(D.y+1)/2*h*.5+h*.24;
const rg=c.createRadialGradient(px2,py,4,px2,py,150);
rg.addColorStop(0,"rgba(224,181,103,.75)");rg.addColorStop(.45,"rgba(232,85,88,.28)");rg.addColorStop(1,"rgba(0,0,0,0)");
c.fillStyle=rg;c.beginPath();c.ellipse(px2,py,86,132,0,0,Math.PI*2);c.fill();
c.globalAlpha=.09;
for(let i=0;i<2600;i++){c.fillStyle=Math.random()>.5?"#fff":"#000";c.fillRect(Math.random()*w,Math.random()*h,2,2);}
c.globalAlpha=.12;c.strokeStyle="rgba(77,201,148,.35)";c.lineWidth=2;
for(let i=1;i<16;i++){c.beginPath();c.moveTo(i*w/16,0);c.lineTo(i*w/16,h);c.stroke();}
for(let i=1;i<12;i++){c.beginPath();c.moveTo(0,i*h/12);c.lineTo(w,i*h/12);c.stroke();}
c.globalAlpha=1;
c.fillStyle="rgba(200,235,245,.75)";c.font="600 20px ui-monospace,monospace";
c.fillText("DEMO SENSOR · 800x600",26,h-26);
return cv;
}
/* The camera has a thermal duty budget of 12 s per 60 s (thermal.cpp); one
   capture costs ~0.8 s of it (wake-up + frame + decode), so a live loop may ask
   for at most ~15 frames a minute. Polling faster used to spend the budget in
   ~15 s and then throw an error toast on every attempt. Eco/photo modes: 4.5 s
   apart. Continuous mode (cam_mode 2) is accounted separately (5-minute cap). */
const LIVE_CAM_ECO_MS=4500,LIVE_CAM_CONT_MS=1200;
let camCoolUntil=0,camObjUrl="",camCoolTold=false;
function liveCamInterval(){
const m=(S.st&&typeof S.st.cam_mode==="number")?S.st.cam_mode:0;
return m===2?LIVE_CAM_CONT_MS:LIVE_CAM_ECO_MS;}
async function capture(pendingDeadline=0){
$("camPh").style.display="none";
if(S.demo||!S.live||!S.online){
if(S.demo){const cv=demoFrame();cv.style.display="block";$("camImg").style.display="none";applyCamFx();
$("camTime").textContent=new Date().toLocaleTimeString("ro-RO");$("camStamp").textContent="cadru simulat";}
else{$("camStamp").textContent="robot offline — fără cadru";toast("Camera","Robotul nu răspunde.","warn");}
return;}
const now=Date.now(),deadline=pendingDeadline||now+8000;
if(now>=deadline)throw new Error("capture timeout");
if(now<camCoolUntil){$("camStamp").textContent="camera se răcește ("+Math.ceil((camCoolUntil-now)/1000)+"s)";return;}
const im=$("camImg");
$("camStamp").textContent="se capturează…";
try{
const requestMs=Math.max(1000,Math.min(8000,deadline-now));
const r=await apiOnce("/api/cam?t="+now,null,requestMs);   /* apiOnce() adds S.base — never double it */
if(r.status===202){
const wait=Math.min(2000,Math.max(250,parseInt(r.headers.get("Retry-After")||"1",10)*1000||750));
await new Promise(resolve=>setTimeout(resolve,wait));
return await capture(deadline);
}
if(r.status===429||r.status===503){
/* The robot refused on purpose (thermal guard): honour Retry-After and stay
   quiet — one toast per cooldown at most, never one per attempt. */
const wait=Math.min(300,Math.max(3,parseInt(r.headers.get("Retry-After")||"6",10)||6));
camCoolUntil=Date.now()+wait*1000;
$("camStamp").textContent="camera se răcește ("+wait+"s)";
if(!camCoolTold){camCoolTold=true;toast("Camera","Buget termic atins — revin automat în "+wait+" s.","warn");setTimeout(()=>{camCoolTold=false;},wait*1000);}
return;
}
if(!r.ok)throw new Error("HTTP "+r.status);
const b=await r.blob();
if(!/^image\//.test(b.type||""))throw new Error("răspuns ne-JPEG");
const old=camObjUrl;camObjUrl=URL.createObjectURL(b);
im.onload=()=>{im.style.display="block";$("camDemo").style.display="none";
$("camTime").textContent=new Date().toLocaleTimeString("ro-RO");$("camStamp").textContent="SVGA · JPEG";
if(old)URL.revokeObjectURL(old);};
im.onerror=()=>{if(old)URL.revokeObjectURL(old);};
im.src=camObjUrl;
}catch(e){
im.style.display="none";$("camPh").style.display="grid";
$("camStamp").textContent="captură eșuată";toast("Cameră","Nu am primit cadru JPEG.","err");
}
}
async function liveCamTick(){
if(!liveCam)return;
if(!document.hidden){try{await capture();}catch(e){}}
if(!liveCam)return;
const wait=Math.max(600,liveCamInterval(),camCoolUntil-Date.now());
liveTimer=setTimeout(liveCamTick,wait);
}
function toggleLive(){
liveCam=!liveCam;$("liveBtn").classList.toggle("on",liveCam);
$("camRec").style.display=liveCam?"flex":"none";
clearTimeout(liveTimer);
if(liveCam){liveCamTick();
toast("Live","O captură la ~4.5 s (mod Eco), cât permite bugetul termic al camerei.","warn");}
}

/* creier */
const PROVS=[["auto","Auto"],["groq","Groq"],["gemini","Gemini"]];
$("provSeg").innerHTML=PROVS.map(([v,l])=>'<button class="btn sm" data-p="'+v+'">'+l+"</button>").join("");
$("provSeg").addEventListener("click",e=>{const b=e.target.closest("[data-p]");if(!b)return;
S.prov=b.dataset.p;syncProv();fillSelects();});
function syncProv(){document.querySelectorAll("#provSeg [data-p]").forEach(b=>b.classList.toggle("on",b.dataset.p===S.prov));}
const DEFCAT={groq:["openai/gpt-oss-120b","openai/gpt-oss-20b","qwen/qwen3.8-27b"],
gemini:["gemini-3.8-flash","gemini-3.5-flash-lite"]};
S.cat={groq:DEFCAT.groq.slice(),gemini:DEFCAT.gemini.slice()};
function fillSelects(){
[["selChat",S.model],["selVis",S.vis]].forEach(([id,cur])=>{
const sel=$(id);let h='<option value="">Auto (implicit firmware)</option>';
const grp=(lab,arr)=>{if(!arr.length)return;
h+='<optgroup label="'+lab+'">'+arr.map(m=>'<option value="'+esc(m)+'">'+esc(m)+"</option>").join("")+"</optgroup>";};
if(S.prov!=="gemini")grp("Groq",S.cat.groq);
if(S.prov!=="groq")grp("Gemini",S.cat.gemini);
const all=S.prov==="groq"?S.cat.groq:S.prov==="gemini"?S.cat.gemini:S.cat.groq.concat(S.cat.gemini);
if(cur&&all.indexOf(cur)<0)h+='<option value="'+esc(cur)+'">'+esc(cur)+" (activ)</option>";
sel.innerHTML=h;sel.value=cur||"";});
}
async function loadModels(user){
const b=$("loadBtn");b.disabled=true;b.textContent="Se încarcă…";
try{
if(S.live&&S.online){
const r=await api("/api/models");if(!r.ok)throw new Error("HTTP "+r.status);
const d=await r.json();
if(Array.isArray(d.groq)&&d.groq.length)S.cat.groq=d.groq;
if(Array.isArray(d.gemini)&&d.gemini.length)S.cat.gemini=d.gemini;
S.prov=d.provider||"auto";S.model=d.model||"";S.vis=d.vis_model||"";
S.fetched=!!(d.fetched_groq||d.fetched_gemini);
}else{await new Promise(r=>setTimeout(r,550));S.fetched=false;}
syncProv();fillSelects();
$("catBadge").textContent=(S.fetched?"catalog live · ":"catalog implicit · ")+S.cat.groq.length+" Groq / "+S.cat.gemini.length+" Gemini";
$("catBadge").className="badge "+(S.fetched?"b-ok":"b-i");
if(user){toast("Catalog",S.cat.groq.length+" modele Groq, "+S.cat.gemini.length+" Gemini.","ok");
log("ai","Catalog reîncărcat");}
}catch(e){
$("catBadge").textContent="catalog indisponibil";$("catBadge").className="badge b-no";
if(user)toast("Catalog eșuat",e.message,"err");
}finally{b.disabled=false;b.textContent="Încarcă catalogul";}
}
async function applyModel(){
const model=$("custChat").value.trim()||$("selChat").value;
const vis=$("custVis").value.trim()||$("selVis").value;
const r=await post("/api/model",{provider:S.prov,model:model,vis_model:vis});
if(r){S.model=model;S.vis=vis;fillSelects();
$("modelNote").textContent="Activ: "+(model||"auto")+" · vision "+(vis||"auto")+" · provider "+S.prov+". Scris în NVS, fără repornire.";
log("ai","Model: "+(model||"auto")+" ("+S.prov+")");toast("Model aplicat",(model||"auto")+" · "+S.prov,"ok");}
}
$("tagChips").innerHTML=MOODS.map(([m])=>'<button class="btn sm" data-mood="'+m+'">['+m+"]</button>").join("");
$("tagChips").addEventListener("click",e=>{const b=e.target.closest("[data-mood]");if(b)setMood(b.dataset.mood);});

/* pini */
$("camPins").innerHTML=CAMLBL.map((l,i)=>
'<div><label>'+l+'</label><input id="cp'+i+'" type="number" inputmode="numeric"></div>').join("");
function forbid(p){
if(p===-1)return null;                              /* -1 = pin nefolosit (ca config.h) */
if(!Number.isInteger(p)||p<1||p>48)return "GPIO "+p+" în afara intervalului 1–48";
if(p>=26&&p<=37)return "GPIO "+p+" rezervat Flash / Octal PSRAM";
if(p===19||p===20)return "GPIO "+p+" USB D-/D+";
if(p===43||p===44)return "GPIO "+p+" UART0 (serial)";
if(p===45||p===46)return "GPIO "+p+" strapping (interzis la boot)";
return null;}
const parseList=s=>String(s||"").split(",").map(x=>x.trim()).filter(Boolean).map(Number);
function readPins(){
const cam=CAMLBL.map((_,i)=>parseInt($("cp"+i).value,10));
$("pCamRaw").value=cam.map(n=>isNaN(n)?0:n).join(",");
return{sda:+$("pSda").value,scl:+$("pScl").value,sck:+$("pSck").value,ws:+$("pWs").value,sd:+$("pSd").value,
sh1106:+$("pSh").value,wake:+$("pWake").value,mirror:+$("pMirror").value,cam_mode:+$("pCamMode").value,
low:$("pLow").value,high:$("pHigh").value,mac:$("pMac").value,cam:cam,
ssid:$("pSsid").value,aiprov:$("pProv").value,aimodel:$("pAiModel").value,wxcity:$("pWxCity").value};}
function fillPins(c){
$("pSda").value=c.sda;$("pScl").value=c.scl;$("pSck").value=c.sck;$("pWs").value=c.ws;$("pSd").value=c.sd;
$("pSh").value=String(c.sh1106||0);$("pWake").value=String(c.wake||0);$("pMirror").value=String(c.mirror||0);
$("pCamMode").value=String(c.cam_mode||0);$("pLow").value=c.low_pins||"";$("pHigh").value=c.high_pins||"";
$("pMac").value=c.mac||"";$("pSsid").value=c.ssid||"";$("pProv").value=c.ai_provider||"auto";
$("pAiModel").value=c.ai_model||"";$("pWxCity").value=c.wx_city||"Chisinau";
const cp=parseList(c.cam_pins||DEFCAM);
CAMLBL.forEach((_,i)=>{$("cp"+i).value=cp[i]!=null?cp[i]:0;});
renderPins();}
function defaultsPins(){fillPins({sda:41,scl:42,sck:1,ws:2,sd:14,sh1106:0,wake:0,mirror:0,cam_mode:0,
low_pins:"47,21",high_pins:"3",mac:"",ssid:"",ai_provider:"auto",ai_model:"",wx_city:"Chisinau",cam_pins:DEFCAM});
toast("Implicit","Valorile din config.c au fost restaurate în formular.","warn");}
async function loadCfg(user){
try{
if(S.demo){S.cfg=Object.assign({},DEMO_CFG);}
else if(S.live&&S.online){const r=await api("/api/config");if(!r.ok)throw new Error("HTTP "+r.status);S.cfg=await r.json();}
else{ /* offline: keep compiled defaults, never demo values over the real form */
if(user)toast("Robot offline","Configurația reală nu poate fi citită acum.","err");
S.cfg=Object.assign({},NEUTRAL_CFG);}
fillPins(S.cfg);
S.prov=S.cfg.ai_provider||"auto";S.model=S.cfg.ai_model||"";S.vis=S.cfg.vis_model||"";
syncProv();fillSelects();
if(user&&S.online)toast("NVS","Configurație recitită din robot.","ok");
}catch(e){if(user)toast("Citire NVS eșuată",e.message,"err");}
}
function renderPins(){
const c=readPins(),used=new Map(),errs=[],warns=[];
const reg=(p,l)=>{const f=forbid(p);if(f)errs.push(l+": "+f);
if(Number.isInteger(p)&&p>=0){const a=used.get(p)||[];a.push(l);used.set(p,a);}};
reg(c.sda,"OLED SDA");reg(c.scl,"OLED SCL");reg(c.sck,"Mic SCK");reg(c.ws,"Mic WS");reg(c.sd,"Mic SD");
parseList(c.low).forEach(p=>reg(p,"LOW"));parseList(c.high).forEach(p=>reg(p,"HIGH"));
c.cam.forEach((p,i)=>reg(p,CAMLBL[i]));
used.forEach((o,p)=>{if(o.length>1)errs.push("Conflict GPIO "+p+": "+o.join(" și "));});
const mraw=c.mac.trim();
if(mraw&&!(/^[0-9a-fA-F:\-.\s]+$/.test(mraw)&&/^[0-9a-fA-F]{12}$/.test(mraw.replace(/[:\-.\s]/g,""))))warns.push("MAC invalid (12 cifre hex, separator „:” sau „-”).");
const al=$("pinAlert");al.className="alert "+(errs.length?"err":warns.length?"warn":"ok");
$("pinAlertT").textContent=errs.length?errs.length+" erori de pini":warns.length?"Valid cu avertisment":"Configurație validă — niciun conflict GPIO";
$("pinAlertL").innerHTML=errs.concat(warns).map(x=>"<li>"+esc(x)+"</li>").join("");
$("saveBtn").disabled=errs.length>0;
let g="";
for(let p=1;p<=48;p++){
const own=used.get(p)||[],f=forbid(p),cf=own.length>1||(own.length>0&&!!f);
const cls=cf?"err":f?"rsv":own.length?"use":"";
const short=cf?"ERR":f?"RSV":own[0]?own[0].replace("OLED ","").replace("Mic ",""):"—";
g+='<div class="gp '+cls+'" title="'+esc(f||own.join(", ")||("GPIO "+p+" liber"))+'"><b>'+p+"</b><small>"+esc(short)+"</small></div>";}
$("gpio").innerHTML=g;
$("json").textContent=JSON.stringify({ssid:c.ssid,mac:c.mac,wake:c.wake,sh1106:c.sh1106,mirror:c.mirror,
cammode:c.cam_mode,aiprov:c.aiprov,aimodel:c.aimodel,wxcity:c.wxcity,sda:c.sda,scl:c.scl,sck:c.sck,ws:c.ws,sd:c.sd,
lowpins:c.low,highpins:c.high,campins:$("pCamRaw").value},null,2);
}
$("pinForm").addEventListener("input",renderPins);
$("pinForm").addEventListener("change",renderPins);
$("pinForm").addEventListener("submit",e=>{
if(S.demo||!S.live||!S.online){e.preventDefault();toast("Neconectat","Nu există robot conectat — setările nu au fost scrise în NVS.","warn");
log("nvs","Salvare blocată: robot offline","err");return;}
$("pinForm").action=(S.base||"")+"/save";
log("nvs","Salvare NVS + repornire");
toast("Se salvează","Robotul repornește în ~1 s pentru a aplica pinii.","warn");
});
function copyJson(){
const t=$("json").textContent;
const done=()=>{$("copyBtn").textContent="Copiat";setTimeout(()=>$("copyBtn").textContent="Copiază",1500);
toast("Clipboard","JSON NVS copiat.","ok");};
const fallback=()=>{const ta=document.createElement("textarea");ta.value=t;ta.style.position="fixed";ta.style.opacity="0";
document.body.appendChild(ta);ta.select();
try{document.execCommand("copy");done();}catch(err){toast("Clipboard","Copiere blocată de browser.","err");}
ta.remove();};
if(navigator.clipboard&&window.isSecureContext)navigator.clipboard.writeText(t).then(done,fallback);
else fallback();
}

/* audit */
$("partBody").innerHTML=PARTS.map(p=>
"<tr><td>"+p[0]+'</td><td style="color:var(--tx-2)">'+p[1]+'</td><td style="color:var(--tx-2)">'+p[2]+
'</td><td class="hl">'+p[3]+'</td><td class="r">'+p[4]+"</td></tr>").join("");
$("eps").innerHTML=EPS.map(([r,d])=>'<div class="ep"><b>'+esc(r)+"</b><span>"+esc(d)+"</span></div>").join("");
function renderAudit(s){
const fh=s.free_heap||0,th=s.total_heap||1,mh=s.min_heap||0,lh=s.largest_heap||0;
const fp=s.free_psram||0,tp=s.total_psram||1,mp=s.min_psram||0,lp=s.largest_psram||0;
const hp=clamp(Math.round((th-fh)/th*100),0,100),pp=clamp(Math.round((tp-fp)/tp*100),0,100);
const frag=fh>0?clamp(Math.round((1-lh/fh)*100),0,100):0;
$("heapTs").textContent=new Date().toLocaleTimeString("ro-RO");
$("hFree").textContent=kb(fh);$("hPct").textContent=hp+"% utilizat";
$("hBar").style.width=hp+"%";
$("hBar").style.background=fh<32768?"linear-gradient(90deg,var(--err),var(--err))":
fh<65536?"linear-gradient(90deg,var(--warn),var(--err))":"linear-gradient(90deg,var(--ok),var(--ok-hi))";
$("hTot").textContent=kb(fh)+" / "+kb(th);$("hMin").textContent=kb(mh);
$("hMax").textContent=kb(lh);$("hFrag").textContent=frag+"%";
$("pFree").textContent=kb(fp);$("pPct").textContent=pp+"% utilizat";
$("pBar").style.width=pp+"%";$("pTot").textContent=kb(fp)+" / "+kb(tp);
$("pMin").textContent=kb(mp);$("pMax").textContent=kb(lp);$("pUse").textContent=pp+"%";
const rr=s.reset_reason||0,bad=[4,5,6,7,9].indexOf(rr)>=0;
$("resetInfo").textContent="reset: "+(RESETS[rr]||rr)+(s.last_stage?" · etapă "+s.last_stage:"");
const items=[];const add=(k,t,d,f)=>items.push({k,t,d,f});
if(fh<32768||lh<20480)add("err","Heap intern critic","Liber "+kb(fh)+", bloc maxim "+kb(lh)+". Risc de eșec la TLS / cJSON.","main.cpp");
else if(fh<65536||lh<32768)add("warn","Heap intern moderat","Liber "+kb(fh)+", bloc maxim "+kb(lh)+", minim istoric "+kb(mh)+".","main.cpp");
else add("ok","Heap intern sănătos","Liber "+kb(fh)+", bloc maxim "+kb(lh)+", minim istoric "+kb(mh)+".","main.cpp");
if(tp>=4*1048576&&fp>=1048576)add("ok","Octal PSRAM activ",kb(fp)+" liber din "+kb(tp)+". Framebuffer-ul camerei și PCM-ul audio trăiesc aici.","esp_psram");
else add("warn","PSRAM scăzut",kb(fp)+" liber din "+kb(tp)+". Verifică CONFIG_SPIRAM_MODE_OCT.","sdkconfig.defaults");
add(s.ask_worker_ok?"ok":"err",s.ask_worker_ok?"Worker AI persistent":"Worker AI lipsă",
s.ask_worker_ok?"Task de 16 KB pre-alocat la boot: întrebările nu mai pot eșua cu „Memorie insuficientă”.":"Alocarea task-ului ask a eșuat la pornire.","main.cpp");
add(s.cam_ok?"ok":"warn",s.cam_ok?"OV5640 inițializat":"Cameră indisponibilă",
s.cam_ok?"XCLK 10 MHz · standby 0x3008 "+(s.cam_sleeping?"activ":"oprit")+" · flip V="+(s.cam_vflip?1:0)+" H="+(s.cam_hmirror?1:0)+".":"Verifică cei 14 pini DVP și alimentarea.","cam.c");
const prOk=s.pres_ok&&(s.pres_frames||0)>0;
add(s.cam_mode===1||prOk?"ok":"warn",s.cam_mode===1?"Presence oprit (doar poză)":prOk?"Presence activ":"Presence fără cadre",
s.cam_mode===1?"Senzorul rămâne în standby până la captură.":prOk?(s.pres_frames||0)+" cadre decodate · diff "+(s.pres_diff||0)+" · "+(s.moving?"mișcare":s.away?"plecat":"prezent")+".":"fmt2rgb888 nu a produs încă cadre QQVGA valide.","cam.c");
add(s.mic_ok?"ok":"warn",s.mic_ok?"Microfon I2S activ":"Eroare I2S",
"SCK/WS/SD · mod "+["WakeNet Hi ESP (core 1)","Buton BOOT","mereu ascult"][s.wake_mode||0]+". Fără ieșire audio.","audio.c");
const rs=s.rssi||-100;
add(rs>=-70?"ok":rs>=-82?"warn":"err","WiFi "+rs+" dBm",(s.ssid||"—")+" · "+(s.ip||"—")+" · http://"+(s.mdns||"deskbot.local"),"net.c");
add(bad?"warn":"ok","Motiv reset: "+(RESETS[rr]||rr),(s.last_stage?"Ultima etapă RTC: "+s.last_stage:"Fără etapă de crash înregistrată.")+(bad?" · verifică alimentarea și watchdog-ul.":""),"esp_reset_reason");
add(s.has_groq||s.has_gemini?"ok":"warn","Chei AI","Groq "+(s.has_groq?"✓":"—")+" · Gemini "+(s.has_gemini?"✓":"—")+" · provider "+(s.ai_provider||"auto")+" · chat "+(s.ai_model||"auto")+" · vision "+(s.vis_model||"auto"),"ai.cpp");
add("info","Fără ieșire audio","Hardware-ul nu conține difuzor, DAC sau I2S TX. Feedback exclusiv vizual.","eyes.h");

/* new: OTA + thermal diagnostics */
add(s.ota_pending?"warn":"ok",s.ota_pending?"OTA pending verify":"OTA sănătos",
s.ota_pending?"Firmware nou pending — rollback automat dacă nu se confirmă (max 4 min).":"Rulează din slotul confirmat. Update-urile se scriu în slotul inactiv.","ota.cpp");
const ts2=s.cam_state||"ok";
const socT2=(typeof s.soc_temp_c==="number")?s.soc_temp_c.toFixed(1)+" °C":"n/a";
add(ts2==="critical"?"err":ts2==="limit"?"warn":"ok","Thermal "+ts2+" · SoC "+socT2,
"Duty "+(s.cam_active_ms_60s||0)+" ms / 60 s · cam_mode "+(s.cam_mode||0)+". Guard aplică limite la 65 / 75 / 79 °C.","thermal.cpp");

const ok=items.filter(i=>i.k==="ok").length,wn=items.filter(i=>i.k==="warn").length,er=items.filter(i=>i.k==="err").length;
$("auditSum").textContent=ok+" ok · "+wn+" atenție · "+er+" erori";
$("auditSum").className="badge "+(er?"b-no":wn?"b-w":"b-ok");
const CL={ok:"b-ok",warn:"b-w",err:"b-no",info:"b-i"},TX={ok:"OK",warn:"ATENȚIE",err:"EROARE",info:"INFO"};
$("diag").innerHTML=items.map(i=>
'<div class="di"><span class="badge bdg '+CL[i.k]+'">'+TX[i.k]+'</span><div style="min-width:0"><b>'+esc(i.t)+
"</b><p>"+esc(i.d)+"</p><code>"+esc(i.f)+"</code></div></div>").join("");

const opEl=$("otaPending");
if(opEl)opEl.textContent=s.ota_pending?"⚠ pending verify":"idle";
}
function toggleReboot(v){$("rebBox").classList.toggle("on",v);}
async function doReboot(){
toggleReboot(false);
if(!S.live||!S.online){toast("Robot offline","Nu există robot de repornit.","warn");return;}
try{await api("/api/reboot",{method:"POST"});}catch(e){}
toast("Repornire","Robotul revine în ~6 secunde.","warn");log("sys","Reboot cerut");
setTimeout(poll,6500);
}

/* OTA upload */
async function doOta(){
const token=$("otaToken").value.trim();
const file=$("otaFile").files[0];
if(!token){toast("OTA","Parola panoului lipsește (X-OTA-Token).","err");return;}
if(token.length<8){toast("OTA","Parola panoului trebuie să aibă minim 8 caractere.","err");return;}
if(!file){toast("OTA","Alege un fișier .bin.","err");return;}
if(/merged/i.test(file.name)){toast("OTA","Folosește firmware.bin (app image), nu deskbot-merged.bin. Imaginea merged se scrie doar prin USB la 0x0.","err");return;}
if(file.size>3*1024*1024){toast("OTA","Fișier prea mare (>3 MB pentru slotul ota_*).","err");return;}
if(!S.live||!S.online){toast("OTA","Necesită conexiune reală la robot.","warn");return;}
const btn=$("otaBtn");btn.disabled=true;btn.textContent="Se trimite…";
$("otaStatus").textContent=file.size+" bytes";
$("otaBar").style.width="0%";
try{
const xhr=new XMLHttpRequest();
xhr.open("POST",(S.base||"")+"/api/ota",true);
xhr.setRequestHeader("X-OTA-Token",token);
xhr.setRequestHeader("Content-Type","application/octet-stream");
xhr.upload.onprogress=e=>{
if(e.lengthComputable){
const pct=Math.round(e.loaded/e.total*100);
$("otaBar").style.width=pct+"%";
$("otaInfo").textContent="Trimis "+pct+"% ("+Math.round(e.loaded/1024)+"/"+Math.round(e.total/1024)+" KB)";
}};
xhr.onload=()=>{
btn.disabled=false;btn.textContent="Trimite OTA";
if(xhr.status>=200&&xhr.status<300){
$("otaStatus").textContent="OK";
$("otaInfo").textContent="Upload complet. Robotul repornește în ~1 s…";
$("otaBar").style.width="100%";
toast("OTA reușit","Firmware nou scris. Repornire în curs.","ok");
log("ota","Upload complet · reboot");
setTimeout(poll,3000);
setTimeout(poll,8000);
}else{
$("otaStatus").textContent="eroare "+xhr.status;
$("otaInfo").textContent=xhr.responseText||("HTTP "+xhr.status);
toast("OTA eșuat",xhr.responseText||("HTTP "+xhr.status),"err");
log("ota","Upload eșuat · HTTP "+xhr.status,"err");
}};
xhr.onerror=()=>{
btn.disabled=false;btn.textContent="Trimite OTA";
$("otaStatus").textContent="eroare rețea";
toast("OTA eșuat","Eroare de rețea la upload.","err");
};
xhr.send(file);
}catch(e){
btn.disabled=false;btn.textContent="Trimite OTA";
toast("OTA eșuat",e.message,"err");
}
}

/* telecomandă MQTT (setări în NVS, stare + motivul deconectării) */
const RM_LABELS={disabled:"Oprită",no_config:"Neconfigurată",starting:"Se așteaptă pornirea",no_wifi:"Fără WiFi",no_time:"Se așteaptă ceasul (NTP)",connecting:"Se conectează…",online:"Online",backoff:"Reconectare…",paused_ram:"Deconectat: RAM internă redusă",paused_ai:"Deconectat: cerere AI prioritară (RAM)",auth:"Deconectat: utilizator sau parolă greșită",error:"Deconectat: eroare rețea/TLS"};
let rmLastPoll=0;
function rmKB(v){const n=Number(v);return Number.isFinite(n)&&n>0?kb(n):"—";}
function renderRemote(rm){
rm=(rm&&typeof rm==="object")?rm:{};
const state=typeof rm.state==="string"?rm.state:"";
const badge=$("rmBadge");
if(badge){badge.textContent=state==="online"?"ONLINE":state==="disabled"?"OPRIT":"—";badge.className="badge "+(state==="online"?"b-ok":state==="disabled"?"b-i":"b-w");}
const st=$("rmState");if(st)st.textContent=RM_LABELS[state]||state||"—";
const dt=$("rmDetail");if(dt){const p=[];if(rm.detail)p.push(String(rm.detail));if(rm.error)p.push("err: "+String(rm.error));if(rm.has_pass===false&&rm.enabled)p.push("parolă lipsă");dt.textContent=p.length?p.join(" · "):"—";}
const hp=$("rmHeap");if(hp)hp.textContent=(rm.free_heap!=null?rmKB(rm.free_heap)+" liber":"—")+(rm.largest_heap!=null?" · bloc "+rmKB(rm.largest_heap):"");
const dn=$("rmDevNow");if(dn)dn.textContent=rm.device_id?String(rm.device_id):"—";
const tp=$("rmTopics");if(tp){const t=(rm.topics&&typeof rm.topics==="object")?rm.topics:null;tp.textContent=t&&t.cmd?String(t.cmd)+" · "+String(t.state||"")+" · "+String(t.resp||""):"—";}
}
async function loadRemote(fill){
try{
if(S.demo){renderRemote({state:"disabled",detail:"demo",device_id:"deskbot-demo",free_heap:76000,largest_heap:43000,topics:{cmd:"deskbot/deskbot-demo/cmd",state:"deskbot/deskbot-demo/state",resp:"deskbot/deskbot-demo/resp"}});return;}
if(!S.live||(!S.online&&!fill))return;
const r=await api("/api/remote");
if(!r.ok)throw new Error("HTTP "+r.status);
const rm=await r.json();
renderRemote(rm);
if(fill){
const set=(id,v)=>{const el=$(id);if(el&&document.activeElement!==el)el.value=v==null?"":String(v);};
set("rmOn",rm.enabled?"1":"0");set("rmHost",rm.host);set("rmUser",rm.user);set("rmDev",rm.device_id);set("rmPass","");
}
}catch(e){}
}
async function saveRemote(){
if(S.demo){toast("Mod demo","Telecomanda nu se salvează în demo.","warn");return;}
if(!S.live){toast("Neconectat","Conectează-te la robot mai întâi.","warn");return;}
const body={enabled:$("rmOn").value==="1",host:$("rmHost").value.trim(),user:$("rmUser").value.trim(),password:$("rmPass").value,device_id:$("rmDev").value.trim()};
const btn=$("rmSave");if(btn)btn.disabled=true;
try{
const r=await api("/api/remote",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(body)});
const j=await r.json().catch(()=>({ok:false,error:"HTTP "+r.status}));
if(!r.ok||!j.ok){toast("Telecomandă",j.error||("HTTP "+r.status),"err");log("net","Telecomandă: "+(j.error||r.status),"err");}
else{toast("Telecomandă","Setări salvate în NVS.","ok");log("net","Telecomandă salvată: "+(j.enabled?"pornită":"oprită"));renderRemote(j);}
const p=$("rmPass");if(p)p.value="";
await loadRemote(true);
}catch(e){toast("Telecomandă",e&&e.message?e.message:"eroare","err");}
finally{if(btn)btn.disabled=false;}
}

/* poll */
let polling=false,failN=0,nextTryT=0,pollTimer=0;
function schedulePoll(delay=1300){
clearTimeout(pollTimer);
pollTimer=setTimeout(()=>{if(document.hidden){schedulePoll(5000);return;}poll();},delay);
}
async function poll(){
if(polling){schedulePoll();return;}
if(document.hidden){schedulePoll(5000);return;}
polling=true;
try{
if(S.live){
if(!S.online&&Date.now()<nextTryT)return;
const r=await api("/api/status");
if(!r.ok)throw new Error("HTTP "+r.status);
S.st=await r.json();
if(!S.online){S.online=true;failN=0;log("net","Conexiune reală restabilită");loadCfg();loadRemote(true);}
failN=0;renderStatus(S.st);setPill("live");
if(Date.now()-rmLastPoll>3000){rmLastPoll=Date.now();loadRemote(false);}
}else if(S.demo){S.st=demoStatus();renderStatus(S.st);}
}catch(e){
if(S.live){
failN++;S.online=false;nextTryT=Date.now()+Math.min(2500*failN,15000);
/* keep the last REAL values on screen; only the badge changes. Never fall back to DEMO data. */
setPill("off");
if(failN===1)log("net","Răspuns întârziat — reîncerc","warn");
else if(failN===3){log("net","Robot indisponibil ("+e.message+") — afișez ultimele date reale","err");
toast("Robot indisponibil",e.message+" · reîncerc automat, datele demo nu sunt afișate.","err");}
}
}finally{polling=false;schedulePoll();}
}

/* navigație */
function go(id){const el=$(id);if(el)window.scrollTo({top:el.offsetTop-78,behavior:"smooth"});}
function closeMob(){$("mob").classList.remove("on");}
const SEC=["console","vision","brain","pins","remote","audit"];
function spy(){
let cur=SEC[0];
for(const id of SEC){const el=$(id);if(el&&el.getBoundingClientRect().top<=140)cur=id;}
if(document.body.dataset.sec!==cur){
document.body.dataset.sec=cur;
document.querySelectorAll("[data-s]").forEach(a=>a.classList.toggle("on",a.dataset.s===cur));
}
}
window.addEventListener("scroll",spy,{passive:true});
document.addEventListener("click",e=>{
if(!e.target.closest("#conn")&&!e.target.closest("#pill"))$("conn").classList.remove("on");
});
document.addEventListener("keydown",e=>{
if(/input|select|textarea/i.test(e.target.tagName))return;
const k=e.key.toLowerCase();
if(k==="l"){e.preventDefault();listen();}
else if(k==="g"){opt.grid=!opt.grid;syncToggles();saveOptics();}
else if(k==="r"){randomize();}
else if(k==="/"){e.preventDefault();$("askIn").focus();}
});

/* boot */
(function boot(){
const hosted=location.protocol==="http:"||location.protocol==="https:";
let saved=null;try{saved=localStorage.getItem("deskbot.base");}catch(e){}
S.base=saved!==null?saved:(hosted?"":"http://deskbot.local");
$("baseUrl").value=S.base;
syncRanges();syncToggles();syncSw();syncProv();fillSelects();
/* a page opened from disk (file://) has nothing to talk to -> demo preview.
   A page served over http(s) is the robot itself (or a known address) -> real data. */
S.demo=!hosted&&saved===null;
S.live=S.demo?false:true;
S.cfg=Object.assign({},S.demo?DEMO_CFG:NEUTRAL_CFG);fillPins(S.cfg);
sizeCanvas();setPill(S.demo?"demo":"off");

const flashBar=$("flashBar");
if(flashBar){
flashBar.innerHTML=
'<i style="width:18.75%;background:#4dc994">ota_0 3 MB</i>'+
'<i style="width:18.75%;background:#5b9bd9">ota_1 3 MB</i>'+
'<i style="width:25%;background:#9b7bff">model 4 MB</i>'+
'<i style="width:6.25%;background:#e0b567">1 MB</i>'+
'<i style="flex:1;background:transparent;color:var(--tx-3)">liber ~4.88 MB</i>';
}
const flashLegend=$("flashLegend");
if(flashLegend){
flashLegend.innerHTML=
'<span><s style="background:#6b7b8c"></s>nvs 24 KB</span>'+
'<span><s style="background:#93aeb8"></s>phy_init 4 KB</span>'+
'<span><s style="background:#4dc994"></s>ota_0 3 MB</span>'+
'<span><s style="background:#5b9bd9"></s>ota_1 3 MB</span>'+
'<span><s style="background:#9b7bff"></s>model 4 MB (WakeNet)</span>'+
'<span><s style="background:#e0b567"></s>storage 1 MB</span>';
}
const fm=$("flashMeta");
if(fm)fm.textContent="11.13 MB alocat · 4.88 MB liber";

const robotCard=document.querySelector("#console .rail .card:last-child .kv");
if(robotCard){
const kvi=document.createElement("div");
kvi.className="kvi";
kvi.innerHTML='<u>Comportament</u><b id="kBehavior">—</b>';
robotCard.appendChild(kvi);
}

const auditGrid=document.querySelector("#audit .audit");
if(auditGrid){
const otaCard=document.createElement("div");
otaCard.className="card";
otaCard.style.gridColumn="1/-1";
otaCard.innerHTML=
'<div class="ch"><h3>OTA · actualizare firmware</h3><span class="meta" id="otaStatus">—</span></div>'+
'<p class="meta" style="margin:0 0 12px">Upload imaginea aplicației <code>firmware.bin</code> / <code>deskbot.bin</code> — <b>nu</b> <code>deskbot-merged.bin</code> (acela se scrie doar prin USB la <code>0x0</code>). Fișierul se scrie în slotul inactiv (<code>ota_0</code> / <code>ota_1</code>) cu rollback automat dacă noul firmware nu pornește. Necesită utilizatorul și parola salvate pentru panou, plus parola în <code>X-OTA-Token</code>; fără credențiale salvate OTA este blocat.</p>'+
'<div class="compose">'+
'<input type="password" id="otaToken" placeholder="Parola panoului (X-OTA-Token)" autocomplete="new-password" minlength="8" style="flex:1">'+
'<input type="file" id="otaFile" accept=".bin,application/octet-stream" style="flex:2">'+
'<button class="btn pri" id="otaBtn" onclick="doOta()" style="min-width:140px">Trimite OTA</button>'+
'</div>'+
'<div class="bar" style="margin-top:12px"><i id="otaBar" style="width:0%;background:linear-gradient(90deg,var(--ok),var(--ok-hi))"></i></div>'+
'<p class="meta" id="otaInfo" style="margin:8px 0 0">Status curent: <span id="otaPending">—</span></p>';
auditGrid.insertBefore(otaCard,auditGrid.children[auditGrid.children.length-1]);
}

log("sys","Consolă pornită · motor OLED portat din eyes.h");
log("sys",(S.demo?"Mod DEMO (previzualizare)":"Aștept telemetrie reală de la robot"));
log("sys","Fără difuzor: feedback exclusiv vizual");
poll();
requestAnimationFrame(loop);
spy();
if(hosted||saved!==null)setTimeout(connect,350);
setTimeout(()=>{if(S.demo)toast("Mod demo","Previzualizare locală. Deschide pagina de pe robot pentru telemetrie reală.","warn");},1200);
})();
</script>
<style>
/* companion layout */
input:not([type=range]):not([type=checkbox]):not([type=file]),textarea,select{background-color:#0e1015!important}
.pill.ok,.pill.live,.pill.on{color:#4fd08a}
.links,.burger,.mobmenu{display:none!important}
html{scroll-behavior:auto}
body{--tabh:66px}
main>section{display:none!important}main>section.view{display:block!important}
main{padding-bottom:calc(var(--tabh) + 24px + env(safe-area-inset-bottom))}
main .sec-head{display:none}
#tabbar{position:fixed;left:0;right:0;bottom:0;z-index:70;display:flex;background:var(--bg-1);border-top:1px solid var(--bd-1);padding-bottom:env(safe-area-inset-bottom)}
#tabbar button,#subtabs button{flex:1;min-width:0;min-height:52px;background:none;border:0;color:var(--tx-2);font:600 12px system-ui,sans-serif;cursor:pointer}
#tabbar button{min-height:var(--tabh);display:flex;flex-direction:column;align-items:center;justify-content:center;gap:5px}
#tabbar svg{width:21px;height:21px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
#tabbar button[aria-current=true]{color:#8fb4ff;background:#1c2333}
.console{display:grid;grid-template-columns:minmax(0,1fr);gap:14px;align-items:start}
.colA,.colB{display:flex;flex-direction:column;gap:14px;min-width:0}
#subtabs{display:flex;gap:4px;padding:4px;background:var(--bg-1);border:1px solid var(--bd-1);border-radius:14px}
#subtabs button{min-height:44px;border-radius:10px;font-size:13px}
#subtabs button[aria-selected=true]{background:var(--bg-3);color:var(--tx-1)}
.pane{display:none;flex-direction:column;gap:14px}.pane.on{display:flex}
@media(min-width:900px){
 header,main,footer{margin-left:96px}header{left:96px;margin-left:0}
 #tabbar{right:auto;top:0;width:96px;flex-direction:column;justify-content:flex-start;gap:6px;padding-top:14px;border-top:0;border-right:1px solid var(--bd-1)}
 #tabbar button{flex:none}
 .console{grid-template-columns:minmax(0,1fr) minmax(0,1fr)}
 main{padding-bottom:40px}.toasts{bottom:20px}
}
@media(max-width:899px){.toasts{bottom:calc(var(--tabh) + 12px)!important}footer{padding-bottom:calc(var(--tabh) + 16px)}}

#moods{grid-template-columns:repeat(5,1fr)!important}@media(max-width:1199px){#moods{grid-template-columns:repeat(3,1fr)!important}}
#moods .mood{display:flex;flex-direction:column;align-items:center;gap:6px;padding:7px 5px;height:auto}
#moods .mood em{display:none}.th{width:100%;max-width:104px;aspect-ratio:2;background:#000;border-radius:7px;image-rendering:pixelated}
.console .ch .meta{display:none}
.quick{display:grid!important;grid-template-columns:repeat(4,1fr);gap:9px}
.quick button{display:flex!important;flex-direction:column;align-items:center;justify-content:center;gap:5px;min-height:56px;width:100%}
.quick svg,.chatrow svg{width:19px;height:19px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
#stat{display:flex;justify-content:space-between;gap:8px;margin-top:10px;font:12px system-ui,sans-serif;color:var(--tx-2)}#stat b{color:var(--tx-1)}
#chatseg{display:inline-flex;gap:4px;padding:4px;margin-bottom:10px;border:1px solid var(--bd-2);border-radius:13px}
#chatseg button{min-height:38px;padding:0 16px;border:0;border-radius:9px;background:none;color:var(--tx-2);font:600 13px system-ui,sans-serif;cursor:pointer}
#chatseg button[aria-selected=true]{background:var(--bg-3);color:var(--tx-1)}
.chat .ch{display:none}.chatrow{display:flex!important;gap:8px;align-items:center}.chatrow[hidden],#subtabs button[hidden]{display:none!important}
.chatrow input{flex:1;min-width:0;border-radius:24px!important}
.chatrow .mic,.chatrow .send{flex:none;width:46px;height:46px;min-width:46px;padding:0!important;border-radius:50%!important;display:grid;place-items:center}
.chatrow .mic{background:var(--bg-2);border:1px solid var(--bd-2);color:var(--tx-1);cursor:pointer}
.chatrow .send{background:#8fb4ff;color:#0b1630;border:0}
#faceTitle{display:none;margin:0;font:700 21px system-ui,sans-serif}@media(min-width:900px){#faceTitle{display:block}}
:root{
--bg-0:#0b1016;--bg-1:#111820;--bg-2:#17212b;--bg-3:#1d2935;--bg-4:#263441;
--bd-1:#263441;--bd-2:#354654;--bd-3:#465867;
--tx-1:#f1f5f7;--tx-2:#9aa8b5;--tx-3:#6f7f8d;--tx-4:#52616e;
--ok:#58d6b0;--ok-hi:#78e5c5;--ok-lo:#2f8f76;--ok-bg:rgba(88,214,176,.12);--ok-bd:rgba(88,214,176,.32);
--warn:#e5b96f;--warn-bg:rgba(229,185,111,.10);--warn-bd:rgba(229,185,111,.30);
--err:#f08080;--err-bg:rgba(240,128,128,.11);--err-bd:rgba(240,128,128,.32);
--info:#8ab7ff;--info-bg:rgba(138,183,255,.10);--info-bd:rgba(138,183,255,.30);
--ink:var(--bg-0);--ink2:var(--bg-1);--surf:var(--bg-1);--surf2:var(--bg-2);--surf3:var(--bg-3);
--line:var(--bd-1);--line2:var(--bd-2);--fg:var(--tx-1);--warm:var(--tx-1);--mut:var(--tx-2);--dim:var(--tx-3);
--acc:var(--ok);--acc2:var(--ok-hi);--teal:var(--ok);--cyan:var(--info);--lime:var(--ok);--amber:var(--warn);
--magenta:var(--err);--red:var(--err);--violet:var(--info)}
body{background:radial-gradient(1100px 560px at 50% -180px,rgba(88,214,176,.08),transparent 68%),var(--bg-0)}
header{background:rgba(11,16,22,.9);border-bottom-color:rgba(88,214,176,.14);box-shadow:0 8px 28px rgba(0,0,0,.18)}
.links a:hover,.links a.on{background:#12352c;color:var(--tx-1)}
.links a.on{box-shadow:inset 0 0 0 1px rgba(88,214,176,.14)}
.btn.pri,.mood.on{color:#06251d;box-shadow:0 5px 14px rgba(88,214,176,.14)}
.btn.dan:hover{background:rgba(240,128,128,.16)}
.bezel-wrap,.tl,.kvi,.ep{background:#111820;border-color:#263441}
input:not([type=range]):not([type=checkbox]):not([type=file]),textarea,select{background-color:#0b1016!important}
input:focus,select:focus,textarea:focus{background:#17212b;border-color:var(--ok);box-shadow:0 0 0 3px rgba(88,214,176,.10)}
footer{background:#0b1016}
#tabbar button[aria-current=true]{color:#58d6b0;background:#17212b}
.chatrow .send{background:#58d6b0;color:#06251d}
.pill.ok,.pill.live,.pill.on{color:#58d6b0}
.cam .hud b{border-color:rgba(88,214,176,.7)}
body{background:radial-gradient(1100px 560px at 50% -180px,rgba(88,214,176,.08),transparent 68%),radial-gradient(800px 420px at 85% 110%,rgba(138,183,255,.05),transparent 70%),var(--bg-0);background-attachment:fixed}
.card,.tl,.kvi,.ep,.chain{box-shadow:0 1px 0 rgba(255,255,255,.02) inset,0 10px 30px rgba(0,0,0,.22)}
.bezel-wrap{box-shadow:0 18px 50px rgba(0,0,0,.35),0 0 0 1px rgba(88,214,176,.05)}
.links a{transition:background .15s,color .15s,box-shadow .15s}
#tabbar button{transition:color .15s,background .15s}
.btn{transition:border-color .15s,background .15s,transform .12s,box-shadow .15s}
.btn:hover{transform:translateY(-1px)}
.btn:active{transform:translateY(0)}
.btn.pri:hover{background:var(--ok-hi)}
input:not([type=range]):not([type=checkbox]):not([type=file]),textarea,select{transition:border-color .15s,background .15s,box-shadow .15s}
.mood{transition:border-color .15s,background .15s,color .15s,transform .12s}
.mood:hover{transform:translateY(-1px)}
.mood.on{box-shadow:0 5px 14px rgba(88,214,176,.14)}
@media(prefers-reduced-motion:reduce){.btn:hover,.mood:hover{transform:none}}
</style>
<script>
/* companion layout: only moves existing nodes, so every ID and listener stays */
(()=>{
const el=(t,p)=>Object.assign(document.createElement(t),p||{});
const q=s=>document.querySelector(s);
const box=q('.console');
if(typeof HTMLElement!=='function'||!(box instanceof HTMLElement))return;
const stage=box.children[0],rail=box.children[1];
const [oled,expr,anims,text,tele,log]=[...stage.children],[optics,health,state]=[...rail.children];
const A=el('div',{className:'colA'}),B=el('div',{className:'colB'}),tabs=el('div',{id:'subtabs'});
tabs.setAttribute('role','tablist');B.append(tabs);A.append(oled,text);
[["Expresii",[expr]],["Animații",[anims]],["Reglaje",[optics]],["Stare",[tele,health,state,log]]].forEach(([name,cards],i)=>{
 const pane=el('div',{className:'pane'+(i?'':' on')}),b=el('button',{type:'button',textContent:name});
 b.setAttribute('role','tab');b.setAttribute('aria-selected',!i);pane.append(...cards);
 b.onclick=()=>{B.querySelectorAll('.pane').forEach(x=>x.classList.toggle('on',x===pane));tabs.querySelectorAll('button').forEach(x=>x.setAttribute('aria-selected',x===b));dispatchEvent(new Event('resize'));};
 tabs.append(b);B.append(pane);
});
box.replaceChildren(A,B);
const V=[["console","Acasă",'<path d="M3 11l9-7 9 7v9H3z"/>'],["vision","Cameră",'<path d="M3 7h4l2-3h6l2 3h4v13H3z"/><circle cx="12" cy="13" r="4"/>'],
["brain","AI",'<path d="M12 3l2 6 6 2-6 2-2 6-2-6-6-2 6-2z"/>'],["pins","Setări",'<path d="M4 7h16M4 17h16M9 4v6M15 14v6"/>'],
["remote","Remote",'<path d="M5 12a7 7 0 0114 0M8.5 15a3.5 3.5 0 017 0M12 19h.01"/>'],["audit","Sistem",'<path d="M3 12h4l3-8 4 16 3-8h4"/>']];
const bar=el('nav',{id:'tabbar'});let cur='';
function show(id){
 if(!V.some(v=>v[0]===id)||id===cur)return;cur=id;
 V.forEach(v=>document.getElementById(v[0]).classList.toggle('view',v[0]===id));
 bar.querySelectorAll('button').forEach(b=>b.setAttribute('aria-current',b.dataset.v===id));
 q('footer').style.display=id==='audit'?'':'none';
 scrollTo(0,0);dispatchEvent(new Event('resize'));
}
V.forEach(([id,name,icon])=>{const b=el('button',{type:'button',innerHTML:'<svg viewBox="0 0 24 24">'+icon+'</svg>'+name});b.dataset.v=id;b.onclick=()=>show(id);bar.append(b);});
document.body.append(bar);show('console');
addEventListener('click',e=>{const a=e.target.closest('a[href^="#"]');if(a){e.preventDefault();show(a.getAttribute('href').slice(1));}else if(e.target.closest('.mark'))show('console');},true);
/* mockup details */
const TH={"neutral":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAAC2klEQVR4Aeyci27kIAxF5+z///PsuhO0nUgkQMAh5kq1aILBvtdHqtTXn9fr9Vas64EB8G/++ljVAQGw6uQ33QJgM2LVRQCsOvlNtwDYjFh1EQCrTn7TLQA2I1Zbkl4BkJxYdBUAiw4+yRYAyYlFVwGw6OCT7CkAeL/fr5JITc++lmixnBl03AqAmWBRaoTlWpTme+dZbxaldS3XojR/RN4tAJhoi1ZBdtai9Xzvc9aLReu9dtai9fyVc+4A9BTa865WE3v20POunJ79e1cARggccefepNzziNoj7sz1b+9dAbCCirkccANgJNkj786Na2TNkXfv9bgBsC+s5zkccAEgRzTwgu9otSVXo/W+o3O5WvCtBTi65nAvV+PwUMOmCwBHfZlQi6OcJ+2ZFoun9Hw7AE8xKmqftwMA/HwZiGIwzKkn5+/tAOQa03sfB24FwL5W7sNH9pgqey32PKZSv1tvBaCfDN3U6oAAaHUuyDkBEGSQrTIEQKtzQc4JgCCDbJUhAFqde8i5szYFwJlDwfcFQPABn8kTAGcOBd8XAMEHfCZPAJw5FHxfAAQf8Jk8FwCAsz4u78P4GqlJGF8LxtcwPS4AWCGFrwOl1dwAgHFEw7i7c0bCuJow7u69HjcA9oX1PIcDrgBAf7Kh/52lo4H+taH/nUd6XAGwRqCfQOh3l/XWEtCvB+h3V6kWdwCsMeDSL4LCtfPWQ8+Aa/3AtfNXtNwCQGoY6oRDXX6q47VCXX9Qlz9Cx60AJEHwMQKO15Q/+wrHOuCzP4OOKQCYwYgoPdTqEAC1jgXLFwDBBlorRwDUOhYsXwAEG2itHAFQ61iwfAEQbKC1cpYBwP5QM0XOpLSf1lxepPfLAACfb74A2X9LC/9zgEfNubXZZQD4bRDw87MI+F5/56zy+ZIArDLcEp0CoMSlwDkCIPBwS6QJgBKXAucIgMDDLZEmAEpcCpwjAB4+3Kvt/wUAAP//G6MtwAAAAAZJREFUAwAO6m0QPyxMpQAAAABJRU5ErkJggg==","happy":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACuElEQVR4Aeyc7XKrMAxEOff93zm3CqhlyATsgI0j7UxVU/wh7+6ZyZ+2/6ZpeqjyemAA/OSvr6wOCICsyS+6BcBiRNZBAGRNftEtABYjsg4CIGvyi24BsBiRbXC9AsCdSDoKgKTBu2wB4E4kHQVA0uBd9u0APB6Pqab84qOONVps7d06bgPAxFvVGmB7rGr3tV5vd7Kq7WN7rGr3XbW+OwAm1uqsADvD6uw5Z/fbHaxGOaf2Hl0BuMKorcAWZ257vPu5Re8WZ67vv33uBkBLYS3P3hrmP7fs2fJsv7+P3QDwhhrHcqALAD2I7tHDo+vRq0cP09MFAGukGtOB5gD0Itns7dGrRw/TYtWjV3MATIhqXAcEwLjZdLmZAOhi8/1N3t1AALxzJsn7YQEAQkUAY+q5HQBggtey9OH1PWBTwxbwVXpuAQD+TPokSTi3/5Oee3vg3H3g3P69ux3NdQUAZqFHl6qZh+vPLO0P1/eG68/c09MNAGDvHqfnoO352wtC237Q9nzX0xwA4PmZ6A1bjkDL459nA6H0NAfg6Zq+3ebAUWMBcORQ8HkBEDzgI3kC4Mih4PMCIHjAR/IEwJFDwecFQPCAj+QJgCOHgs8LgKABl8oSAKVOBV0nAIIGWypLAJQ6FXSdAAgabKksAVDqVNB1AiBosKWyBECpU0HXCYBgwdbKEQC1jgVbLwCCBVorRwDUOhZsvQAIFmitnLAAXP239VefVxtUq/VhAQB+/wHlGfMseCvgzDHD7g0LgDkOPH+H3wK0snelZeutYD6jdN+3rQsNgIcBc4gWqL/bG20dzHv21o009+ldUgDg5sD+x4IFbwX4lvBjKgAsTeDlY8FCt4J5ztZlqXQAeLAwh501ePchLQBuAOCPKcf0AKRMfSVaAKzMyPgoADKmvtIsAFZmfOPj2Tv/BwAA///UWSrjAAAABklEQVQDAAZRZxDJfJ0xAAAAAElFTkSuQmCC","sad":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACjklEQVR4AeybC27DIBBE/Xr/O6cl9lYUxTXGBgw7Uin+wLIz8xSpUvO1LMtLw68HAYCf/PXj1QEB4DX5TbcA2IzwOgkAr8lvugXAZoTXSQB4TX7TLQA2I7xNplcAmBNOZwHgNHiTLQDMCaezAHAavMkWAOaE01kAOA3eZAsAc8LpLACcBZ/KFQCpI87uBYCzwFO5AiB1xNm9AHAWeCpXAKSOOLsXAM4CT+UKgNQRZ/cCwEngezKHBeD1ei3x2BNY63l8tl3XOqtm3SEAMIPjuaYppbXj/uy6tFarfY8DwIyL51Zm1Dgn1mHXNc4prdkVADMknkuFjLQv1mvXvfpvBoAJjedeop94buxLuG7VYzMAWgnSOeccEADn/JputQCYLtK/go7uBMCRQ5O/FwCTB3wkTwAcOTT5ewEwecBH8gTAkUOTvxcAkwd8JE8AHDk0+XsBMGnAubIEQK5Tk64TAJMGmyurGQBAbk+n10G92nvNQL0zoV7tVE8zANKDdf8MB5oCAPeTDffXzI0G7j8b7q/5n56mAIRG4D6BcF+t0FvJgPt6gPtq5WppDkBoDK4Lhes1Qi93DLjeC1yvUaKlCwChUWABwuWpARTtO3VIwWIo6wvK9u21ePZ5NwCsUVgNgLzZ9j11hjwdsK7rraM7AL0N8H6+AHBOgHsAWv4L9hNZcwtACD4M4Pc7hk8MqHZPLgGw4IG3v8D7L4vw/P3A0S93AISQgY8Rw/pp8PHlpA/dABCCDwM+h2/5wgpBWGvPRphLe3QBQAgTeH/M5xgF69qwL2f9yGtcAAAUZQRl+4oO67TJBQCdvB3iWAEwREz1mhQA9bwdorIAGCKmek0KgHreDlFZAAwR036TV998AwAA//8tXHNwAAAABklEQVQDACBEPRAWnLmWAAAAAElFTkSuQmCC","think":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACoUlEQVR4AeybgW7DIAxEc/v/f+5GErQ0IgEDJsQ+aYwWjLHvXltpWn+WZflw+NUgAPDnP3+8KkAAvDq/900AdiG8TgTAq/N73wRgF8LrRAC8Or/3TQB2IbxNsV8CEJVwOhOAjsZ/Pp+ldnQsQ5SKAIjkSgdH09O7Zas9cpTd9B1FAL71ED8LxokP3Rzone/mqnWLAKwy1P3SMksrb6pLApBSpWBN2yTt/LFFAhCVcDoTgArjR706Ne45t0sAzoo4e04AnBl+bpcAnBVpeA5gAb5HQ7ohRwlAZ5nD53YYndOqpSMAatK+I/EjAIRXSGq8Q7L7KoHtI+A+ap7d4QAE46/aD3t34+oc1+sVGA5AqlRge9UA/3Mq7gqOVOwTa6n6nqgjdefV2hQAhOKieOExxzgFpgFgXMu86ajANAAA29v/sTg+1ldgGgD0W+UNKQWmACB+/h/nVLFc66/AFAD0b4sZSxUgAKVKGY0jAEaNjW3lZgKQU8j4PgEwbnCuPQKQU8j4PgEwbnCuPQKQU8j4PgEwbnCuveEAAMjVJNoH+uYTXW4geDgABjRb//FzRB9APdyl9T0CANCnMaBPnlKxLMY9AkAQEmgzD2g7H2poGYDu/YBu/tj7YwCEAgCI304B+Zlwl8YAoJFWrElLEY8CEAsHsDYN5Od4ZpYZQNdSgL75csVNAUCuyNn3AawAt9QJtOeouZ8A1Kh2cQbYTATk80VK9WUCoC7x3BcQgLn9EVcnPUAApIoZiycAxgyVtkMApIoZiycAxgyVtkMApIoZiycAxgyVtuMKgOM3j3KPpUK+Nd4VAED5X+jeZmhtva4AqBXJ8jkCYNndgt4IQIFIlkMIgGV3C3ojAAUiWQ4hAJbdLeiNABSIZDmEALzc3dbyfwEAAP//4pU7JgAAAAZJREFUAwDEY1sQQSTzvQAAAABJRU5ErkJggg==","angry":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACYElEQVR4Aeya226GMAyD8d7/ndmykVFV/Go5pA2JpXWlEEhsf1fTvpZlWbnyeiAA/OTPn6wOEICsyW+6CcBmRNaNAGRNftNNADYjsm4EIGvym24CsBmRbVO9BECdSLoTgKTBq2wCoE4k3QlA0uBVNgFQJ5LuBCBp8CqbAKgTSXcCkCz4Wi4BqB1JdiYAyQKv5RKA2pFkZwKQLPBaLgGoHUl2JgDJAq/lEoDakWRnUwDWdV3KlczbW3Kf9u3TMKYA1E1LUXpd12Q8qxflPsqHoQAciSpFy/VRTbR7orNcM/VNB6AWXxqj13XNm86qodw9ze8OgCNzSvPk+qjGyz2Zr1xe5vo0xysAqIcvDdbrumbEWXuX+4i+T/Z4JQBHBowIoewh10dzvO1eGADeZryXeQmAlySM5mh9lgC0HAr+nAAED7gljwC0HAr+nAAED7gljwC0HAr+nAAED7gljwC0HAr+nAAEDbhXFgHodSpoHQEIGmyvLFMAAPTO8VgdYNcTsPv2JwMA256mAIgowFaA9NAF2PcC7HuM1GMOgIgBsAD2S3qNWIC9FgAjpCxDABiihE0uOUAALtkW5yUCECfLXyVnfxGAs44FqycAwQI9K4cAnHUsWD0BCBboWTmpAZB/7dZ11rgo9ekA0MBlB/D/Byo564oSbo+OFABosLIDe+ilQcB+X+p0lTURr0MDoCECe7g9IQJ7vX6j572ZNVd7hwYA+AvyqjnyHnD/G/Idrys0AF5N9zQXAfCUxoRZCMAE0z21JACe0pgwCwGYYLqnlgTAUxoTZiEAE0x/suXdb30DAAD//y/eiEUAAAAGSURBVAMAlSJtEMrR7fgAAAAASUVORK5CYII=","sleepy":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACIUlEQVR4Aeya4VKDMBCE+Xz/d0ZPck4nGhhsk1B2Z4wXQuVudz/1R/uxLMvqpetBAPCVv79UHTAAqskX3QagGKFaDIBq8kW3AShGqBYDoJp80W0AihFqJfUagHRCtBoA0eBTtgFIJ0SrARANPmUbgHRCtBoA0eBTtgFIJ0SrARALvpZrAGpHxK4NgFjgtVwDUDsidm0AxAKv5RqA2hGxawMgFngt1wDUjohdGwCRwFsyDUDLGZFzAyASdEumAWg5I3JuAESCbsk0AC1nRM4NgEjQLZkGoOWMyHl3ANZ1XUau3rmN1BK9ntVz9PPdATgawPfnOmAA5vo/vbsBmB7B3AEMwFz/p3c3ANMjmDtAdwCAYQqhfy/o3yMNg/69ugOQYlyv6cAQAKA/ydC/R0YI/XvBcz1y1qM6BIAYAliA2L50AV2eezQk9OkLfZ7b0jMMgBwANoHwmprPnVXhNTpge85oHcMBGC3Q/fYdMAD7/tz+rgG4fcT7Ag3Avj+3v2sAbh/xvkADsO/P2909O7ABOOvYzV5vAG4W6Fk5BuCsYzd7vTwAIz53d2VmZAGI4GMBPx9avXJQvWaTBSAMBaJMeTPpu/EFvkkCkL/5j/7D9pfg8UxhLwkA/A77LyjeCYD/zioJQJoVocc+a+zVliwAwPf//ggftr1a+KFXFoAQHwuIIrvkAZBNvgg3AMUI1WIAVJMvug1AMUK1GIA3T/7Z8T8BAAD//6xvZvYAAAAGSURBVAMA2zBMECInoAsAAAAASUVORK5CYII=","love":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAAC1UlEQVR4Aeyb7XKrMAxEc+77v3NuNaA2MARsbLCxdqYafyA72tUJPzrtv9fr9VbE9cAA+Om/fqI6IACidn7WLQBmI6IOAiBq52fdAmA2IuogAKJ2ftYtAGYjog2uVwC4E0FHARC08S5bALgTQUcBELTxLlsAuBNBRwEQtPEuWwC4E0FHARCs8Wu5AmDtSLC1AAjW8LVcAbB2JNhaAARr+FquAFg7EmwtAII1fC23GwDeb/vj5HV5f+uj53+ZfcyO6j16fpeKpgCYCR4m2Oc2pqwtp6ewuj2sLp/bmLK2nKvi273NAHBTvhVW+vzbvVftl9Z7dP6qupsBcJUg3ZvngADI82u47CYA1Hrd1bqntKu16qh1T46eJgDkFKjcax1oAgBQRRXUuae0GKhTB9S5J0dPEwByClTutQ40AwDKaIey87VthbJ6oOz8Nz1H+80AsMLgnGg4d84+88qAc3XBuXM1tDQFwARAnnjIy7fPuDMgrz7Iy6+tpTkAJgjSTIC0PLuzZUBanZCWd6WWLgAwgbBvBuw/tzt6CtivF/af36WlGwDuEqzPWTrQFQCw/a2A7f2llP5WsF03bO+3UNAVAGYALM2B5dpynhSwrB+W69ZaugPADIHJJJhG23tywKQDpvEOLamf0SUAqcUrr9yBbgGA/r4tJXZDn3q6BaDEbJ1Nd0AApHs1ZKYAGLKt6aIEQLpXQ2YKgCHbmi5KAKR79YjM3CIFQK5jg+ULgMEamitHAOQ6Nli+ABisoblyhgag1j9a1Lontzl35A8NAPCy5lmcMdPOWUCfv8c/o2l9ZmgATCzwggkEW6eGNx5IPfLIvOEB8K7ABIE11ve2RntuAc9q/JaWlL0wAJgZwO7bwBsPWHqICAWAdxSWbwNrvAXEabx7ERIAEw/8vg1gmtt+tAgLgDca8GnIMTwAIbv+IVoAfJgRcSoAInb9Q7MA+DDjidPSmv8DAAD//1LMdO4AAAAGSURBVAMA4DYrECs8XnkAAAAASUVORK5CYII=","surprised":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAADKklEQVR4AeycC27jMAxE/fb+d87uNNHWVa1YsUXZEgmUsL4kh3x1CxTpn2VZHmF+ayAA/vU/vrxWIADw2vmX7gDgVQivjwDAa+dfugOAVyG8Pm4BwOPxWGpslCbVaNGZO+i5DAAVIFltIdJ5PWvv9DqnnJLVxkzn9ay90+pc8nMJAC0Et/CRinD22SKXFj6O6OgKgETKjiS6dUe+ZFt7PdYUW9YqlnzJWvmr8dMNAEthlr5LRbSMaek719MNgDxwzO9RgS4A9CC6R4zUsh6xesSQHnMAegmRmB6xesSQFlmPWOYASEjYfSsQANy3NyaZ5U5NAXj3CgMW+Gl5ckfm72Ie8be+8843/NQCrK8eHr+Ledjp6qIpAKs4m0OJk21uDrgoLbKRUr8UgJEKNWuulwIAfP0YmKW4MJ6eSwGYpfEj67gMAP2szG3kQuZaNB9Bz2UAjFAcDzkGAB66vCxLSWYAUKqMk/UAwEmjSzIDgFJlnKwHAE4aXZIZAJQq42Q9AHDS6JLMAKBUGSfrAcDkjd6TFwDsVWjy/QBg8gbvyQsA9io0+X4AMHmD9+QFAHsVmnw/AJi8wXvyTAEA9uI33we7mGDnu1QIsI1pCkBJVKzbV6A2QgBQW6lJz5kDALavsHVfwD4W2MdImsA+ljkAEgP2QsA+hrTIwD4W2MeQli4AKFDYPSvQDQCwIxrsfJfaBnYxwc53rqcbAAoMNP0kELT1pxw/MWgbH9r6q9HSFYCUEJCGh59w3sfh4NlFOJ8LnPeRpVU1vQQAZQZ8vQ0ATasM+PhOleMGh+Dz3ODzO3upfrp/GQDrROG7EFAer+/ceQxlDfC9dwcNtwDgykKM8hk+qxq5BEBNTwb8+D/FVoW+q193AKjxagY8X8X5OO1r3YO5A0BNBfT4ZbC9/uvgRAsuAZiof6eluAJAr3d4/10Oz98JTld2EAeuAID95tZAcsfeHs3JFQBHizTzPZcA6Lt8q6ml9a2zs6y5AwCevwOo2TI1Uk+ZxvDc19iDuQNATQX+/01BjYfvufY9mUsA1g0G1lN3Y/cAuOt4JjgAyAribRoADN7xs+n/BQAA///zgL8nAAAABklEQVQDAOPXmhBsd9T5AAAAAElFTkSuQmCC","wink":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACdUlEQVR4Aeyc23LCMAxEc/r//0wriCnlUqwQK4m0M9U4BNmSdk/z0KF8TdN0UtTVwAD48V8/VRUQAFWdn+cWALMQVRcBUNX5eW4BMAtRdREAVZ2f5xYAsxDVljavAGhKFF0FQFHj29gCoClRdBUARY1vY28KwOl0mpZEa17r5wpsAkAzfWn7n+5fWjfjvnAAzLy1hFzzrLV6Oto5oQCMMGzEmUcz0dPvfW4YACONGnn2vWDZXocAEGFQRI1s5ts8IQBYIcU+FRgOQORvZmStfdrp72o4AP6WtCNSAQEQqfYOawmAHZoS2ZIAiFR7w1qvSguAV8oUuS8Aihj9akwB8EqZIvcFgNNo+1tDZDjbc6cLALdkuTbsFgAgl9I7nWZzAIAJHsP0gsf7gL2lWEmBTQAArqYvmQM+27+kZtsDv7Vh/HWru3R9ty8UALgI9q4pz/uw/pme+kfPDQMAGKoVjD1/aPMbHj4cAOD8uI+YEYgok6rGcABSqZVwGAGQ0FTPSALAo1bCXAGQ0FTPSALAo9aBcntbFQC9SiXNEwBJje0dSwD0KpU0TwAkNbZ3LAHQq1TSPAGQ1NjesQRAr1JJ8wRAMmO94wgAr2LJ8gVAMkO94wgAr2LJ8gVAMkO946QGwP6BwyvIs/y1znl29tb3UgMAXL+IconQZrwF5P2oWWoAzHTg/JlEM9Je94blw2Vv754j5qUHoJkCfU8DM94CaFsPsS5tsgwAJhDw79OgGQ9YeokoBUBzFP4+Dcx4C6hjfNOiJAA2PHB9GsDl2u5Xi7IANKOBdllyLQ9ASddvhhYAN2JUvBQAFV2/mVkA3IhxxMtPe/4GAAD//87druEAAAAGSURBVAMAaf5hEC5Hx78AAAAASUVORK5CYII=","cool":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACP0lEQVR4Aeyb4ZKCMBCDyb3/O3PEss7YUSzSKmwyw14tXUuTfPw7/6Zpml26HhCAJX9fqg4YANXkV90GYDVCdTAAqsmvug3AaoTqYABUk191G4DVCLUh9BqAcEJ0NACiwYdsAxBOiI4GQDT4kG0AwgnR0QCIBh+yDUA4IToaALHga7kGoHZEbG4AxAKv5RqA2hGxuQEQC7yWawBqR8TmBkAs8FquAagdEZsbAJHAX8k0AK+cEbk/BIB5nqejldH/M3oyBIAe4R01i9/vcQ7uwb22ij2srR6usedsdVoAzmbUq/MAuC2dNeDb4Tb+GIANcxSWDMCBlIFrv/2UbgDognAZgA/DB67x9r+TZwDeOfRkHcgRPqUZALogXAZgZ/hAnref0g0AXWgsIFf4lD0EAKAYxQf8qoB+ZwD67fWpH8CYMwwBgCIBTMDvimfoWQDu2wH4urb7wzt/GAZA53N6u0EOGIBBxv5629bnG4BWp5L2GYCkwbbKMgCtTiXtMwBJg22VZQBanUraZwCSBtsqywC0OpW0zwAkC3avHAOw17Fk/QYgWaB75RiAvY4l6zcAyQLdK8cA7HUsWX96AI78YoffZSXL/EFOegAA3H+o+qB8Y8LQWUD5x4+N1ssvpQeACQElSIbK4r1nxTUWUPqf9Zz13qfnkgAgzAFKsAyZFff5mQWU9bivMEoBEIECJWiGzgLKPNaVRkkAImBAN/jwQBqAMEF5NADK6S/aDcBigvJlAJTTX7QbgMWEK19Hz/4PAAD//5lUB0gAAAAGSURBVAMAoTOLEKBYHyMAAAAASUVORK5CYII=","dizzy":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAADcUlEQVR4AeyZi5adIAxF7+7///O0x8ettaICAR/JWhNBhJCcbHXG+fX5fH7C/GogAP7UP368KhAAeK38lHcAMAnhtQkAvFZ+yjsAmITw2gQAXis/5R0ATEJ4a+Z8A4BZCadtAPDAwv/86NudTeABgI2Oj/USADyodLrzZQpZrUz9GgsAatTrvBb4AMOuwLc/DBQeAoBC4d6y7DYA6HG2Z28R3CIPwMLN4ONSAJYFH6LZOeTM3XHj/tJagMsAUEHXwZw9r1l7dg8v87oDoOLJagWWD1mtH+/ruwLQomAtfHqCoisAnoR9Sq7dAGh5p7b0XVpIxbRnpX6t13UBQELsBQ71f9Yc7bG3v+U1xSE78qk5sqN5ra93ASCVBPD9mgV/+6n5dx8vKWjJGksdLgXAMpGrfdUUsmbt2bxT85oDkEoO2IwJtsc3J68GU3utppmfWuxr4aMkseYApIJKJZwaT/m5etwyXktfZ3W5DICzAca8tgpcCoCIlylFtTL1n2It4m3hc09PcwBKEihZs5dUXDuvgDkA57eOmXdQwAwA3cUyJaVWpn7YvRUwAwB41Ued1mUDWm8x+D86mAGQ2gj6JQr99krlezQODDeKnpAw9o/WtLxuDgDQMt7wbayAOQDG8b3KHfDRnS9TYmplcN1N0wUAaJ8gtN9DRVsa5O05FxvGdcD3dTD7BeZul7YLAMoE2iUG7Xwr9jdbNwDeKiLkwaengAz+fR1IH8jzpTW11hUAsE8Q7H3migr5MQiC5T6Q72O5vrTfFQAFCQzvPfVrDGz81MSwXAssT7P6UL42tdHZ8e4AzIFBedJQvnbev0UL+XFB/hrL2C8DQEkAw9MA0OmuAafn7jpqfBHGOI+2gXPzjvzUXr8UgGXwMAoC2+1y7hP6sJ0HjON3yeE2ANxFEG9xBADeKr7KNwBYCeLtNADwVvFVvgHASpCnn+bGHwDkKvay+QHAywqam457ANbf5HMFfPp8twCo8DL4/79yTy9qTvwuAZgLDwxaAcNnZo0PA44OLgFwVN/DVN0BoLsc2BQGxtfB5sWXDroDANJF3oPj7vUvjc8dAKVCvXWdSwBgfArojldh1cpg+9WgOW81lwComMD3N38Y+xr3Zm4BmAsNzF2XrXsAXFZ9kXQAsBDDYzcA8Fj1Rc4BwEKMJ3ZrY/4NAAD//6i3Bo0AAAAGSURBVAMA18idEEsFyYUAAAAASUVORK5CYII=","shy":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACcUlEQVR4Aeyb7VKDMBBFOb7/O6OxZIppIQWT7MLeGTNpsrAf9x794ejXNE2zVlwNEgA//usrqgICIKrzy9wCYBEi6iYAojq/zC0AFiGibgIgqvPL3AJgESLalucVAFmJoLsACGp8HlsAZCWC7gIgqPF5bAGQlQi6C4CgxuexBUBWIuguAIIZX44rAEpFgp0FQDDDy3EFQKlIsLMACGZ4Oa4AKBUJdjYBYJ7nqdXy4FerWVKe0fMMB6D1kK3zHTWgdf3W+WrzDAeg1pDifRTYyjoUgF5098q7JVq+71W3V97c93ofCsC6sD77UEAA+PDBrAsBYCa9j8ICwIcPZl0IADPpfRQWAD58MOtCAJhJP6ZwrYoAqCl087gAuLnBtfEEQE2hm8cFwM0Nro3nFgCg1vul4uBzHnMAgAleV3IXXu+BFHK7gEvNYwYAPIQ64yScf/dMvU/egfM9wfl3P+lt75nhAEC7YaFdrj2R9mLQrgdol2uv53VsKADAunazz9Anb61B6FMX+uR9N89QAN41oDtbBQSArf7m1QWAuQW2DQgAW/3NqwsAcwtsGxAAtvqbVxcA5ha0beBoNgFwVLGbPe8KgPIfImpn717U+i/jFvO4ASCJAc/fgNXOFmIdqVnrv4wfyd3yWRcAlGLUzi0F6JGr1n8Z79HDpzldAADP7/zUOOyf0zOeF+z3D3/jlrO4AMBSgOi1wwGQfvymVRqf7vIqY3c+hwMA+P2LnWx23uFxD1zS77NNhwMgCwX8ggCPPd9H28MCEM3orXkFwJYyQe4FQBCjt8YUAFvKBLkXAEGM3hpTAGwpE+ReAFzc6P+2/w0AAP//iQJKIAAAAAZJREFUAwAtblsQ4otuXAAAAABJRU5ErkJggg==","excited":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAADSUlEQVR4Aeyai5LqIAyG/c77v7PHX5rVqdYCBawkM5tNCyHkv5zL7vjvcrlcI/xyIAPc9I8vrwyEAbwqv+AOAyxEeE1hAK/KL7jDAAsRXlMYwKvyC+4wwEKEt2R4wwDGhNMcBvhB4a9X/e6uzeCnMIAA5UQbyP275GBRTf9J9m/4mgFEgMX+mKnC6pXTynm+ayaL3KmsXjnnjOoUqlVW6PlIfMUALQZv0eMIcc9nW8yS0wO4APergb/n+0Llt6EGEEhF5awvx9RL8bIxaEF3K1pdp16KVv1y+gwzQE9gPXtvkdjzzr3ewNZYxevDDFA8WRzowsC66RAD7Dl6PVTN+4g7bK4Rd424Q3i6G2AUEIEZcdeIO4RFMeKu7gYQkIjzMhAGOK82QybraoARf4WtWep5Z8/eaxz23vvOrgYwEJHPy0AY4LzaDJksDDCE5u9fsjVBGGCLGSfrYQAnQm/BDANsMeNkPQzgROgtmM0N0Pvn1i0gsV7HQHMD1I0Rp77FQDMD6E++QkCUFXqOODcDzQwA/H1ECR7PtfCB2qOnPAffwbNHRjMD7F30bh+4mwZes+rhdR3SmvbPFpBmg9esWeGx/u5da6OjuQGAXQzAXfjdwg8FcLzHh/ZFW3B8Fjjeo2jopbi5AZa+bxO0Bwnte74d/s0ilN+t/xsp1E5ZoWcLKO9pZ2vyEANAf1DQ/w4jGOrvgsdZeDxbb8uwvWc1LXJXA8AYEM9EAM+vTZ+Bw/90lQ4ElB4pqu9qgKJJnBVDX2Fz6QwD5DI1aV0YYFJhc2GFAXKZmrQuDDCpsLmwwgC5TE1aFwaYVNhcWGGAXKYmrQsDTCpsLqwwQC5Tk9aFASYTthROGKCUscnqwwCTCVoKJwxQythk9WGAyQQthTOdAdafsCkl5FO9eis+1fza3nQGAC4SSdFKDPVSAMM/ENIKw1af6QwgoJCEkmgKrdWEziog9avpcfYzUxrASIcknERU2PpeVq0C0vm9+jPs184wtQGMFEhCSlSFra+z9hSQ6tf7M767MIAJB0lYiaywdT0rIO3buofsygAmKCShJboC0rvte8ouDWACg1/hjQPXBjASPOcwgGf1b9jDADcSPH+FAX5c/aPj/wcAAP//hN7q3gAAAAZJREFUAwDDyKkQL1T6ugAAAABJRU5ErkJggg==","party":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAADNklEQVR4Aeya67bqIAyE/c77v7PHKcWNe3uBNqQVspYxCCGXmdEf6r/L5XINmxcDCeDGfzxmRSAEMCvz69whgBWIWV0IYFbm17lDACsQs7oQwKzMr3OHAFYgZnN53hBARmJSHwL4QuKvV313Z9P44QLQMC1mM3ZkyQgcJoBMem6k1m+9V5t/T1zurdXX1sx5FV+u9XqruQvAqnGrPFuBK+/t7aX2PnABltLAfb1sbHxyFYAG3djny2s9cr4s9uTAsr5lrietPt1yE0DP4Xrmforautmjbk1OYO1gv3MTwP5Wz5WhhqitHffM/bsnFwF4DORRI4PnUcujhuZxEYAKhZ0Tge4C8FKy4PWo5VFDs8g8anUXgAYJOy8CIYDzcuPSWQjABebzFgkBnJcbl85CAC4wH1/kVQchgFfITLIfAnAiGuy+vrVsOQRgieYtF7D8SgeP/nb0dB/Q0WEWAmiEHv4SBtzJbUy3hMPz+8By3vPJXAAe3171BKQlN7AQ33LnUyzY53xX01wA74qNcgb9SQJc4DITgN75MnUtL9N6q4EPAFv7G+WemQCA+8ch/Kw/AQUpFh697sHjHqTXOgurQ+BTlJkAPhUqzyERCZTb1WtgERtQfedsgXs/Ia3mMRcAvCYFWIizal55wD6n8s5i5gL4DRywbEHyy4sOT4C5uDq0edE7X6bc8jKtj7LuAtBggFzYDQHgLlT4Wd+ODnm4COCQyaJoFQIhgCqY7IMA+6QbMoYANoA20pUQwEhsFrPULkMAtUgNGhcCGJTY2rFCALVIDRoXAhiU2NqxQgC1SA0aFwIYlNjasUIAtUgNGhcCGIzY1nFCAK2IDRYfAhiM0NZxQgCtiA0WHwIYjNDWcYYUQK9/2fTK20qaZfyQAgAe/nq1FzARL4Nz/Ia/d57y/pAC0IDA8tcrESfTXqvpngxSrtb73xA/rAAy+JDIE5GyvP/OK04G6e672LOcbe1jeAFkYCCRKWJleb/02pdBii3PRl1PI4BMICRyRbRM+/IySGfam8WmE0AmFhLZsxKfcZhWABkAIC+n9NMLYErWi6FDAAUYMy5DADOyXswcAijA+Mbl3p7/AwAA//85aWBVAAAABklEQVQDAJuHmhCuQHI6AAAAAElFTkSuQmCC","cyber":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAYAAADS1n9/AAACMUlEQVR4AeyaC26DMBBEmd7/zrSRgBrLEBtisfE8qcjfsDszr1Ir5WeappnH14MXAH/58+PqAAC4Jr/oBoDFCNcBAFyTX3QDwGKE6wAArskvugFgMcJtWPUCwOqE6QgApsGvsgFgdcJ0BADT4FfZALA6YToCgGnwq2wAWJ0wHQHALPhcLgDkjpitAcAs8FwuAOSOmK0BwCzwXC4A5I6YrQHALPBcLgDkjpitAcAk8COZXQCY53mK8ByJbt2PoOXVQ2vfNfe7AFBTmDsxHACAGDk81gUAPGZ9jMJdAJA0Sf9PSar0fy71mZfqXtmT9v2V3iHt70ifX5fq3t3rAkDa1NEfL0f76Wcjzo/6PtqPqCHtqTsAktJ621wq728Xgk6kct9SeT+ojK2tLgC8fhvSZ6uWTNLzXvOk3K1p3l/pZfmdHutS3Xd77867APCuKOdxHACAOFk80gkAPGJ7nKJdAJC0+zdQemb9KZulZ/qX9nU/pSd9TxcA0gLMYzsAALHz6d4dAHS3OHYBAIidz+Xuaj8IALVODXoPAAYNtlYWANQ6Neg9ABg02FpZAFDr1KD3AGDQYGtlAUCtU4PeA4DBgm2VAwCtjg12HwAGC7RVDgC0OjbYfQAYLNBWOQDQ6thg9wFgsEBb5VgAcOcr2q2Gftt9CwCk/XfrpPr1twR6tU8LAK6a4/A5AHBI+UQjAJyY43AEAA4pn2gEgBNzHI4AwCHlE40AcGKOwxEAfHnKd9v/BQAA//9EFyjNAAAABklEQVQDAE+lMx/TxdRLAAAAAElFTkSuQmCC"};
document.querySelectorAll('#moods .mood').forEach(b=>{const i=el('img',{src:TH[b.dataset.m]||'',alt:''});i.className='th';b.prepend(i);});
const I={mic:'M12 3a3 3 0 013 3v6a3 3 0 01-6 0V6a3 3 0 013-3zM5 11a7 7 0 0014 0M12 18v3',screen:'M3 5h18v12H3zM8 21h8',clock:'M12 3a9 9 0 100 18 9 9 0 000-18zM12 7v5l3 2',
globe:'M12 3a9 9 0 100 18 9 9 0 000-18zM3 12h18M12 3c3 3 3 15 0 18-3-3-3-15 0-18',power:'M12 3v9M7 6a8 8 0 1010 0',eye:'M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM12 9a3 3 0 100 6 3 3 0 000-6',
book:'M3 5h7l2 2 2-2h7v14h-7l-2 2-2-2H3zM12 7v14',trash:'M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13',send:'M3 11l18-8-8 18-2-8z'};
const svg=n=>'<svg viewBox="0 0 24 24"><path d="'+I[n]+'"/></svg>';
const btns=[...oled.querySelectorAll('button')],hi=btns.find(b=>b.textContent.trim()==='Hi ESP'),quick=hi&&hi.parentElement;
if(quick){quick.classList.add('quick');const K={'Hi ESP':'mic','Arată IP':'screen','Ceas':'clock','IP':'globe','Wake PC':'power','Ce vezi':'eye','Citește':'book','Curăță':'trash'};
 quick.querySelectorAll('button').forEach(b=>{const k=K[b.textContent.trim()];if(k)b.insertAdjacentHTML('afterbegin',svg(k));});}
const stat=el('div',{id:'stat'});oled.append(stat);
const val=i=>{const t=tele.children[i],v=t&&(t.querySelector('b,strong,.v')||t.children[1]);return v?v.textContent:'—';};
function paint(){stat.innerHTML='';[['Semnal',val(0)],['DRAM',val(1)],['PSRAM',val(2)]].forEach(([k,v])=>{const x=el('span',{textContent:k+' '});x.append(el('b',{textContent:v}));stat.append(x);});}
paint();
const say=document.getElementById('sayIn').parentElement,ask=document.getElementById('askIn').parentElement,seg=el('div',{id:'chatseg'});
[['Întreabă',ask],['Afișează',say]].forEach(([n,row],i)=>{const b=el('button',{type:'button',textContent:n});b.onclick=()=>{say.hidden=row!==say;ask.hidden=row!==ask;seg.querySelectorAll('button').forEach(x=>x.setAttribute('aria-selected',x===b));};b.setAttribute('aria-selected',!i);seg.append(b);});
say.hidden=true;text.prepend(seg);text.classList.add('chat');
[say,ask].forEach(r=>{r.classList.add('chatrow');const m=el('button',{type:'button',className:'mic',innerHTML:svg('mic')});m.setAttribute('aria-label','Ascultă');m.onclick=()=>hi&&hi.click();r.prepend(m);
 const send=r.querySelector('button:last-child');send.classList.add('send');send.setAttribute('aria-label',send.textContent.trim());send.innerHTML=svg('send');});
const panes=[...B.querySelectorAll('.pane')],tb=[...tabs.children];
const cp=el('div',{className:'pane'}),cb=el('button',{type:'button',textContent:'Comenzi'});cb.setAttribute('role','tab');tabs.prepend(cb);B.insertBefore(cp,panes[0]);
const title=el('h2',{id:'faceTitle',textContent:'Față și mișcare'});B.prepend(title);
const pick=(on,b)=>{[cp,...panes].forEach(x=>x.classList.toggle('on',on.includes(x)));tabs.querySelectorAll('button').forEach(x=>x.setAttribute('aria-selected',x===b));dispatchEvent(new Event('resize'));};
cb.onclick=()=>pick([cp],cb);
const wide=matchMedia('(min-width:900px)');
const lay=()=>{const w=wide.matches;cb.hidden=w;tb[1].hidden=w;tb[0].textContent=w?'Expresii și animații':'Expresii';tb[2].textContent=w?'Reglaje ochi':'Reglaje';
 if(w){if(quick)A.insertBefore(quick,text);A.append(text);panes[3].append(log);tb[0].onclick=()=>pick([panes[0],panes[1]],tb[0]);pick([panes[0],panes[1]],tb[0]);}
 else{if(quick)cp.append(quick);cp.append(log);tb[0].onclick=()=>pick([panes[0]],tb[0]);pick([cp],cb);}
 tb[1].onclick=()=>pick([panes[1]],tb[1]);tb[2].onclick=()=>pick([panes[2]],tb[2]);tb[3].onclick=()=>pick([panes[3]],tb[3]);};
wide.addEventListener('change',lay);lay();
addEventListener('keydown',e=>{if(e.key==='/'&&!/INPUT|TEXTAREA|SELECT/.test(e.target.tagName))show('console');},true);
})();
</script>
</body>
</html>
)DESKBOT_HTML";
