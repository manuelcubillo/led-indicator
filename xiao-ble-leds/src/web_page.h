/**
 * @file web_page.h
 * @brief Monitor page served at "/". Plain HTML/CSS/JS, no external assets
 *        (the board may be its own access point, without internet).
 */
#pragma once

static const char WEB_PAGE[] = R"HTML(<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>led_indicator</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--mut:#6b7385;--line:#e2e5ea;
--ok:#1f9d55;--bad:#c53030;--rx:#2b6cb0;--tx:#6b46c1;--act:#b7791f;--info:#4a5568}
@media (prefers-color-scheme:dark){:root{--bg:#12151b;--card:#1b1f27;--fg:#e6e9ef;
--mut:#8b93a5;--line:#2a303b;--rx:#63b3ed;--tx:#b794f4;--act:#f6ad55;--info:#a0aec0}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{padding:14px 16px;border-bottom:1px solid var(--line);display:flex;gap:10px;align-items:center;flex-wrap:wrap}
h1{font-size:17px;margin:0;margin-right:auto}
h2{font-size:13px;text-transform:uppercase;letter-spacing:.05em;color:var(--mut);margin:0 0 10px}
main{max-width:1100px;margin:0 auto;padding:16px;display:grid;gap:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px}
.grid{display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(220px,1fr))}
.pill{font-size:12px;padding:3px 9px;border-radius:99px;border:1px solid var(--line);white-space:nowrap}
.pill.on{color:var(--ok);border-color:var(--ok)}.pill.off{color:var(--bad);border-color:var(--bad)}
.kv{display:grid;grid-template-columns:auto 1fr;gap:4px 12px}.kv dt{color:var(--mut)}.kv dd{margin:0;font-variant-numeric:tabular-nums}
.leds{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.led{text-align:center}.led b{display:block;margin-top:6px}.led small{color:var(--mut)}
.bulb{width:46px;height:46px;border-radius:50%;margin:0 auto;border:2px solid var(--line);background:var(--line)}
@keyframes blink{50%{opacity:.08}}
form{display:flex;gap:8px;flex-wrap:wrap}
input{flex:1;min-width:160px;padding:8px 10px;border-radius:7px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit}
button{padding:8px 12px;border-radius:7px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit;cursor:pointer}
button.primary{background:var(--rx);color:#fff;border-color:var(--rx)}
.quick{display:flex;gap:6px;flex-wrap:wrap;margin-top:8px}.quick button{font-size:12px;padding:5px 9px}
.log{max-height:420px;overflow:auto;font:12px/1.5 ui-monospace,SFMono-Regular,Menlo,monospace}
.row{display:grid;grid-template-columns:72px 38px 58px 1fr;gap:8px;padding:3px 0;border-bottom:1px solid var(--line)}
.row .t{color:var(--mut);text-align:right}.k-RX{color:var(--rx)}.k-TX{color:var(--tx)}.k-ACTION{color:var(--act)}
.k-INFO{color:var(--info)}.k-ERROR{color:var(--bad)}
.mini{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:12px}
.mini input{flex:0 0 64px;min-width:0;padding:6px 7px}.mini input.wide{flex:1 1 140px}
.mini button{padding:6px 10px}
.msg{font-size:12.5px;color:var(--mut);margin:8px 0 0;min-height:1em}.msg.err{color:var(--bad)}
.legend{color:var(--mut);font-size:12.5px;margin:0}.legend b{font-weight:600}
.sigs{width:100%;border-collapse:collapse;margin-top:12px}
.sigs th{font-weight:500;color:var(--mut);font-size:12px;text-align:left;padding:0 6px 6px}
.sigs td{padding:6px;border-top:1px solid var(--line);vertical-align:middle}
.sigs select,.sigs input{min-width:0;width:100%;padding:6px 7px}
.sigs input[type=number]{max-width:96px}
.sigs .acts{white-space:nowrap;display:flex;gap:4px}.sigs .acts button{font-size:12px;padding:5px 8px}
.sigs tr.dirty td:first-child b::after{content:" •";color:var(--act)}
.sigs .pill{display:inline-block;margin-top:3px}
.pill.shown{color:var(--act);border-color:var(--act)}
.sigfoot{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-top:12px;color:var(--mut);font-size:13px}
.sigfoot input{flex:0 0 90px;min-width:0;padding:6px 7px}
select{padding:8px 10px;border-radius:7px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit}
@media (max-width:760px){.sigs thead{display:none}.sigs tr{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;padding:8px 0;border-top:1px solid var(--line)}
.sigs td{border:0;padding:0}.sigs td:first-child,.sigs td.acts{grid-column:1/-1}.sigs td[data-l]::before{content:attr(data-l);display:block;color:var(--mut);font-size:11px}}
@media (max-width:520px){.row{grid-template-columns:58px 32px 50px 1fr}}
</style>
</head>
<body>
<header>
  <h1>led_indicator · monitor</h1>
  <span id="ble" class="pill">BLE …</span>
  <span id="wifi" class="pill">Wi-Fi …</span>
  <span id="link" class="pill">web …</span>
</header>
<main>
  <section class="grid">
    <div class="card"><h2>LEDs</h2><div class="leds" id="leds"></div></div>
    <div class="card"><h2>Estado</h2><dl class="kv">
      <dt>Firmware</dt><dd id="fw">–</dd>
      <dt>Uptime</dt><dd id="up">–</dd>
      <dt>Hora local</dt><dd id="time">–</dd>
      <dt>Franja sueño</dt><dd id="sched">–</dd>
      <dt>Batería</dt><dd id="bat">–</dd>
      <dt>Temp. chip</dt><dd id="temp" title="Sensor interno del ESP32-C6: temperatura del chip, no del ambiente">–</dd>
      <dt>Cliente BLE</dt><dd id="peer">–</dd>
      <dt>Pulsador</dt><dd><span id="btn" class="pill">–</span> <small id="btnCount"></small></dd>
    </dl></div>
    <div class="card"><h2>Red</h2><dl class="kv">
      <dt>Modo</dt><dd id="wmode">–</dd>
      <dt>SSID</dt><dd id="wssid">–</dd>
      <dt>IP</dt><dd id="wip">–</dd>
      <dt>RSSI</dt><dd id="wrssi">–</dd>
      <dt>Red guardada</dt><dd id="wsta">–</dd>
    </dl>
    <form class="mini" id="wifiForm" autocomplete="off">
      <input class="wide" id="wifiSsid" placeholder="SSID" maxlength="32">
      <input class="wide" id="wifiPass" type="password" placeholder="Contraseña" maxlength="63">
      <button class="primary">Conectar</button>
    </form>
    <p class="msg" id="wifiMsg"></p></div>
    <div class="card"><h2>Franja de sueño</h2>
    <p class="legend">Deep sleep diario en hora local. Puede cruzar la medianoche (p. ej. 23 → 7).
      El pulsador la despierta en cualquier momento.</p>
    <form class="mini" id="schedForm">
      <span>De</span><input id="schedStart" type="number" min="0" max="23" step="1">
      <span>a</span><input id="schedEnd" type="number" min="0" max="23" step="1"> <span>h</span>
      <button class="primary">Guardar</button>
      <button type="button" id="schedOff">Desactivar</button>
    </form>
    <p class="msg" id="schedMsg"></p></div>
  </section>

  <section class="card">
    <h2>Señales del PC</h2>
    <p class="legend">El PC solo avisa de qué está en uso (<code>mic on</code>, <code>cam off</code>…).
      Aquí eliges qué hace la placa con cada aviso. Se guarda en la placa y se aplica al momento.
      Si dos señales usan el mismo LED, manda la primera de la lista.</p>
    <table class="sigs"><thead><tr><th>Señal</th><th>LED</th><th>Modo</th><th>Periodo (ms)</th>
      <th>Brillo (%)</th><th></th></tr></thead>
      <tbody id="sigs"></tbody></table>
    <div class="sigfoot">
      <span>Apagar una señal si el PC no da noticias en</span>
      <input id="sigTimeout" type="number" min="0" max="3600" step="1"> <span>s (0 = nunca)</span>
      <button type="button" id="sigTimeoutSave">Guardar</button>
    </div>
  </section>

  <section class="card">
    <h2>Enviar comando (mismo protocolo que por BLE)</h2>
    <form id="f"><input id="cmd" placeholder="p. ej. red blink 300" autocomplete="off">
      <button class="primary">Enviar</button></form>
    <div class="quick" id="quick"></div>
  </section>

  <section class="card">
    <h2>Eventos en vivo</h2>
    <p class="legend"><b class="k-RX">RX</b> comando recibido ·
      <b class="k-ACTION">ACTION</b> lo que hace la placa ·
      <b class="k-TX">TX</b> respuesta enviada por BLE (notify STATUS) ·
      <b class="k-INFO">INFO</b> conexiones y sistema ·
      <b class="k-ERROR">ERROR</b> comando rechazado</p>
    <div class="log" id="log"></div>
  </section>
</main>
<script>
const $ = id => document.getElementById(id);
const COLORS = {red:"#e53e3e", yellow:"#ecc94b", blue:"#3182ce"};
const QUICK = ["status","all off","mic on","mic off","cam on","cam off","dnd on","dnd off","red blink 500"];
const SIGNALS = {mic:"Micrófono", cam:"Cámara", dnd:"No molestar"};
const LED_OPTS = [["red","Rojo"],["yellow","Amarillo"],["blue","Azul"],["none","Ninguno"]];
let since = 0, failures = 0;

function localEvent(kind, text) {
  addEvents([{ ms: performance.now(), src: "PC", kind, text, local: true }]);
}

QUICK.forEach(c => { const b = document.createElement("button"); b.type = "button";
  b.textContent = c; b.onclick = () => send(c); $("quick").appendChild(b); });

$("f").onsubmit = e => { e.preventDefault(); const c = $("cmd").value.trim(); if (c) send(c); $("cmd").value = ""; };

async function send(c) {
  try {
    await fetch("/api/cmd", {method:"POST", body:new URLSearchParams({cmd:c})});
    poll();
  } catch (e) { console.error(e); localEvent("ERROR", `envío fallido: ${e.message}`); }
}

// ---------------------------------------------------------------- Clock
// The board has no RTC battery and the sleep window needs the local time:
// push this browser's clock (UTC epoch + offset in minutes, DST aware).
function syncTime() {
  const offset = -new Date().getTimezoneOffset();
  return send(`time ${Math.floor(Date.now() / 1000)} ${offset}`);
}

// ---------------------------------------------------------------- Sleep window
let schedDirty = false;
const msg = (id, text, err) => { $(id).textContent = text; $(id).className = "msg" + (err ? " err" : ""); };

["schedStart", "schedEnd"].forEach(id => $(id).addEventListener("input", () => { schedDirty = true; }));
$("schedForm").onsubmit = async e => {
  e.preventDefault();
  const a = Number($("schedStart").value), b = Number($("schedEnd").value);
  const ok = v => Number.isInteger(v) && v >= 0 && v <= 23;
  if (!ok(a) || !ok(b) || a === b) return msg("schedMsg", "Horas no válidas: 0–23 y distintas entre sí.", true);
  await syncTime();
  await send(`sleep ${a} ${b}`);
  schedDirty = false;
  msg("schedMsg", `Guardada: ${a}:00 → ${b}:00 (hora sincronizada con este navegador).`);
};
$("schedOff").onclick = async () => {
  await send("sleep off");
  schedDirty = false;
  msg("schedMsg", "Franja desactivada.");
};

function renderSchedule(sc) {
  $("sched").textContent = sc.enabled ? `${sc.start}:00 → ${sc.end}:00` : "desactivada";
  const editing = [$("schedStart"), $("schedEnd")].includes(document.activeElement);
  if (!schedDirty && !editing) { $("schedStart").value = sc.start; $("schedEnd").value = sc.end; }
}

// ---------------------------------------------------------------- Wi-Fi network
let wifiFilled = false;
$("wifiForm").onsubmit = async e => {
  e.preventDefault();
  const ssid = $("wifiSsid").value.trim(), pass = $("wifiPass").value;
  if (!ssid) return msg("wifiMsg", "Escribe el nombre (SSID) de la red.", true);
  if (pass && (pass.length < 8 || pass.length > 63))
    return msg("wifiMsg", "La contraseña debe tener 8–63 caracteres (vacía si la red es abierta).", true);
  try {
    const r = await fetch("/api/wifi", {method:"POST", body:new URLSearchParams({ssid, pass})});
    const j = await r.json();
    if (!j.ok) return msg("wifiMsg", `Rechazado: ${j.error}`, true);
    $("wifiPass").value = "";
    msg("wifiMsg", `Guardada. La placa se conecta a "${ssid}"; si estás en otra red, esta página dejará ` +
        `de responder. Si no lo consigue, crea su red "led_indicator" (http://192.168.4.1/).`);
  } catch (err) { msg("wifiMsg", `Error: ${err.message}`, true); }
};

function fmtUp(ms) { const s = Math.floor(ms/1000);
  return `${Math.floor(s/3600)}h ${String(Math.floor(s/60)%60).padStart(2,"0")}m ${String(s%60).padStart(2,"0")}s`; }

function renderLeds(leds) {
  $("leds").innerHTML = "";
  for (const l of leds) {
    const lit = l.mode !== "off", c = COLORS[l.name] || "#999";
    const d = document.createElement("div"); d.className = "led";
    const b = document.createElement("div"); b.className = "bulb";
    if (lit) { b.style.background = c; b.style.borderColor = c;
      b.style.opacity = 0.25 + 0.75 * l.brightness / 100;
      b.style.boxShadow = `0 0 ${6 + l.brightness/5}px ${c}`;
      if (l.mode === "blink") b.style.animation = `blink ${l.period_ms}ms steps(1) infinite`; }
    d.appendChild(b);
    d.insertAdjacentHTML("beforeend", `<b>${l.name}</b><small>${l.mode}${l.mode==="blink"?` · ${l.period_ms} ms`:""} · ${l.brightness}%</small>`);
    $("leds").appendChild(d);
  }
}

// ---------------------------------------------------------------- Signal config
// The table is built once; a poll only refreshes rows the user is not editing.
const sigRows = {};
let timeoutDirty = false;

function opt(v, label, sel) { return `<option value="${v}"${v===sel?" selected":""}>${label}</option>`; }

function buildSignalRow(sig) {
  const tr = document.createElement("tr");
  tr.innerHTML = `
    <td><b>${SIGNALS[sig.name] || sig.name}</b> <small>(${sig.name})</small><br><span class="pill"></span></td>
    <td data-l="LED"><select name="led">${LED_OPTS.map(([v,l]) => opt(v,l)).join("")}</select></td>
    <td data-l="Modo"><select name="mode">${opt("on","Fijo")}${opt("blink","Parpadeo")}</select></td>
    <td data-l="Periodo (ms)"><input name="period" type="number" min="50" max="10000" step="50"></td>
    <td data-l="Brillo (%)"><input name="bright" type="number" min="0" max="100" step="5"></td>
    <td class="acts"><button type="button" class="primary" data-a="save">Guardar</button>
      <button type="button" data-a="on" title="Simula el aviso del PC">Probar</button>
      <button type="button" data-a="off">Apagar</button></td>`;
  // dur: not editable here any more, but "cfg" needs it, so the stored value is kept.
  const row = { tr, dirty: false, dur: sig.duration_s, f: n => tr.querySelector(`[name=${n}]`) };
  tr.addEventListener("input", () => { row.dirty = true; tr.classList.add("dirty"); syncSignalRow(row); });
  tr.querySelector("[data-a=save]").onclick = () => saveSignal(sig.name, row);
  tr.querySelector("[data-a=on]").onclick  = () => send(`${sig.name} on`);
  tr.querySelector("[data-a=off]").onclick = () => send(`${sig.name} off`);
  $("sigs").appendChild(tr);
  return row;
}

/** Disable fields that do not apply to the chosen LED / mode. */
function syncSignalRow(row) {
  const none = row.f("led").value === "none";
  row.f("mode").disabled = row.f("bright").disabled = none;
  row.f("period").disabled = none || row.f("mode").value !== "blink";
}

function renderSignals(sigs) {
  if (!sigs) return;
  for (const s of sigs.list) {
    const row = sigRows[s.name] || (sigRows[s.name] = buildSignalRow(s));
    row.dur = s.duration_s;
    const pill = row.tr.querySelector(".pill");
    pill.textContent = s.shown ? "en uso · mostrando" : s.active ? "en uso · sin mostrar" : "sin uso";
    pill.className = "pill " + (s.shown ? "shown" : s.active ? "on" : "");
    if (!row.dirty) {
      row.f("led").value = s.led; row.f("mode").value = s.mode;
      row.f("period").value = s.period_ms; row.f("bright").value = s.brightness;
      syncSignalRow(row);
    }
  }
  if (!timeoutDirty && document.activeElement !== $("sigTimeout")) $("sigTimeout").value = sigs.timeout_s;
}

async function saveSignal(name, row) {
  const num = (n, lo, hi) => Math.min(hi, Math.max(lo, Math.round(Number(row.f(n).value) || 0)));
  const cmd = `cfg ${name} ${row.f("led").value} ${row.f("mode").value} ` +
              `${num("period",50,10000)} ${num("bright",0,100)} ${Math.min(86400, Math.max(0, row.dur | 0))}`;
  row.dirty = false; row.tr.classList.remove("dirty");
  await send(cmd);
}

$("sigTimeout").addEventListener("input", () => { timeoutDirty = true; });
$("sigTimeoutSave").onclick = async () => {
  const v = Math.min(3600, Math.max(0, Math.round(Number($("sigTimeout").value) || 0)));
  timeoutDirty = false;
  await send(`cfg timeout ${v}`);
};

function addEvents(evs) {
  const log = $("log");
  for (const e of evs) {
    const r = document.createElement("div"); r.className = "row";
    const t = e.local ? new Date().toLocaleTimeString() : (e.ms/1000).toFixed(3);
    r.innerHTML = `<span class="t">${t}</span><span>${e.src}</span><span class="k-${e.kind}">${e.kind}</span><span></span>`;
    r.lastChild.textContent = e.text;
    log.prepend(r);
  }
  while (log.children.length > 300) log.lastChild.remove();
}

async function poll() {
  try {
    const r = await fetch(`/api/state?since=${since}`, {cache:"no-store"});
    const s = await r.json();
    if (s.last_seq < since) { since = 0; $("log").innerHTML = ""; return poll(); } // board rebooted
    failures = 0;
    $("link").textContent = "web en vivo"; $("link").className = "pill on";
    $("ble").textContent = s.ble.connected ? "BLE conectado" : "BLE anunciando";
    $("ble").className = "pill " + (s.ble.connected ? "on" : "");
    $("wifi").textContent = `Wi-Fi ${s.wifi.mode}`; $("wifi").className = "pill on";
    $("up").textContent = fmtUp(s.uptime_ms);
    $("time").textContent = s.schedule.time;
    renderSchedule(s.schedule);
    if (s.fw) $("fw").textContent = `v${s.fw.version} · ${s.fw.date}`;
    $("bat").textContent = `${s.battery.mv} mV · ${s.battery.pct}%` + (s.battery.low ? " · BAJA" : "") +
      (s.battery.notify_pending ? ` · ${s.battery.notify_pending} aviso(s) pendiente(s)` : "");
    $("bat").style.color = s.battery.low ? "var(--bad)" : "";
    $("temp").textContent = s.chip && s.chip.temp_c != null ? `${s.chip.temp_c.toFixed(1)} °C` : "–";
    $("peer").textContent = s.ble.peer || "–";
    if (s.button) {
      $("btn").textContent = s.button.pressed ? "PULSADO" : "suelto";
      $("btn").className = "pill " + (s.button.pressed ? "on" : "");
      $("btnCount").textContent = `${s.button.presses} pulsaciones desde el arranque`;
    }
    $("wmode").textContent = s.wifi.mode; $("wssid").textContent = s.wifi.ssid;
    $("wip").textContent = s.wifi.ip; $("wrssi").textContent = s.wifi.rssi ? `${s.wifi.rssi} dBm` : "–";
    $("wsta").textContent = s.wifi.sta_ssid || "ninguna (solo punto de acceso)";
    if (!wifiFilled) { $("wifiSsid").value = s.wifi.sta_ssid || ""; wifiFilled = true; }
    renderLeds(s.leds);
    renderSignals(s.signals);
    addEvents(s.events);
    since = s.last_seq;
  } catch (e) {
    if (++failures > 2) { $("link").textContent = "sin conexión"; $("link").className = "pill off"; }
  }
}
syncTime();  // Also runs a first poll().
setInterval(poll, 1000);
</script>
</body>
</html>)HTML";
