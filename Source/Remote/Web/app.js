// The phone side of the remote control. RemoteControl.cpp is the computer side.
"use strict";

const $ = id => document.getElementById(id);
const make = (tag, className = "", text = "") => {
  const element = document.createElement(tag);
  element.className = className;
  element.textContent = text;
  return element;
};
const clamp = (x, low, high) => Math.min(high, Math.max(low, x));
const inApp = navigator.userAgent.match(/MyAmpSimRemote\/[\d.]+ \((.*)\)$/); // Added by the Android app, with the name of the device

let info = null;         // The pedals and their knobs
let values = {};         // Every knob, from 0 to 1
let order = [];          // The pedal in each slot
let state = { preset: "", undo: "", redo: "", cabinet: "", cabinetMissing: false };
let presets = [];
let selected = 3;        // The pedal on the screen. Starts at the distortion.
let watchers = {};       // What to redraw when a knob changes
const touched = {};      // Knobs you are turning here, or just let go of

// --- CONNECTION ---

let socket = null, lastHeard = 0, isPaired = false;
const send = (...fields) => { if (socket && socket.readyState === 1) socket.send(fields.join("\n")); };

function connect() {
  const s = socket = new WebSocket("ws://" + location.host + "/ws");
  lastHeard = Date.now();
  s.onopen = () => {
    const token = localStorage.getItem("token");
    if (token) send("hello", token); else askForCode("");
  };
  s.onmessage = event => {
    if (s !== socket) return;
    lastHeard = Date.now();
    const message = JSON.parse(event.data);
    receive[message.t]?.(message);
  };
  s.onclose = () => { if (s === socket) reconnect(); };
}

let retryTimer = 0;
function reconnect() {
  if (socket) { const old = socket; socket = null; old.close(); }
  isPaired = false;
  $("waiting").hidden = false;
  $("pairing").hidden = true;
  clearTimeout(retryTimer);
  retryTimer = setTimeout(connect, 1000);
}

setInterval(() => {
  if (!socket) return;
  send("ping");
  // Once paired, the meters arrive all the time. Silence means that the Wi-Fi or the program is gone.
  const limit = isPaired || socket.readyState !== 1 ? 5000 : Infinity;
  if (Date.now() - lastHeard > limit) reconnect();
}, 3000);

function askForCode(error) {
  $("waiting").hidden = true;
  $("pairing").hidden = false;
  $("pairError").textContent = error;
  $("code").value = "";
  $("code").focus();
}

$("pairForm").onsubmit = event => {
  event.preventDefault();
  const code = $("code").value.replace(/\D/g, "");
  if (code.length === 6) send("pair", code, inApp ? inApp[1] : "Browser");
  else $("pairError").textContent = "The code has 6 digits.";
};

const receive = {
  refused({ why }) {
    if (why === "new") localStorage.removeItem("token");
    askForCode({ code: "That code is not right.", wait: "Too many wrong codes. Wait 30 seconds, then use the new code." }[why] || "");
  },
  paired({ token }) { localStorage.setItem("token", token); },
  hello(message) {
    info = message;
    isPaired = true;
    $("computer").textContent = info.computer;
    for (const id of ["waiting", "pairing"]) $(id).hidden = true;
    $("app").hidden = false;
    document.activeElement?.blur();
    values = {};
    for (const id in info.params) values[id] = info.params[id].def;
    buildRack();
    buildPedal();
  },
  state(message) {
    for (const id in message.values || {}) setFromComputer(id, message.values[id]);
    if (message.order) { order = message.order; if (!drag) layoutRack(); }
    const old = state;
    state = { ...state, ...message };
    $("presetName").textContent = state.preset || "Choose a preset";
    $("undo").disabled = !state.undo;
    $("redo").disabled = !state.redo;
    if (old.preset !== state.preset) showPresets();
    if ("cabinet" in message && selected === info.cabinetPedal) buildPedal();
  },
  presets({ names }) { presets = names; showPresets(); },
  live({ in: input, out, hz }) {
    meter = meter * 0.72 + out * 0.28;
    $("meter").style.width = (100 - Math.min(meter / 1.2, 1) * 100) + "%";
    if (!$("tuner").hidden) updateTuner(hz, input);
  },
  notice({ text }) { notify(text); },
  exists({ name }) { ask(`Replace the preset "${name}"?`, "Replace", () => send("save", name, "1")); }
};
let meter = 0;

// --- KNOBS AND SWITCHES ---

function setFromComputer(id, value) {
  const touch = touched[id];
  if (touch && (touch.held || Date.now() < touch.until)) { touch.latest = value; return; } // Your finger wins
  show(id, value);
}

