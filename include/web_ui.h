// ============================================================================
// web_ui.h - Interfaz web embebida (HTML + CSS + JS, sin recursos externos)
//
// Se sirve desde PROGMEM. La pagina consulta /api/status periodicamente y
// envia formularios URL-encoded a /api/test, /api/sequence y /api/config.
// Version 4: brillo 0..100 %, fader por canal y editor de secuencia de
// iluminacion (hasta 10 pasos de 30 s).
// ============================================================================

#pragma once

#include <Arduino.h>

static const char kWebUiHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LumenVía — Iluminación de edificios</title>
<style>
:root{--bg:#f4f5f7;--fg:#1c2430;--card:#fff;--line:#d8dde5;--accent:#0b6bcb;--accent-fg:#fff;--ok:#1b8a3a;--err:#c62828;--muted:#5a6675}
@media (prefers-color-scheme: dark){:root{--bg:#11161d;--fg:#e7edf3;--card:#1a222c;--line:#2c3846;--accent:#3d9bff;--accent-fg:#08121c;--ok:#4cc270;--err:#ff6b6b;--muted:#93a1b1}}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--fg);line-height:1.35}
header{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:14px 16px;max-width:860px;margin:0 auto}
h1{font-size:1.15rem;margin:0}
h2{font-size:1.05rem;margin:0 0 10px}
h3{font-size:.98rem;margin:16px 0 8px}
main{max-width:860px;margin:0 auto;padding:0 16px 40px}
section{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin-bottom:14px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:10px}
.card{border:1px solid var(--line);border-radius:10px;padding:10px;display:flex;flex-direction:column;gap:8px;background:var(--bg)}
.card-head{display:flex;justify-content:space-between;align-items:center;gap:8px}
.badge{font-size:.75rem;padding:2px 8px;border-radius:999px;font-weight:600}
.badge.on{background:var(--ok);color:#fff}
.badge.off{background:var(--line);color:var(--fg)}
.sub{font-size:.8rem;color:var(--muted)}
label{display:flex;flex-direction:column;gap:4px;font-size:.85rem}
input[type=number],input[type=text],select{font:inherit;padding:8px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--fg);width:100%}
input[type=range]{width:100%;accent-color:var(--accent)}
.row{display:flex;flex-wrap:wrap;gap:14px}
.check{flex-direction:row;align-items:center;gap:8px;font-size:.95rem}
.check input{width:20px;height:20px}
.modes{display:flex;flex-wrap:wrap;gap:16px;margin-bottom:10px}
.fields{margin:8px 0 4px}
.btnrow{display:flex;gap:6px;flex-wrap:wrap}
button{font:inherit;border:0;border-radius:8px;padding:9px 12px;cursor:pointer;background:var(--line);color:var(--fg);min-height:40px}
button:disabled{opacity:.45;cursor:default}
button.sm{flex:1;padding:8px 6px;font-size:.85rem;min-height:36px}
button.tiny{padding:6px 10px;font-size:.8rem;min-height:32px}
button.on{background:var(--ok);color:#fff}
button.off{background:#68717c;color:#fff}
button.blink{background:#8a6d1f;color:#fff}
button.primary{background:var(--accent);color:var(--accent-fg);font-weight:600}
button.danger{background:var(--err);color:#fff}
.actions{display:flex;flex-wrap:wrap;gap:8px;margin-top:14px}
.actions button{flex:1 1 180px}
.msg{margin:10px 0 0;font-size:.9rem;min-height:1.2em}
.msg.ok{color:var(--ok)}
.msg.err{color:var(--err)}
.pill{font-size:.78rem;padding:4px 10px;border-radius:999px;background:var(--line);white-space:nowrap}
.pill.ok{background:var(--ok);color:#fff}
.pill.bad{background:var(--err);color:#fff}
.hint{font-size:.82rem;color:var(--muted);margin:0 0 10px}
.kv{display:flex;justify-content:space-between;gap:12px;padding:5px 0;border-bottom:1px dashed var(--line);font-size:.86rem}
.kv:last-child{border-bottom:0}
pre{white-space:pre-wrap;font-size:.78rem;margin:8px 0 0;color:var(--muted)}
details{margin-top:10px}
summary{cursor:pointer;font-size:.86rem}
.filerow{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.filerow input[type=file]{flex:1 1 220px;color:var(--fg);font:inherit}
.slider-row{display:flex;align-items:center;gap:8px}
.slider-row span{min-width:46px;text-align:right}
.seq-head{display:flex;justify-content:space-between;align-items:center;gap:10px;margin-bottom:10px;flex-wrap:wrap}
.seq-head .btnrow{flex:1 1 auto;max-width:280px}
.seq-list{display:flex;flex-direction:column;gap:8px}
.step-card{border:1px solid var(--line);border-radius:10px;padding:10px;background:var(--bg)}
.step-head{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px;flex-wrap:wrap}
.step-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(118px,1fr));gap:6px}
.step-grid label{font-size:.78rem;gap:2px}
.step-grid select{padding:6px}
</style>
</head>
<body>
<header>
  <h1>LumenVía <span class="sub">· Iluminación de edificios</span></h1>
  <span id="conn" class="pill">Conectando…</span>
</header>
<main>
  <section>
    <h2>Estado de los LED y prueba manual</h2>
    <p class="hint">Las pruebas de brillo (0–100 %), ON/OFF/BLINK son inmediatas y no se guardan en la configuración. El brillo y los cambios de estado aplican el fader configurado del canal.</p>
    <div id="channels" class="grid"></div>
  </section>

  <section>
    <h2>Secuencia de iluminación</h2>
    <p class="hint">Hasta 10 pasos de 30 s cada uno, en bucle. En cada paso, cada canal puede estar apagado, encendido, en flash tipo TV o en parpadeo de fluorescente averiada. Guarda la configuración para aplicar los cambios; «Saltar aquí» inicia la secuencia en ese paso (con la secuencia guardada).</p>
    <div class="seq-head">
      <span id="seqState" class="pill">Detenida</span>
      <div class="btnrow">
        <button id="seqStartBtn" class="sm primary" disabled>Iniciar</button>
        <button id="seqStopBtn" class="sm off" disabled>Detener</button>
      </div>
    </div>
    <div id="seqSteps" class="seq-list"></div>
    <div class="actions">
      <button id="seqAddBtn">Añadir paso</button>
    </div>
    <p id="seqMsg" class="msg"></p>
  </section>

  <section>
    <h2>Estado de las comunicaciones</h2>
    <div id="comms"></div>
    <details><summary>Registro de eventos</summary><pre id="events"></pre></details>
  </section>

  <section>
    <h2>Configuración</h2>
    <h3>Control de LEDs</h3>
    <div class="modes">
      <label class="check"><input type="radio" name="ledmode" id="ledDirect" value="0"> LEDs directos (CN_LED1..8 por GPIO)</label>
      <label class="check"><input type="radio" name="ledmode" id="ledWs2812" value="1"> Tira WS2812B (8 LEDs en GPIO2)</label>
    </div>
    <p class="hint" id="ledModeHint"></p>

    <h3>Modo de enlace</h3>
    <div class="modes">
      <label class="check"><input type="radio" name="mode" id="modeDcc" value="0"> Modo DCC</label>
      <label class="check"><input type="radio" name="mode" id="modeEspNow" value="1"> Modo ESP-NOW (nodo hijo)</label>
    </div>

    <div id="dccFields" class="fields">
      <label>Dirección DCC base (canal 1)
        <input type="number" id="dccBase" min="1" max="2037" step="1" inputmode="numeric">
      </label>
      <p class="hint">Los canales 1..8 usan las direcciones base .. base+7 (máximo 2044).</p>
    </div>

    <div id="espnowFields" class="fields">
      <label>MAC del nodo root
        <input type="text" id="rootMac" placeholder="AA:BB:CC:DD:EE:FF" maxlength="17" autocapitalize="characters" spellcheck="false">
      </label>
      <label>ID del primer canal que controla este nodo
        <input type="number" id="firstChan" min="1" max="65528" step="1" inputmode="numeric">
      </label>
      <p class="hint">Este nodo es un nodo hijo de la malla en estrella ESP-NOW: se registra ante el nodo root al arrancar y mantiene su estado vivo con latidos periódicos. El root distribuye los comandos a todos los hijos; este nodo atiende los IDs globales N .. N+7. Canal de radio: 1.</p>
    </div>

    <h3>Canales: comportamiento y fader</h3>
    <div id="channelConfig" class="grid"></div>

    <div class="actions">
      <button id="saveBtn" class="primary">Guardar configuración</button>
      <button id="resetBtn" class="danger">Restaurar valores predeterminados</button>
      <button id="rebootBtn">Reiniciar dispositivo</button>
    </div>
    <p id="msg" class="msg"></p>
  </section>

  <section>
    <h2>Actualización de firmware (OTA)</h2>
    <p class="hint">Selecciona el archivo firmware.bin compilado (p. ej. .pio/build/esp32c3/firmware.bin). La imagen se instala en la partición OTA y el dispositivo se reinicia. No desconectes la alimentación durante el proceso.</p>
    <div class="filerow">
      <input type="file" id="otaFile" accept=".bin,application/octet-stream">
      <button id="otaBtn" class="primary">Actualizar firmware</button>
    </div>
    <p id="otaMsg" class="msg"></p>
  </section>
</main>
<script>
const $ = (id) => document.getElementById(id);
let formLoaded = false;
let otaUploading = false;
let seqSteps = [];

const SEQ_ACTIONS = ['Apagado', 'Encendido', 'Flash TV', 'Flash fluorescente'];

function buildChannelCards() {
  const live = $('channels');
  const cfg = $('channelConfig');
  for (let i = 0; i < 8; i++) {
    const n = i + 1;
    const card = document.createElement('div');
    card.className = 'card';
    card.innerHTML = `
      <div class="card-head">
        <strong>Canal ${n} <span class="sub">CN_LED${n}</span></strong>
        <span id="live-${i}" class="badge off">APAGADO</span>
      </div>
      <div class="sub" id="live-src-${i}">Comando: OFF · Origen: NONE</div>
      <div class="slider-row">
        <input type="range" id="bright-${i}" min="0" max="100" step="1" value="0" aria-label="Brillo canal ${n}">
        <span class="sub" id="bright-val-${i}">0 %</span>
      </div>
      <div class="btnrow">
        <button class="sm on" data-ch="${n}" data-state="on">Encender</button>
        <button class="sm off" data-ch="${n}" data-state="off">Apagar</button>
        <button class="sm blink" data-ch="${n}" data-state="blink">Parpadeo</button>
      </div>`;
    live.appendChild(card);

    const c2 = document.createElement('div');
    c2.className = 'card';
    c2.innerHTML = `
      <div class="card-head"><strong>Canal ${n}</strong><span class="sub">CN_LED${n}</span></div>
      <div class="sub" id="chaddr-${i}"></div>
      <label>Comportamiento
        <select id="beh-${i}">
          <option value="0">Fijo</option>
          <option value="1">Parpadeo</option>
        </select>
      </label>
      <label>Periodo de parpadeo (ms)
        <input type="number" id="per-${i}" min="100" max="60000" step="50" inputmode="numeric">
      </label>
      <label>Tiempo de fader (ms, 0 = instantáneo)
        <input type="number" id="fade-${i}" min="0" max="60000" step="100" inputmode="numeric">
      </label>`;
    cfg.appendChild(c2);
  }
  live.querySelectorAll('button').forEach((b) => {
    b.addEventListener('click', () => testChannel(b.dataset.ch, b.dataset.state));
  });
  for (let i = 0; i < 8; i++) {
    const slider = $('bright-' + i);
    slider.addEventListener('input', () => {
      $('bright-val-' + i).textContent = slider.value + ' %';
    });
    slider.addEventListener('change', () => testBrightness(i, slider.value));
  }
}

function updateLedModeUI() {
  const direct = $('ledDirect').checked;
  $('ledModeHint').textContent = direct
    ? 'Salidas directas CN_LED1..CN_LED8 (MOSFET low-side o ULN2803 en GPIO) con PWM por software y brillo 0–100 %.'
    : 'Tira WS2812B de 8 LEDs en GPIO2: el canal i controla el LED i en blanco fijo con brillo 0–100 %. Las salidas directas quedan desactivadas.';
}

function updateModeUI() {
  const isDcc = $('modeDcc').checked;
  $('dccFields').style.display = isDcc ? '' : 'none';
  $('espnowFields').style.display = isDcc ? 'none' : '';
  const base = parseInt($('dccBase').value, 10) || 0;
  const first = parseInt($('firstChan').value, 10) || 0;
  for (let i = 0; i < 8; i++) {
    $('chaddr-' + i).textContent = isDcc
      ? 'Dirección DCC: ' + (base + i)
      : 'ID global: ' + (first + i);
  }
}

function renderSequenceEditor() {
  const host = $('seqSteps');
  host.innerHTML = '';
  seqSteps.forEach((actions, s) => {
    const card = document.createElement('div');
    card.className = 'step-card';
    const head = document.createElement('div');
    head.className = 'step-head';
    const title = document.createElement('strong');
    title.textContent = 'Paso ' + (s + 1);
    head.appendChild(title);
    const btns = document.createElement('div');
    btns.className = 'btnrow';
    const jumpBtn = document.createElement('button');
    jumpBtn.className = 'tiny';
    jumpBtn.textContent = 'Saltar aquí';
    jumpBtn.addEventListener('click', () => sequenceControl('jump', s));
    const delBtn = document.createElement('button');
    delBtn.className = 'tiny danger';
    delBtn.textContent = 'Quitar';
    delBtn.addEventListener('click', () => {
      seqSteps.splice(s, 1);
      renderSequenceEditor();
    });
    btns.appendChild(jumpBtn);
    btns.appendChild(delBtn);
    head.appendChild(btns);
    card.appendChild(head);
    const grid = document.createElement('div');
    grid.className = 'step-grid';
    for (let c = 0; c < 8; c++) {
      const label = document.createElement('label');
      label.textContent = 'Canal ' + (c + 1);
      const sel = document.createElement('select');
      SEQ_ACTIONS.forEach((name, value) => {
        const opt = document.createElement('option');
        opt.value = String(value);
        opt.textContent = name;
        sel.appendChild(opt);
      });
      sel.value = String(actions[c] | 0);
      sel.addEventListener('change', () => {
        seqSteps[s][c] = parseInt(sel.value, 10);
      });
      label.appendChild(sel);
      grid.appendChild(label);
    }
    card.appendChild(grid);
    host.appendChild(card);
  });
  if (seqSteps.length === 0) {
    const p = document.createElement('p');
    p.className = 'hint';
    p.textContent = 'Sin pasos definidos. Pulsa «Añadir paso» para crear la secuencia.';
    host.appendChild(p);
  }
  $('seqAddBtn').disabled = seqSteps.length >= 10;
}

function updateSequenceStatus(d) {
  const seq = d.sequence || { running: false, step: 0, stepCount: 0 };
  const pill = $('seqState');
  if (seq.running) {
    pill.textContent = 'En curso · paso ' + (seq.step + 1) + ' / ' + seq.stepCount;
    pill.className = 'pill ok';
  } else if (seq.stepCount > 0) {
    pill.textContent = 'Detenida · ' + seq.stepCount + (seq.stepCount === 1 ? ' paso' : ' pasos');
    pill.className = 'pill';
  } else {
    pill.textContent = 'Sin secuencia';
    pill.className = 'pill';
  }
  $('seqStartBtn').disabled = seq.running || seq.stepCount === 0;
  $('seqStopBtn').disabled = !seq.running;
  return seq;
}

function renderConfig(d) {
  const c = d.config;
  $('ledDirect').checked = (c.ledMode === 0);
  $('ledWs2812').checked = (c.ledMode === 1);
  updateLedModeUI();
  $('modeDcc').checked = (c.linkMode === 0);
  $('modeEspNow').checked = (c.linkMode === 1);
  $('dccBase').value = c.dccBaseAddress;
  $('firstChan').value = c.firstChannelId;
  $('rootMac').value = c.rootMac || '';
  for (let i = 0; i < 8; i++) {
    $('beh-' + i).value = String(c.channels[i].behavior);
    $('per-' + i).value = c.channels[i].period;
    $('fade-' + i).value = c.channels[i].fade;
  }
  seqSteps = [];
  const count = c.seqCount || 0;
  for (let s = 0; s < count; s++) {
    const row = (c.seqSteps && c.seqSteps[s]) ? c.seqSteps[s].slice(0, 8) : [];
    while (row.length < 8) row.push(0);
    seqSteps.push(row.map((v) => v | 0));
  }
  renderSequenceEditor();
  updateModeUI();
}

function applyStatus(d) {
  for (let i = 0; i < 8; i++) {
    const l = d.lighting[i];
    const badge = $('live-' + i);
    let label = l.on ? 'ENCENDIDO' : 'APAGADO';
    if (l.cmd === 'BLINK') label = l.on ? 'PARPADEO (ON)' : 'PARPADEO (OFF)';
    badge.textContent = label;
    badge.className = 'badge ' + (l.on ? 'on' : 'off');
    $('live-src-' + i).textContent = 'Comando: ' + l.cmd + ' · Origen: ' + l.src;
    const slider = $('bright-' + i);
    if (document.activeElement !== slider) slider.value = l.bright;
    $('bright-val-' + i).textContent = l.bright + ' %';
  }
  const seq = updateSequenceStatus(d);
  const c = d.config, dcc = d.dcc, esp = d.espnow;
  const modeText = (c.linkMode === 0)
    ? 'DCC (base ' + c.dccBaseAddress + '..' + (c.dccBaseAddress + 7) + ')'
    : 'ESP-NOW hijo (root ' + (c.rootMac || 'sin MAC') + ', IDs ' + c.firstChannelId + '..' + (c.firstChannelId + 7) + ')';
  $('comms').innerHTML =
    `<div class="kv"><span>Control de LEDs</span><span>${c.ledMode === 0 ? 'Directo (8 GPIO, PWM software)' : 'Tira WS2812B (GPIO2)'}</span></div>` +
    `<div class="kv"><span>Modo de enlace</span><span>${modeText}</span></div>` +
    `<div class="kv"><span>DCC</span><span>${dcc.enabled ? (dcc.signal ? 'Activo (señal OK)' : 'Habilitado, sin señal') : 'Desactivado'}</span></div>` +
    `<div class="kv"><span>DCC paquetes / errores</span><span>${dcc.packets} / ${dcc.errors}</span></div>` +
    `<div class="kv"><span>ESP-NOW</span><span>${esp.enabled ? (esp.activity ? 'Activo' : 'Habilitado, en espera') : 'Desactivado'}</span></div>` +
    `<div class="kv"><span>ESP-NOW rx / rech. / no autoriz. / anuncios / latidos</span><span>${esp.received} / ${esp.rejected} / ${esp.unauthorized} / ${esp.announces} / ${esp.heartbeats}</span></div>` +
    `<div class="kv"><span>Secuencia</span><span>${seq.running ? 'En curso · paso ' + (seq.step + 1) + '/' + seq.stepCount : 'Detenida'}</span></div>` +
    `<div class="kv"><span>Tiempo encendido</span><span>${Math.floor(d.uptimeMs / 1000)} s</span></div>` +
    `<div class="kv"><span>Heap libre / mínimo</span><span>${d.heap} / ${d.minHeap} B</span></div>` +
    `<div class="kv"><span>Bucle: iteraciones / máx.</span><span>${d.loopIterations} / ${d.loopMaxUs} µs</span></div>` +
    `<div class="kv"><span>Configuración</span><span>${c.dirty ? 'Cambios sin guardar' : 'Guardada'}</span></div>`;
  const ev = (d.events || []).slice(-14).map((e) => '[' + e.t + ' ms] ' + e.l + ': ' + e.m).join('\n');
  $('events').textContent = ev || '(sin eventos)';

  if (!formLoaded) {
    renderConfig(d);
    formLoaded = true;
    $('conn').textContent = 'Conectado';
    $('conn').className = 'pill ok';
  }
}

function setMsg(text, cls) {
  const el = $('msg');
  el.textContent = text;
  el.className = 'msg ' + (cls || '');
}

function setSeqMsg(text, cls) {
  const el = $('seqMsg');
  el.textContent = text;
  el.className = 'msg ' + (cls || '');
}

async function refreshStatus() {
  if (otaUploading) return;
  try {
    const res = await fetch('/api/status', { cache: 'no-store' });
    if (!res.ok) throw new Error('HTTP ' + res.status);
    const d = await res.json();
    applyStatus(d);
  } catch (e) {
    $('conn').textContent = 'Sin conexión';
    $('conn').className = 'pill bad';
  }
}

async function testChannel(ch, state) {
  try {
    const res = await fetch('/api/test?ch=' + encodeURIComponent(ch) + '&state=' + encodeURIComponent(state), { method: 'POST' });
    if (res.ok) await refreshStatus();
  } catch (e) { /* la siguiente actualizacion mostrara el estado */ }
}

async function testBrightness(chZeroBased, value) {
  try {
    const res = await fetch('/api/test?ch=' + encodeURIComponent(chZeroBased + 1) + '&bright=' + encodeURIComponent(value), { method: 'POST' });
    if (res.ok) await refreshStatus();
  } catch (e) { /* la siguiente actualizacion mostrara el estado */ }
}

async function sequenceControl(op, step) {
  let url = '/api/sequence?op=' + encodeURIComponent(op);
  if (step !== undefined) url += '&step=' + encodeURIComponent(step);
  try {
    const res = await fetch(url, { method: 'POST' });
    const d = await res.json();
    if (d.ok) {
      setSeqMsg('', '');
      await refreshStatus();
    } else {
      setSeqMsg('Error: ' + (d.error || 'operación fallida'), 'err');
    }
  } catch (e) {
    setSeqMsg('Error de comunicación con el dispositivo.', 'err');
  }
}

function setOtaMsg(text, cls) {
  const el = $('otaMsg');
  el.textContent = text;
  el.className = 'msg ' + (cls || '');
}

function collectConfig() {
  const p = new URLSearchParams();
  p.set('ledmode', $('ledWs2812').checked ? '1' : '0');
  p.set('mode', $('modeEspNow').checked ? '1' : '0');
  p.set('base', $('dccBase').value);
  p.set('rootmac', $('rootMac').value.trim());
  p.set('firstchan', $('firstChan').value);
  for (let i = 0; i < 8; i++) {
    p.set('beh' + i, $('beh-' + i).value);
    p.set('per' + i, $('per-' + i).value);
    p.set('fade' + i, $('fade-' + i).value);
  }
  p.set('seqcount', String(seqSteps.length));
  for (let s = 0; s < seqSteps.length; s++) {
    for (let c = 0; c < 8; c++) {
      p.set('s' + s + 'c' + c, String(seqSteps[s][c] | 0));
    }
  }
  return p;
}

async function postForm(url, params) {
  const res = await fetch(url, {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: params ? params.toString() : ''
  });
  return res.json();
}

$('saveBtn').addEventListener('click', async () => {
  setMsg('Guardando…', '');
  try {
    const d = await postForm('/api/config', collectConfig());
    if (d.ok) {
      applyStatus(d);
      renderConfig(d);
      setMsg('Configuración guardada correctamente.', 'ok');
    } else {
      setMsg('Error: ' + (d.error || 'no se pudo guardar la configuración'), 'err');
    }
  } catch (e) {
    setMsg('Error de comunicación con el dispositivo.', 'err');
  }
});

$('resetBtn').addEventListener('click', async () => {
  if (!confirm('¿Restaurar los valores predeterminados de fábrica?')) return;
  setMsg('Restaurando…', '');
  try {
    const d = await postForm('/api/reset', null);
    if (d.ok) {
      applyStatus(d);
      renderConfig(d);
      setMsg('Valores predeterminados restaurados.', 'ok');
    } else {
      setMsg('Error: ' + (d.error || 'no se pudo restaurar'), 'err');
    }
  } catch (e) {
    setMsg('Error de comunicación con el dispositivo.', 'err');
  }
});

$('rebootBtn').addEventListener('click', async () => {
  if (!confirm('¿Reiniciar el dispositivo? Saldrá del modo configuración.')) return;
  try {
    await postForm('/api/reboot', null);
    setMsg('Reiniciando…', '');
  } catch (e) { /* el dispositivo puede cortar la conexión */ }
});

['modeDcc', 'modeEspNow', 'dccBase', 'firstChan'].forEach((id) => {
  $(id).addEventListener('input', updateModeUI);
  $(id).addEventListener('change', updateModeUI);
});
['ledDirect', 'ledWs2812'].forEach((id) => {
  $(id).addEventListener('change', updateLedModeUI);
});
$('seqAddBtn').addEventListener('click', () => {
  if (seqSteps.length >= 10) return;
  seqSteps.push([0, 0, 0, 0, 0, 0, 0, 0]);
  renderSequenceEditor();
});
$('seqStartBtn').addEventListener('click', () => sequenceControl('start'));
$('seqStopBtn').addEventListener('click', () => sequenceControl('stop'));

$('otaBtn').addEventListener('click', async () => {
  const file = $('otaFile').files[0];
  if (!file) {
    setOtaMsg('Selecciona un archivo firmware.bin.', 'err');
    return;
  }
  if (!confirm('¿Actualizar el firmware con "' + file.name + '"? El dispositivo se reiniciará.')) return;
  const fd = new FormData();
  fd.append('firmware', file, file.name);
  otaUploading = true;
  setOtaMsg('Subiendo firmware… no desconectes la alimentación.', '');
  try {
    const res = await fetch('/api/ota', { method: 'POST', body: fd });
    const d = await res.json();
    if (res.ok && d.ok) {
      setOtaMsg('Firmware actualizado. Reiniciando…', 'ok');
      $('conn').textContent = 'Reiniciando…';
      $('conn').className = 'pill';
    } else {
      otaUploading = false;
      setOtaMsg('Error: ' + (d.error || 'actualización fallida'), 'err');
    }
  } catch (e) {
    otaUploading = false;
    setOtaMsg('Error de comunicación con el dispositivo.', 'err');
  }
});

buildChannelCards();
refreshStatus();
setInterval(() => { if (!otaUploading) refreshStatus(); }, 2000);
</script>
</body>
</html>
)rawliteral";
