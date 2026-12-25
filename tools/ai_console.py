#!/usr/bin/env python3
"""Pocket Farm local web console for inspecting & chatting with the watch's DeepSeek AI over USB serial.

Usage:
  python3 tools/ai_console.py --port /dev/cu.usbmodemXXXX
  # optional flags: --host 127.0.0.1 --port-http 8765 (requires pyserial)
"""

import argparse
import collections
import glob
import json
import queue
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

import serial

SECRET_MARKERS = ("sk-", "Authorization", "Bearer ")
PFARM_RE = re.compile(
    r"PFARM fps=([\d.]+) cpu=([\d.]+)ms te_wait=([\d.]+)ms q_wait=([\d.]+)ms "
    r"te_hz=([\d.]+) day=(\d+) gold=(\d+) eggs=(\d+) ai=(\d)/(\d) sram=(\d+)B psram=(\d+)B"
)
STATUS_LABELS = {
    0: "已暂停",
    1: "连接 Wi-Fi...",
    2: "就绪",
    3: "思考中...",
    4: "异常",
}

HTML_PAGE = r"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>Pocket Farm · DeepSeek 对话控制台</title>
<style>
:root {
  --bg: #231914;
  --panel: #32241c;
  --card: #f6e7c8;
  --card-dark: #e6cfa2;
  --ink: #3a2415;
  --muted: #7a5838;
  --wood: #8c5528;
  --wood-hi: #c48446;
  --green: #4fb03b;
  --amber: #e2a72b;
  --red: #c94c38;
  --blue: #3e7fa6;
}
* { box-sizing: border-box; }
body {
  margin: 0;
  font-family: -apple-system, BlinkMacSystemFont, "PingFang SC", "Helvetica Neue", sans-serif;
  background: radial-gradient(circle at top, #3b2a1f 0%, #1c130f 100%);
  color: #f8eed9;
  min-height: 100vh;
}
.wrap {
  max-width: 1180px;
  margin: 0 auto;
  padding: 16px;
}
.topbar {
  background: linear-gradient(180deg, #523726 0%, #3a2619 100%);
  border: 2px solid var(--wood-hi);
  border-radius: 14px;
  padding: 12px 16px;
  display: flex;
  flex-wrap: wrap;
  gap: 12px 18px;
  align-items: center;
  justify-content: space-between;
  box-shadow: 0 6px 20px rgba(0,0,0,.35);
}
.brand { display: flex; align-items: center; gap: 10px; }
.brand h1 { margin: 0; font-size: 18px; color: #ffe49c; letter-spacing: .3px; }
.dot { width: 10px; height: 10px; border-radius: 50%; background: var(--red); display: inline-block; }
.dot.ok { background: #67e04d; box-shadow: 0 0 8px #67e04d; }
.pills { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; font-size: 13px; }
.pill {
  background: rgba(0,0,0,.28);
  border: 1px solid rgba(255,220,160,.28);
  border-radius: 999px;
  padding: 4px 10px;
  white-space: nowrap;
}
.energy-pill { display: flex; align-items: center; gap: 7px; }
.ebar {
  width: 96px; height: 10px; background: #1e130c;
  border-radius: 99px; overflow: hidden; border: 1px solid #9e6b3d;
}
.ebar > span { display: block; height: 100%; background: linear-gradient(90deg, #4db83d, #98f06e); transition: width .25s; }
.btn {
  border: 2px solid #593318;
  border-radius: 9px;
  padding: 7px 12px;
  font-size: 13px;
  font-weight: 600;
  cursor: pointer;
  background: linear-gradient(180deg, #f6d591 0%, #dda650 100%);
  color: #351e0f;
}
.btn:hover { filter: brightness(1.06); }
.btn.dark {
  background: linear-gradient(180deg, #62432e 0%, #442d1e 100%);
  color: #f8e8c8; border-color: var(--wood-hi);
}
.btn.green {
  background: linear-gradient(180deg, #7be25b 0%, #479e33 100%);
  color: #162e0f; border-color: #2c661e;
}
.btn.red {
  background: linear-gradient(180deg, #f08972 0%, #c94c38 100%);
  color: #fff; border-color: #7c271b;
}
.btn.sm { padding: 4px 9px; font-size: 12px; }
.grid {
  margin-top: 14px;
  display: grid;
  grid-template-columns: 1.35fr 0.95fr;
  gap: 14px;
  align-items: stretch;
}
@media (max-width: 900px) {
  .grid { grid-template-columns: 1fr; }
}
.panel {
  background: var(--panel);
  border: 2px solid var(--wood);
  border-radius: 14px;
  padding: 14px;
  box-shadow: 0 6px 18px rgba(0,0,0,.3);
}
.left-panel {
  display: flex;
  flex-direction: column;
  min-height: 0;
}
.panel h2 {
  margin: 0 0 10px 0;
  font-size: 15px;
  color: #ffe2a0;
  display: flex;
  justify-content: space-between;
  align-items: center;
}
.stream-wrap {
  flex: 1 1 auto;
  position: relative;
  min-height: 520px;
}
.stream {
  position: absolute;
  inset: 0;
  overflow-y: auto;
  display: flex;
  flex-direction: column;
  gap: 9px;
  padding-right: 4px;
}
@media (max-width: 900px) {
  .stream-wrap { min-height: 0; }
  .stream { position: static; height: 480px; }
}
.goal-bar {
  margin-top: 10px;
  padding: 8px 11px;
  border-radius: 10px;
  background: rgba(0,0,0,.28);
  border: 1px solid rgba(255,220,160,.26);
  display: flex;
  justify-content: space-between;
  align-items: center;
  gap: 10px;
  font-size: 12.5px;
}
.goal-text {
  color: #ffe8ad;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.goal-pill {
  flex: 0 0 auto;
  padding: 2px 8px;
  border-radius: 999px;
  font-size: 11.5px;
  font-weight: 600;
  background: rgba(79,176,59,.22);
  border: 1px solid rgba(123,226,91,.45);
  color: #b7f5a3;
}
.card {
  border-radius: 11px;
  padding: 10px 12px;
  background: var(--card);
  color: var(--ink);
  border-left: 5px solid var(--wood);
  font-size: 13px;
  line-height: 1.48;
}
.card.auto { border-left-color: var(--blue); }
.card.chat { background: #fff6de; border-left-color: var(--green); }
.card.user { background: #e8f3ff; border-left-color: #2f75b5; margin-left: 34px; }
.card.hint { background: #fff1cc; border-left-color: var(--amber); }
.card.exec { background: #efe3cb; border-left-color: #8c6a43; padding: 6px 10px; font-size: 12px; }
.card.err { background: #ffe4de; border-left-color: var(--red); }
.meta {
  display: flex; flex-wrap: wrap; gap: 6px; align-items: center;
  font-size: 11px; color: var(--muted); margin-bottom: 4px;
}
.tag {
  background: rgba(58,36,21,.12);
  padding: 1px 6px; border-radius: 6px; font-weight: 600;
}
.kv { margin: 2px 0; }
.kv b { color: #5b3315; }
.reply {
  margin-top: 6px;
  padding: 7px 9px;
  background: rgba(79,176,59,.13);
  border-radius: 8px;
  font-size: 14px;
  color: #1f3c16;
  font-weight: 500;
}
textarea, input[type=text] {
  width: 100%;
  border-radius: 9px;
  border: 2px solid #754a29;
  background: #fdf4e1;
  color: #2d1b0f;
  padding: 9px 10px;
  font-size: 14px;
  font-family: inherit;
}
textarea { resize: vertical; min-height: 76px; }
.row { display: flex; gap: 8px; margin-top: 8px; flex-wrap: wrap; align-items: center; }
.quick { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 8px; }
.section { margin-bottom: 14px; padding-bottom: 12px; border-bottom: 1px solid rgba(255,220,160,.16); }
.section:last-child { border-bottom: none; margin-bottom: 0; padding-bottom: 0; }
.hint-active {
  font-size: 12px; color: #ffe291; background: rgba(226,167,43,.14);
  border: 1px solid rgba(226,167,43,.45); border-radius: 8px;
  padding: 6px 9px; margin-top: 6px;
}
.stats-grid {
  display: grid; grid-template-columns: repeat(2, 1fr); gap: 6px;
  font-size: 12px;
}
.stat-box {
  background: rgba(0,0,0,.24);
  border: 1px solid rgba(255,220,160,.18);
  border-radius: 8px; padding: 6px 9px;
}
details { margin-top: 12px; }
summary { cursor: pointer; color: #ffd98d; font-size: 13px; font-weight: 600; }
pre {
  background: #17100c; color: #e6d5b8; border: 1px solid #6b4325;
  border-radius: 10px; padding: 10px; font-size: 11.5px;
  max-height: 240px; overflow: auto; white-space: pre-wrap; word-break: break-word;
}
.small { font-size: 12px; color: #ccb695; }
</style>
</head>
<body>
<div class="wrap">
  <div class="topbar">
    <div class="brand">
      <span id="connDot" class="dot"></span>
      <div>
        <h1>Pocket Farm · DeepSeek 对话与干预台</h1>
        <div id="connText" class="small">连接串口中...</div>
      </div>
    </div>
    <div class="pills">
      <span class="pill" id="pDate">--</span>
      <span class="pill" id="pGold">-- G</span>
      <span class="pill energy-pill">
        <span>体力 <b id="pEnergy">--/--</b></span>
        <span class="ebar"><span id="eFill" style="width:0%"></span></span>
      </span>
      <span class="pill" id="pWater">水 --</span>
      <span class="pill" id="pPerf">FPS --</span>
      <span class="pill" id="pAi">AI --</span>
      <button class="btn green sm" id="btnAiOn" onclick="sendLine('AI_ON')">开启 AI</button>
      <button class="btn red sm" id="btnAiOff" onclick="sendLine('AI_OFF')">暂停 AI</button>
      <button class="btn dark sm" onclick="sendLine('STATE')">刷新</button>
    </div>
  </div>

  <div class="grid">
    <div class="panel left-panel">
      <h2>
        <span>AI 思考流 &amp; 对话记录</span>
        <span class="row" style="margin:0">
          <span class="small" id="evCount">0 条</span>
          <button class="btn dark sm" onclick="clearStream()">清屏</button>
        </span>
      </h2>
      <div class="stream-wrap">
        <div id="stream" class="stream"></div>
      </div>
      <div class="goal-bar">
        <span class="goal-text" id="goalText">当前目标：等待 AI 上报...</span>
        <span class="goal-pill" id="activityPill">就绪</span>
      </div>
    </div>

    <div class="panel">
      <div class="section">
        <h2><span>和 DeepSeek 对话（实时注入当前会话）</span></h2>
        <textarea id="chatInput" placeholder="支持中文！例如：你现在计划干嘛？为什么先开荒这里？或者直接指挥它：先把右边空地全开荒种防风草。"></textarea>
        <div class="row">
          <button class="btn green" onclick="sendChat()">发送对话</button>
          <span class="small">Cmd/Ctrl + Enter 发送</span>
        </div>
        <div class="quick">
          <button class="btn dark sm" onclick="quickChat('你现在整体计划是什么？用中文简单说说')">问计划</button>
          <button class="btn dark sm" onclick="quickChat('你为什么刚才做那个动作？')">问理由</button>
          <button class="btn dark sm" onclick="quickChat('别闲逛了，优先开荒并种满防风草再浇水')">指挥开荒种地</button>
          <button class="btn dark sm" onclick="quickChat('去看看鸡窝有没有蛋，摸摸鸡')">指挥照看鸡</button>
          <button class="btn dark sm" onclick="quickChat('去河边钓一次鱼试试')">指挥钓鱼</button>
        </div>
      </div>

      <div class="section">
        <h2><span>📌 持久指令 (USER_HINT)</span></h2>
        <input id="hintInput" type="text" placeholder="设置后每轮都会提醒 DeepSeek（例如：优先扩建耕地到30格，不要早睡）" />
        <div class="row">
          <button class="btn" onclick="sendHint()">应用指令</button>
          <button class="btn dark" onclick="clearHint()">清除指令</button>
        </div>
        <div id="hintActive" class="hint-active" style="display:none"></div>
      </div>

      <div class="section">
        <h2><span>🎮 直接执行游戏指令</span></h2>
        <div class="quick" style="margin-top:0">
          <button class="btn dark sm" onclick="sendLine('CMD ROAM')">闲逛</button>
          <button class="btn dark sm" onclick="sendLine('CMD REFILL')">打水</button>
          <button class="btn dark sm" onclick="sendLine('CMD SELL')">出货箱卖货</button>
          <button class="btn dark sm" onclick="sendLine('CMD TV')">看电视</button>
          <button class="btn dark sm" onclick="sendLine('CMD FORAGE')">采集</button>
          <button class="btn dark sm" onclick="sendLine('CMD COOP')">进鸡舍</button>
          <button class="btn dark sm" onclick="sendLine('CMD MINE')">去矿洞</button>
          <button class="btn dark sm" onclick="sendLine('CMD TOWN')">进镇</button>
          <button class="btn dark sm" onclick="sendLine('CMD FARM')">回农场</button>
        </div>
        <div class="row">
          <input id="cmdInput" type="text" placeholder="输入原生指令，如 CMD HOE 9 12" />
          <button class="btn sm" onclick="sendCmd()">执行</button>
        </div>
      </div>

      <div class="section">
        <h2><span>农场状态概览</span></h2>
        <div class="stats-grid" id="statsGrid"></div>
      </div>
    </div>
  </div>

  <details class="panel">
    <summary onclick="setTimeout(()=>sendLine('AI_CTX'),50)">查看 DeepSeek 当前内存上下文 (AI_CTX) — 点击刷新</summary>
    <div class="row">
      <button class="btn dark sm" onclick="sendLine('AI_CTX')">重新拉取 AI_CTX</button>
      <span class="small" id="ctxMeta">--</span>
    </div>
    <pre id="ctxPre">展开后自动从手表拉取上下文...</pre>
  </details>

  <details class="panel">
    <summary>原始串口日志</summary>
    <pre id="logPre"></pre>
  </details>
</div>

<script>
const streamEl = document.getElementById('stream');
const ctxPre = document.getElementById('ctxPre');
const logPre = document.getElementById('logPre');
let evList = [];
let logList = [];
let currentHint = '';
let lastState = null;

function esc(s) {
  return String(s ?? '').replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
}

function renderHint() {
  const el = document.getElementById('hintActive');
  if (currentHint) {
    el.style.display = 'block';
    el.textContent = '当前生效：' + currentHint;
  } else {
    el.style.display = 'none';
  }
}

function renderState(s) {
  if (!s) return;
  lastState = s;
  document.getElementById('pDate').textContent = `${s.season || ''} ${s.real_date || ''} · Day ${s.day} · ${s.time || ''} · ${s.city || ''} ${s.temp_c ?? ''}°C`;
  document.getElementById('pGold').textContent = `${s.gold} G`;
  const e = Number(s.energy ?? 0), me = Math.max(1, Number(s.max_e ?? 2500));
  document.getElementById('pEnergy').textContent = `${e}/${me}`;
  const pct = Math.max(0, Math.min(100, e * 100 / me));
  const ef = document.getElementById('eFill');
  ef.style.width = pct + '%';
  ef.style.background = pct > 45 ? 'linear-gradient(90deg,#4db83d,#98f06e)' : (pct > 20 ? '#e6ba35' : '#e0533c');
  document.getElementById('pWater').textContent = `水 ${s.water}/${s.max_w}`;

  const boxes = [
    ['地块', `荒地 ${s.raw_cnt} · 已种 ${s.planted_cnt} · 干 ${s.dry_cnt} · 熟 ${s.ripe_cnt}`],
    ['种子', `[${(s.seeds || []).join(', ')}] (选#${s.sel})`],
    ['牧场', `蛋 ${s.eggs} (金${s.gold_eggs}) · 奶 ${s.milk} · 干草 ${s.hay}`],
    ['矿产', `层 ${s.mine} · 木 ${s.wood} · 石 ${s.stone} · 煤 ${s.coal}`],
    ['补给', `零食 ${s.snacks} · 餐 ${s.meals} · 茶 ${s.tea} · 酒 ${s.drinks}`],
    ['位置', `(${s.px},${s.py}) ${s.in_town?'镇上':s.in_coop?'鸡舍':s.in_mine?'矿洞':s.in_gh?'温室':s.in_house?'屋内':'农场'}${s.walking?' (走路中)':''}${s.fishing?' (钓鱼中)':''}`],
  ];
  document.getElementById('statsGrid').innerHTML = boxes.map(([k,v]) =>
    `<div class="stat-box"><div class="small">${esc(k)}</div><div>${esc(v)}</div></div>`
  ).join('');
  const actEl = document.getElementById('activityPill');
  if (s.napping) actEl.textContent = '💤 小憩中';
  else if (s.fishing) actEl.textContent = '🎣 钓鱼中';
  else if (s.walking) actEl.textContent = '🚶 走路中';
  else actEl.textContent = s.in_town ? '🏘️ 镇上' : (s.in_mine ? '⛏️ 矿洞' : '🌾 空闲');
}

function renderPerf(p) {
  if (!p) return;
  document.getElementById('pPerf').textContent = `FPS ${p.fps} · ${p.cpu}ms · SRAM ${(p.sram/1024).toFixed(1)}K`;
  const st = {0:'已暂停',1:'连接中',2:'就绪',3:'思考中...',4:'异常'}[p.ai_status] || p.ai_status;
  document.getElementById('pAi').textContent = `AI: ${p.ai_on ? st : 'OFF'}`;
  if (p.ai_status === 3) document.getElementById('activityPill').textContent = '🤔 思考中';
  else if (!p.ai_on) document.getElementById('activityPill').textContent = '⏸️ AI 暂停';
}

function appendEvent(ev, scroll=true) {
  evList.push(ev);
  if (evList.length > 200) evList.shift();
  document.getElementById('evCount').textContent = `${evList.length} 条`;

  const ts = ev._ts ? new Date(ev._ts * 1000).toLocaleTimeString('zh-CN', {hour12:false}) : '';
  const d = document.createElement('div');

  if (ev.type === 'turn') {
    if (ev.goal) document.getElementById('goalText').textContent = `当前目标：${ev.goal}`;
    d.className = 'card ' + (ev.kind === 'chat' ? 'chat' : 'auto');
    const kindLbl = ev.kind === 'chat' ? '💬 DeepSeek 回复' : '🤖 DeepSeek 自动决策';
    d.innerHTML =
      `<div class="meta"><span class="tag">${kindLbl}</span>` +
      `<span class="tag">轮次 ${ev.turn}/${ev.max_turns}</span>` +
      `<span class="tag">缓存 ${ev.hit_pct}% (${ev.hit}/${ev.prompt})</span>` +
      `<span>${esc(ts)}</span></div>` +
      (ev.think ? `<div class="kv"><b>THINK:</b> ${esc(ev.think)}</div>` : '') +
      (ev.goal ? `<div class="kv"><b>GOAL:</b> ${esc(ev.goal)}</div>` : '') +
      `<div class="kv"><b>CMD:</b> <code>${esc(ev.cmd)}</code>` +
      (ev.reason ? ` <span class="small" style="color:#6d4e31">(${esc(ev.reason)})</span>` : '') + `</div>` +
      (ev.reply ? `<div class="reply">${esc(ev.reply)}</div>` : '');
  } else if (ev.type === 'user_chat') {
    d.className = 'card user';
    d.innerHTML = `<div class="meta"><span class="tag">你</span><span>${esc(ts)}</span></div><div>${esc(ev.text)}</div>`;
  } else if (ev.type === 'hint') {
    currentHint = ev.text || '';
    renderHint();
    d.className = 'card hint';
    d.innerHTML = `<div class="meta"><span class="tag">📌 持久指令</span><span>${esc(ts)}</span></div><div>${ev.text ? esc(ev.text) : '<i>已清除指令</i>'}</div>`;
  } else if (ev.type === 'exec') {
    d.className = 'card exec';
    d.innerHTML = `<b>${ev.ok ? '✅' : '⚠️'} 执行:</b> <code>${esc(ev.cmd)}</code> → ${esc(ev.outcome)} <span style="float:right;color:#7a5838">${esc(ts)}</span>`;
  } else if (ev.type === 'error') {
    d.className = 'card err';
    d.innerHTML = `<div class="meta"><span class="tag">⚠️ HTTP/AI 异常</span><span>${esc(ts)}</span></div><div>kind=${esc(ev.kind)} status=${esc(ev.status)} err=${esc(ev.err)}</div>`;
  } else {
    d.className = 'card';
    d.textContent = JSON.stringify(ev);
  }
  streamEl.appendChild(d);
  while (streamEl.children.length > 200) streamEl.removeChild(streamEl.firstChild);
  if (scroll) streamEl.scrollTop = streamEl.scrollHeight;
}

function renderCtx(ctx) {
  currentHint = ctx.hint || currentHint;
  renderHint();
  if (ctx.goal) document.getElementById('goalText').textContent = `当前目标：${ctx.goal}`;
  document.getElementById('ctxMeta').textContent =
    `enabled=${ctx.enabled} turns=${ctx.turn_count}/${ctx.max_turns} goal="${ctx.goal || ''}" last="${ctx.last_result || ''}"`;
  ctxPre.textContent = JSON.stringify(ctx, null, 2);
}

function appendLog(line) {
  logList.push(line);
  if (logList.length > 120) logList.shift();
  logPre.textContent = logList.join('\n');
  logPre.scrollTop = logPre.scrollHeight;
}

function clearStream() { evList = []; streamEl.innerHTML = ''; document.getElementById('evCount').textContent = '0 条'; }

async function sendLine(line) {
  const res = await fetch('/api/send', {
    method: 'POST', headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({line})
  });
  const j = await res.json();
  if (!j.ok) alert('发送失败: ' + (j.error || 'unknown'));
}

async function sendChat() {
  const el = document.getElementById('chatInput');
  const t = el.value.trim().replace(/[\r\n]+/g, ' ');
  if (!t) return;
  el.value = '';
  await sendLine('CHAT ' + t);
}
function quickChat(t) { sendLine('CHAT ' + t); }
async function sendHint() {
  const t = document.getElementById('hintInput').value.trim().replace(/[\r\n]+/g, ' ');
  if (!t) return;
  await sendLine('HINT ' + t);
}
function clearHint() { document.getElementById('hintInput').value = ''; sendLine('HINT_CLEAR'); }
function sendCmd() {
  const el = document.getElementById('cmdInput');
  const t = el.value.trim();
  if (!t) return;
  el.value = '';
  sendLine(t);
}

document.getElementById('chatInput').addEventListener('keydown', e => {
  if (e.key === 'Enter' && (e.metaKey || e.ctrlKey)) { e.preventDefault(); sendChat(); }
});
document.getElementById('cmdInput').addEventListener('keydown', e => {
  if (e.key === 'Enter') { e.preventDefault(); sendCmd(); }
});

function setConn(ok, text) {
  document.getElementById('connDot').className = 'dot' + (ok ? ' ok' : '');
  document.getElementById('connText').textContent = text;
}

async function boot() {
  const snap = await (await fetch('/api/snapshot')).json();
  setConn(snap.connected, snap.connected ? `已连接 ${snap.port}` : `未连接 ${snap.port} (${snap.error || '等待设备'})`);
  renderState(snap.state);
  renderPerf(snap.perf);
  (snap.events || []).forEach(ev => appendEvent(ev, false));
  streamEl.scrollTop = streamEl.scrollHeight;
  (snap.logs || []).forEach(appendLog);
  if (snap.ctx) renderCtx(snap.ctx);

  const es = new EventSource('/events');
  es.onmessage = e => {
    const msg = JSON.parse(e.data);
    if (msg.kind === 'conn') setConn(msg.connected, msg.connected ? `已连接 ${msg.port}` : `断开重连中 ${msg.port} (${msg.error || ''})`);
    else if (msg.kind === 'state') renderState(msg.data);
    else if (msg.kind === 'perf') renderPerf(msg.data);
    else if (msg.kind === 'event') appendEvent(msg.data, true);
    else if (msg.kind === 'ctx') renderCtx(msg.data);
    else if (msg.kind === 'log') appendLog(msg.data);
  };
  es.onerror = () => setConn(false, '网页 SSE 断开，正在重连...');
  setTimeout(() => { sendLine('STATE'); sendLine('AI_CTX'); }, 350);
}
boot();
</script>
</body>
</html>
"""


def redact(line: str) -> str:
    for m in SECRET_MARKERS:
        if m in line:
            return "[REDACTED LINE]"
    return line


def detect_port(explicit: str) -> str:
    if explicit:
        return explicit
    hits = sorted(glob.glob("/dev/cu.usbmodem*"))
    return hits[0] if hits else "/dev/cu.usbmodem31401"


class ConsoleHub:
    def __init__(self, port: str, baud: int = 115200):
        self.port = port
        self.baud = baud
        self.lock = threading.Lock()
        self.ser = None
        self.connected = False
        self.last_error = ""
        self.state = None
        self.perf = None
        self.ctx = None
        self.events = collections.deque(maxlen=200)
        self.logs = collections.deque(maxlen=120)
        self.subscribers = []
        self.stop_evt = threading.Event()

    def broadcast(self, payload: dict):
        raw = json.dumps(payload, ensure_ascii=False)
        with self.lock:
            dead = []
            for q in self.subscribers:
                try:
                    q.put_nowait(raw)
                except queue.Full:
                    dead.append(q)
            for q in dead:
                self.subscribers.remove(q)

    def subscribe(self) -> queue.Queue:
        q = queue.Queue(maxsize=200)
        with self.lock:
            self.subscribers.append(q)
        return q

    def unsubscribe(self, q: queue.Queue):
        with self.lock:
            if q in self.subscribers:
                self.subscribers.remove(q)

    def snapshot(self) -> dict:
        with self.lock:
            return {
                "port": self.port,
                "connected": self.connected,
                "error": self.last_error,
                "state": self.state,
                "perf": self.perf,
                "ctx": self.ctx,
                "events": list(self.events),
                "logs": list(self.logs),
            }

    def send_line(self, line: str):
        clean = line.replace("\r", " ").replace("\n", " ").strip()
        if not clean:
            return False, "empty"
        raw = clean.encode("utf-8")
        # Firmware g_cmd_buf is 512 bytes; trim cleanly at UTF-8 char boundary if huge
        if len(raw) > 480:
            raw = raw[:480].decode("utf-8", errors="ignore").encode("utf-8")
        with self.lock:
            if not self.ser or not self.connected:
                return False, "serial not connected"
            try:
                self.ser.write(raw + b"\n")
                self.ser.flush()
                return True, ""
            except Exception as e:
                self.last_error = str(e)
                return False, str(e)

    def _set_conn(self, ok: bool, err: str = ""):
        with self.lock:
            changed = (self.connected != ok or self.last_error != err)
            self.connected = ok
            self.last_error = err
        if changed:
            self.broadcast({"kind": "conn", "connected": ok, "port": self.port, "error": err})

    def run_reader(self):
        last_poll = 0.0
        while not self.stop_evt.is_set():
            try:
                s = serial.Serial(self.port, self.baud, timeout=0.3)
                with self.lock:
                    self.ser = s
                self._set_conn(True, "")
                last_poll = 0.0
                while not self.stop_evt.is_set():
                    now = time.time()
                    if now - last_poll >= 3.0:
                        last_poll = now
                        try:
                            s.write(b"STATE\n")
                            s.flush()
                        except Exception:
                            break
                    raw = s.readline()
                    if not raw:
                        continue
                    line = redact(raw.decode("utf-8", errors="replace").rstrip("\r\n"))
                    if not line:
                        continue
                    if line.startswith("AI_STATE "):
                        try:
                            data = json.loads(line[9:])
                            with self.lock:
                                self.state = data
                            self.broadcast({"kind": "state", "data": data})
                        except json.JSONDecodeError:
                            pass
                    elif line.startswith("AI_EVENT "):
                        try:
                            ev = json.loads(line[9:])
                            ev["_ts"] = time.time()
                            with self.lock:
                                self.events.append(ev)
                            self.broadcast({"kind": "event", "data": ev})
                        except json.JSONDecodeError:
                            with self.lock:
                                self.logs.append(line)
                            self.broadcast({"kind": "log", "data": line})
                    elif line.startswith("AI_CTX "):
                        try:
                            ctx = json.loads(line[7:])
                            with self.lock:
                                self.ctx = ctx
                            self.broadcast({"kind": "ctx", "data": ctx})
                        except json.JSONDecodeError:
                            with self.lock:
                                self.logs.append(line)
                            self.broadcast({"kind": "log", "data": line})
                    else:
                        m = PFARM_RE.search(line)
                        if m:
                            perf = {
                                "fps": float(m.group(1)),
                                "cpu": float(m.group(2)),
                                "te_wait": float(m.group(3)),
                                "q_wait": float(m.group(4)),
                                "te_hz": float(m.group(5)),
                                "day": int(m.group(6)),
                                "gold": int(m.group(7)),
                                "eggs": int(m.group(8)),
                                "ai_on": int(m.group(9)) == 1,
                                "ai_status": int(m.group(10)),
                                "sram": int(m.group(11)),
                                "psram": int(m.group(12)),
                            }
                            with self.lock:
                                self.perf = perf
                            self.broadcast({"kind": "perf", "data": perf})
                        with self.lock:
                            self.logs.append(line)
                        self.broadcast({"kind": "log", "data": line})
            except Exception as e:
                self._set_conn(False, str(e))
                with self.lock:
                    if self.ser:
                        try:
                            self.ser.close()
                        except Exception:
                            pass
                        self.ser = None
                time.sleep(1.2)


def make_handler(hub: ConsoleHub):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            return

        def _send_json(self, obj: dict, code: int = 200):
            body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            p = urlparse(self.path).path
            if p == "/":
                body = HTML_PAGE.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif p == "/api/snapshot":
                self._send_json(hub.snapshot())
            elif p == "/events":
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream; charset=utf-8")
                self.send_header("Cache-Control", "no-cache")
                self.send_header("Connection", "keep-alive")
                self.end_headers()
                q = hub.subscribe()
                try:
                    self.wfile.write(b": connected\n\n")
                    self.wfile.flush()
                    while not hub.stop_evt.is_set():
                        try:
                            raw = q.get(timeout=15)
                            self.wfile.write(f"data: {raw}\n\n".encode("utf-8"))
                            self.wfile.flush()
                        except queue.Empty:
                            self.wfile.write(b": ping\n\n")
                            self.wfile.flush()
                except Exception:
                    pass
                finally:
                    hub.unsubscribe(q)
            else:
                self._send_json({"error": "not found"}, 404)

        def do_POST(self):
            if urlparse(self.path).path != "/api/send":
                self._send_json({"error": "not found"}, 404)
                return
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(min(length, 4096))
            try:
                obj = json.loads(raw.decode("utf-8"))
                ok, err = hub.send_line(str(obj.get("line", "")))
                self._send_json({"ok": ok, "error": err}, 200 if ok else 400)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 400)

    return Handler


def main():
    ap = argparse.ArgumentParser(description="Pocket Farm DeepSeek Serial/Web Console")
    ap.add_argument("--port", default="", help="Serial port (default: auto-detect /dev/cu.usbmodem*)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port-http", type=int, default=8765)
    args = ap.parse_args()

    serial_port = detect_port(args.port)
    hub = ConsoleHub(serial_port, args.baud)
    t = threading.Thread(target=hub.run_reader, daemon=True)
    t.start()

    srv = ThreadingHTTPServer((args.host, args.port_http), make_handler(hub))
    print(f"Pocket Farm AI Console ready: http://{args.host}:{args.port_http}  (serial: {serial_port})", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        hub.stop_evt.set()
        srv.server_close()


if __name__ == "__main__":
    main()