function show(id, value) {
  values[id] = value;
  for (const watch of watchers[id] || []) watch(value);
}

function watch(id, redraw) {
  (watchers[id] ||= []).push(redraw);
  redraw(values[id]);
}

const choose = (id, value) => { show(id, value); send("choose", id, value); };

function textFor(param, value) {
  const range = param.max - param.min;
  const real = param.min + value * range;
  const decimals = param.step >= 1 ? 0 : range >= 100 ? 0 : range > 10 ? 1 : 2;
  return (real + 0).toFixed(decimals).replace(/^-(0(\.0+)?)$/, "$1");
}

// Like the range of the knob itself, such as whole semitones
function snap(param, value) {
  const steps = param.step > 0 ? (param.max - param.min) / param.step : 0;
  return steps ? Math.round(value * steps) / steps : value;
}

const svg = (name, attributes) => {
  const element = document.createElementNS("http://www.w3.org/2000/svg", name);
  for (const key in attributes) element.setAttribute(key, attributes[key]);
  return element;
};

function makeKnob(id) {
  const param = info.params[id];
  const knob = make("div", "knob");
  const picture = svg("svg", { viewBox: "0 0 100 92" });
  const arcPath = "M21.7 78.3A40 40 0 1 1 78.3 78.3"; // From 7 o'clock to 5 o'clock
  const arc = svg("path", { class: "arc", d: arcPath, pathLength: 100 });
  const pointer = svg("line", { class: "pointer", x1: 50, y1: 24, x2: 50, y2: 38 });
  picture.append(svg("path", { class: "track", d: arcPath }), arc, svg("circle", { class: "cap", cx: 50, cy: 50, r: 30 }), pointer);
  const number = make("output"), label = make("label", "", param.name);
  knob.append(picture, number, label);
  knob.tabIndex = 0;
  knob.setAttribute("role", "slider");
  knob.setAttribute("aria-label", param.name);
  knob.setAttribute("aria-valuemin", param.min);
  knob.setAttribute("aria-valuemax", param.max);

  watch(id, value => {
    // From the middle outwards for knobs that go both ways
    const zero = param.min < 0 && param.max > 0 ? -param.min / (param.max - param.min) : 0;
    const from = Math.min(zero, value), length = Math.abs(value - zero);
    arc.setAttribute("stroke-dasharray", `${length * 100} 200`);
    arc.setAttribute("stroke-dashoffset", -from * 100);
    arc.style.visibility = length > 0.002 ? "" : "hidden"; // Or its round ends would leave a dot
    pointer.setAttribute("transform", `rotate(${-135 + value * 270} 50 50)`);
    number.textContent = textFor(param, value);
    knob.setAttribute("aria-valuenow", number.textContent);
  });

  let start = null, lastTap = 0, moved = false, unsent = null;
  const flush = () => {
    if (unsent !== null) send("set", id, unsent.toFixed(5));
    unsent = null;
  };
  const letGo = () => {
    if (!start) return;
    clearInterval(start.timer);
    flush();
    if (moved) send("end", id);
    start = null;
    knob.classList.remove("held");
    // What the computer sends in the next moment can still be an older position
    const touch = touched[id] = { until: Date.now() + 300 };
    setTimeout(() => { if (touched[id] === touch && "latest" in touch) show(id, touch.latest); }, 320);
  };

  knob.onpointerdown = event => {
    if (start) return;
    event.preventDefault();
    knob.focus({ preventScroll: true });
    knob.setPointerCapture(event.pointerId);
    start = { pointer: event.pointerId, x: event.clientX, y: event.clientY, value: values[id], timer: setInterval(flush, 33) };
    moved = false;
    knob.classList.add("held");
  };
  knob.onpointermove = event => {
    if (!start || event.pointerId !== start.pointer) return;
    const distance = (start.y - event.clientY) + (event.clientX - start.x) * 0.6;
    if (!moved) {
      if (Math.abs(start.y - event.clientY) + Math.abs(event.clientX - start.x) < 5) return; // A tap wobbles a little
      moved = true;
      start.offset = distance;
      touched[id] = { held: true };
      send("begin", id);
    }
    unsent = snap(param, clamp(start.value + (distance - start.offset) / 240, 0, 1));
    show(id, unsent);
  };
  knob.onpointerup = event => {
    if (!start || event.pointerId !== start.pointer) return;
    const wasTap = !moved;
    letGo();
    if (!wasTap) { lastTap = 0; return; }
    if (Date.now() - lastTap < 350) { choose(id, param.def); lastTap = 0; } // Double-tap puts it back to normal
    else lastTap = Date.now();
  };
  knob.onpointercancel = knob.onlostpointercapture = letGo;
  knob.onkeydown = event => {
    const direction = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[event.key];
    if (!direction) return;
    event.preventDefault();
    const step = param.step > 0 ? param.step / (param.max - param.min) : 0.02;
    choose(id, clamp(values[id] + direction * step, 0, 1));
  };
  return knob;
}

function makeChoices(id, className = "") {
  const box = make("div", "choices " + className);
  const names = info.params[id].choices, last = names.length - 1;
  const buttons = names.map((name, i) => {
    const button = make("button", name.toLowerCase(), name);
    button.onclick = () => choose(id, i / last);
    return button;
  });
  box.append(...buttons);
  watch(id, value => buttons.forEach((button, i) => {
    button.classList.toggle("on", i === Math.round(value * last));
    button.setAttribute("aria-pressed", i === Math.round(value * last));
  }));
  return box;
}

const switchID = pedal => "byp_" + pedal; // 1 is off
const isOn = pedal => values[switchID(pedal)] < 0.5;
const togglePedal = pedal => choose(switchID(pedal), isOn(pedal) ? 1 : 0);

// --- THE PEDAL ON THE SCREEN ---

function buildPedal() {
  // The old screen's knobs must not be redrawn any more
  watchers = {};
  tiles.forEach((tile, pedal) => watch(switchID(pedal), () => tile.classList.toggle("on", isOn(pedal))));
  buildOutput();
  watch("input_mode", value => $("stereo").textContent = "Stereo input: " + (value > 0.5 ? "on" : "off"));

  const pedal = info.pedals[selected];
  tiles.forEach((tile, i) => tile.classList.toggle("selected", i === selected));
  $("pedalName").textContent = pedal.name;
  watch(switchID(selected), () => {
    $("power").classList.toggle("on", isOn(selected));
    $("power").textContent = isOn(selected) ? "ON" : "OFF";
    $("power").setAttribute("aria-pressed", isOn(selected));
  });

  const controls = pedal.knobs.map(makeKnob);
  if (selected === info.looperPedal) controls.unshift(makeChoices(pedal.menu, "looper"));
  else if (pedal.menu) controls.push(makeChoices(pedal.menu));
  if (selected === info.cabinetPedal) controls.push(...makeCabinets());
  $("controls").replaceChildren(...controls);
}

function makeCabinets() {
  const shorter = name => name.replace(/\.wav$/i, "").replace(/ \(km\.202257\)$/, "");
  const current = make("p", "current", !state.cabinet ? "No cabinet loaded"
    : (state.cabinetMissing ? "File not found: " : "Loaded: ") + shorter(state.cabinet));
  const box = make("div", "choices cabinets");
  for (const name of info.cabinets) {
    const button = make("button", name === state.cabinet ? "on" : "", shorter(name));
    button.onclick = () => send("cabinet", name);
    box.append(button);
  }
  return [current, box];
}

function buildOutput() {
  $("outputKnobs").replaceChildren(makeKnob("master_vol"), makeKnob("preset_level"));
}

$("power").onclick = () => togglePedal(selected);

// --- THE RACK ---

let tiles = []; // By pedal
let drag = null;

function buildRack() {
  drag?.lifted.remove();
  drag = null;
  tiles = info.pedals.map((pedal, i) => {
    const tile = make("button", "tile", pedal.name);
    let lastTap = 0;
    tile.onclick = () => {
      if (selected === i && Date.now() - lastTap < 350) { togglePedal(i); lastTap = 0; return; }
      lastTap = Date.now();
      if (selected !== i) { selected = i; buildPedal(); }
    };
    tile.onpointerdown = event => prepareDrag(event, tile, i);
    tile.oncontextmenu = event => event.preventDefault();
    return tile;
  });
  order = tiles.map((_, i) => i);
  layoutRack();
}

function layoutRack(shown = order) {
  const rack = $("rack");
  if (tiles.length === rack.children.length && shown.every((pedal, slot) => rack.children[slot] === tiles[pedal])) return;
  const before = tiles.map(tile => tile.getBoundingClientRect());
  for (const [slot, pedal] of shown.entries())
    if (rack.children[slot] !== tiles[pedal]) rack.insertBefore(tiles[pedal], rack.children[slot] || null);
  while (rack.children.length > tiles.length) rack.lastChild.remove();

  // Slide from the old place to the new one
  tiles.forEach((tile, pedal) => {
    if (!before[pedal].width) return;
    tile.classList.remove("sliding");
    tile.style.transform = "";
    const now = tile.getBoundingClientRect();
    tile.style.transform = `translate(${before[pedal].left - now.left}px, ${before[pedal].top - now.top}px)`;
  });
  rack.offsetWidth; // Makes the browser notice the old place first
  for (const tile of tiles) { tile.classList.add("sliding"); tile.style.transform = ""; }
}

// Hold a pedal for a moment to pick it up. The others slide around the outline of where it will land.
function prepareDrag(event, tile, pedal) {
  if (drag || !event.isPrimary) return;
  const { clientX: x, clientY: y, pointerId } = event;
  const stopWaiting = () => { clearTimeout(timer); removeEventListener("pointermove", wobble); removeEventListener("pointerup", stopWaiting); removeEventListener("pointercancel", stopWaiting); };
  const wobble = e => { if (Math.hypot(e.clientX - x, e.clientY - y) > 10) stopWaiting(); };
  const timer = setTimeout(() => {
    stopWaiting();
    const box = tile.getBoundingClientRect();
    const lifted = tile.cloneNode(true);
    lifted.classList.add("lifted");
    lifted.classList.remove("sliding");
    lifted.style.width = box.width + "px";
    lifted.style.height = box.height + "px";
    document.body.append(lifted);
    tile.classList.add("landing");
    // Where the slots are, measured before anything slides
    const slots = [...$("rack").children].map(t => t.getBoundingClientRect());
    drag = { pedal, pointerId, lifted, slots, start: order.indexOf(pedal), slot: order.indexOf(pedal), grabX: x - box.left, grabY: y - box.top };
    moveDrag(x, y);
    navigator.vibrate?.(15);
  }, 350);
  addEventListener("pointermove", wobble);
  addEventListener("pointerup", stopWaiting);
  addEventListener("pointercancel", stopWaiting);
}

const orderWithPedalAt = (pedal, slot) => {
  const others = order.filter(p => p !== pedal);
  others.splice(slot, 0, pedal);
  return others;
};

function moveDrag(x, y) {
  drag.lifted.style.left = x - drag.grabX + "px";
  drag.lifted.style.top = y - drag.grabY + "px";
  let slot = drag.slots.findIndex(s => x >= s.left - 3 && x <= s.right + 3 && y >= s.top - 3 && y <= s.bottom + 3);
  const last = drag.slots.length - 1;
  const isNearRack = y > drag.slots[0].top - 30 && y < drag.slots[last].bottom + 30;
  if (slot < 0) slot = isNearRack ? drag.slot : drag.start; // Away from the rack, it goes back
  if (slot !== drag.slot) { drag.slot = slot; layoutRack(orderWithPedalAt(drag.pedal, slot)); }
}

function endDrag(drop) {
  const { pedal, slot, start, lifted } = drag;
  drag = null;
  lifted.remove();
  tiles[pedal].classList.remove("landing");
  if (drop && slot !== start) { order = orderWithPedalAt(pedal, slot); send("move", pedal, slot); }
  layoutRack();
  const swallow = event => event.stopPropagation(); // Dropping is not a tap
  addEventListener("click", swallow, true);
  setTimeout(() => removeEventListener("click", swallow, true), 50);
}

addEventListener("pointermove", event => { if (drag && event.pointerId === drag.pointerId) moveDrag(event.clientX, event.clientY); });
addEventListener("pointerup", event => { if (drag && event.pointerId === drag.pointerId) endDrag(true); });
addEventListener("pointercancel", event => { if (drag && event.pointerId === drag.pointerId) endDrag(false); });
addEventListener("touchmove", event => { if (drag) event.preventDefault(); }, { passive: false }); // Don't scroll meanwhile

// --- PRESETS ---

function showPresets() {
  const words = $("search").value.toLowerCase().split(/\s+/);
  const found = presets.filter(name => words.every(word => name.toLowerCase().includes(word)));
  const list = $("presetList");
  const buttons = found.map(name => {
    const button = make("button", name === state.preset ? "on" : "", name);
    button.onclick = () => { loadPreset(name); closeSheets(); };
    return button;
  });
  list.replaceChildren(...(buttons.length ? buttons : [make("p", "", "No presets found")]));
  list.querySelector(".on")?.scrollIntoView({ block: "nearest" });
}

const loadPreset = name => send("preset", name);

function stepPreset(direction) {
  if (!presets.length) return;
  const now = presets.indexOf(state.preset);
  const next = now < 0 ? (direction > 0 ? 0 : presets.length - 1) : (now + direction + presets.length) % presets.length;
  loadPreset(presets[next]);
}

$("search").oninput = showPresets;
$("search").onkeydown = event => { if (event.key === "Enter") event.target.blur(); };
$("previous").onclick = () => stepPreset(-1);
$("next").onclick = () => stepPreset(1);
$("undo").onclick = () => { if (state.undo) { notify("Undo: " + state.undo); send("undo"); } };
$("redo").onclick = () => { if (state.redo) { notify("Redo: " + state.redo); send("redo"); } };

// --- TUNER (works like TunerDisplay.h) ---

const noteNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
const tuner = { note: -1, cents: 0, inTune: false, lastNote: 0, level: 0 };
for (let i = 0; i < 11; ++i) $("dots").append(make("i"));

function updateTuner(hz, input) {
  const t = tuner;
  t.level = Math.max(input, t.level * 0.86); // Falls slowly enough to read
  if (hz > 0) {
    const exact = 69 + 12 * Math.log2(hz / 440);
    // Stay on the current note until the pitch is clearly closer to another one
    if (t.note < 0 || Math.abs(exact - t.note) > 0.6) {
      t.note = Math.round(exact);
      t.cents = (exact - t.note) * 100;
      t.inTune = false;
    }
    t.cents += ((exact - t.note) * 100 - t.cents) * 0.44;
    t.inTune = Math.abs(t.cents) < (t.inTune ? 5 : 3);
    t.hz = hz;
    t.lastNote = Date.now();
  } else if (Date.now() - t.lastNote > 1500) t.note = -1; // Keep the last reading for a moment

  const has = t.note >= 0, off = Math.abs(t.cents);
  $("note").textContent = has ? noteNames[t.note % 12] + (Math.floor(t.note / 12) - 1) : "–";
  document.querySelector(".tuner").className = "tuner " + (!has ? "" : t.inTune ? "good" : off < 15 ? "near" : "far") + (has && hz <= 0 ? " fading" : "");
  $("flat").classList.toggle("on", has && !t.inTune && t.cents < 0);
  $("sharp").classList.toggle("on", has && !t.inTune && t.cents > 0);
  const lit = !has ? -1 : t.inTune ? 5 : clamp(5 + Math.round(t.cents / 10), 0, 10);
  [...$("dots").children].forEach((dot, i) => dot.classList.toggle("on", i === lit));
  $("advice").textContent = !has ? "Play one string" : t.inTune ? `In tune, ${t.hz.toFixed(1)} Hz`
    : `Tune ${t.cents < 0 ? "up" : "down"}, ${Math.round(off)} cents`;
  const db = Math.round(20 * Math.log10(Math.max(t.level, 1e-5)));
  const weak = db > -60 && db < -36;
  $("level").textContent = db <= -98 ? "No input" : `Input ${db} dB` + (weak ? ", weak. Turn up your audio interface." : "");
  $("level").classList.toggle("weak", weak);
}

// --- SHEETS, QUESTIONS AND NOTICES ---

const sheets = ["presets", "tuner", "more"];
const closeSheets = () => { for (const id of sheets) $(id).hidden = true; document.activeElement?.blur(); };
const open = id => { closeSheets(); $(id).hidden = false; };
for (const button of document.querySelectorAll(".close")) button.onclick = closeSheets;
$("presetButton").onclick = () => { send("presets"); open("presets"); showPresets(); };
$("tunerButton").onclick = () => open("tuner");
$("moreButton").onclick = () => { $("saveName").value = state.preset; open("more"); };

$("saveForm").onsubmit = event => {
  event.preventDefault();
  send("save", $("saveName").value.replace(/\s+/g, " "), "0");
  closeSheets();
};
$("stereo").onclick = () => choose("input_mode", values.input_mode > 0.5 ? 0 : 1);
$("reset").onclick = () => ask("Put every knob and switch back to its default? You can undo this.", "Reset", () => { send("reset"); closeSheets(); });

function ask(text, yes, action) {
  $("questionText").textContent = text;
  $("yes").textContent = yes;
  $("yes").onclick = () => { $("question").hidden = true; action(); };
  $("question").hidden = false;
}
$("no").onclick = () => $("question").hidden = true;

let noticeTimer = 0;
function notify(text) {
  $("notice").textContent = text;
  $("notice").hidden = false;
  clearTimeout(noticeTimer);
  noticeTimer = setTimeout(() => $("notice").hidden = true, 2500);
}

// The back button of the phone. Returns false when there was nothing to close.
window.goBack = () => {
  if (!$("question").hidden) { $("question").hidden = true; return true; }
  const isOpen = sheets.some(id => !$(id).hidden);
  closeSheets();
  return isOpen;
};

if (inApp)
  for (const id of ["otherComputer", "otherComputer2"]) {
    $(id).hidden = false;
    $(id).onclick = () => location.href = "myampsim://computers";
  }

$("waiting").hidden = false;
connect();
