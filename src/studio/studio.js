"use strict";

const $ = (id) => document.getElementById(id);
const controls = ["speed", "gear", "pedal", "ready"];
const svg = "http://www.w3.org/2000/svg";
let socket;
let nextId = Math.floor(Math.random() * 1000000000) + 1;
let pending = null;
let live = null;
let lastSlider = 0;
let readInitial = false;
let busy = false;
let driveError = "";
let chartBands = "";

const showSpeed = () => { $("speed-value").textContent = $("speed").value + " km/h"; };

function drive(control) {
    showSpeed();
    const speed = Number($("speed").value) * 1000;
    const gear = Number($("gear").value);
    const pedal = Math.round(Math.min(100, Math.max(0, Number($("pedal").value) || 0)) * 10);
    const ready = Number($("ready").checked);
    $("pedal").value = pedal / 10;
    const id = ++nextId;
    pending = {id, text: `drive ${id} ${speed} ${gear} ${pedal} ${ready}`};
    lastSlider = control === "speed" ? id : 0;
    $("delay").dataset.status = "pending";
    $("delay").dataset.ms = "";
    $("delay").textContent = control === "speed" ? "Waiting for file capture" : "Move the speed slider";
    driveError = "";
    if (socket?.readyState === WebSocket.OPEN) socket.send(pending.text);
}

function connect() {
    const protocol = location.protocol === "https:" ? "wss:" : "ws:";
    const link = new WebSocket(protocol + "//" + location.host + "/ws");
    socket = link;
    link.onopen = () => {
        $("connection").textContent = "Connected";
        if (pending) link.send(pending.text);
    };
    link.onmessage = ({data}) => {
        if (data.startsWith("ok ") && pending?.id === Number(data.slice(3))) {
            live = pending;
            pending = null;
        } else if (data === "released") {
            live = null;
        } else if (data.startsWith("error ")) {
            driveError = data.slice(6);
            pending = live = null;
            if (lastSlider) {
                lastSlider = 0;
                $("delay").dataset.status = "unavailable";
                $("delay").textContent = "Vehicle update unavailable";
            }
        }
    };
    link.onclose = () => {
        $("connection").textContent = "Reconnecting";
        live = null;
        setTimeout(connect, 750);
    };
}

function draw(bands) {
    const key = bands.map(([, level]) => level).join(",");
    if (key === chartBands) return;
    chartBands = key;
    const chart = $("spectrum");
    const content = document.createDocumentFragment();
    for (const y of [20, 60, 100, 140]) {
        const line = document.createElementNS(svg, "line");
        for (const [k, v] of Object.entries({x1: 0, x2: 620, y1: y, y2: y})) line.setAttribute(k, v);
        content.append(line);
    }
    for (const [index, [hz, level]] of bands.entries()) {
        const height = level === null ? 0 : Math.max(1, Math.min(146, (level + 90) * 146 / 90));
        const bar = document.createElementNS(svg, "rect");
        for (const [k, v] of Object.entries({x: index * 20 + 3, y: 154 - height, width: 14, height})) {
            bar.setAttribute(k, v);
        }
        const title = document.createElementNS(svg, "title");
        title.textContent = `${hz} Hz, ${level === null ? "below range" : level.toFixed(1) + " dBFS"}`;
        bar.append(title);
        content.append(bar);
    }
    chart.replaceChildren(content);
}

function display(state) {
    $("market").textContent = state.market;
    if ($("rules").dataset.market !== state.market) {
        $("rules").dataset.market = state.market;
        $("rules").replaceChildren(...state.rules.map(([label, status]) => {
            const row = document.createElement("div");
            const name = document.createElement("dt");
            const value = document.createElement("dd");
            name.textContent = label;
            value.textContent = status;
            value.dataset.open = String(status.startsWith("Open"));
            row.append(name, value);
            return row;
        }));
    }
    if (!readInitial && !pending && !live && state.vehicleAvailable) {
        readInitial = true;
        $("speed").value = state.speed;
        $("gear").value = state.gear;
        $("pedal").value = state.pedal / 10;
        $("ready").checked = Boolean(state.ready);
        showSpeed();
    }
    const gear = $("gear").options[state.gear]?.text || "";
    const vehicle = driveError || (state.vehicleAvailable
        ? `${state.speed} km/h, ${gear}${state.old ? ", old reading" : ""}`
        : "Vehicle service unavailable");
    if ($("vehicle").textContent !== vehicle) $("vehicle").textContent = vehicle;
    if (lastSlider && state.delayId === lastSlider) {
        const delay = $("delay");
        delay.dataset.status = state.delay;
        delay.dataset.ms = state.delayMs ?? "";
        const text = {
            pending: "Waiting for file capture",
            measured: state.delayMs === null ? "Capture delay unavailable"
                : `Observed within ${Math.ceil(state.delayMs)} ms`,
            unchanged: "No distinct sound change",
            unavailable: "Matching file capture unavailable",
            idle: "Move the speed slider"
        }[state.delay];
        if (delay.textContent !== text) delay.textContent = text;
    }
    const guard = state.guard ? "Backup sound writing to file" : "No backup capture activity";
    if ($("guard").textContent !== guard) $("guard").textContent = guard;
    $("source").textContent = state.source;
    $("pitch").dataset.hz = state.pitch ?? "";
    $("pitch").textContent = state.pitch === null ? "No tone" : state.pitch.toFixed(1) + " Hz";
    $("level").textContent = state.rms === null ? "Silence" : state.rms.toFixed(1) + " dBFS";
    draw(state.bands);
}

async function status() {
    const response = await fetch("/status");
    if (!response.ok) throw Error("Studio status unavailable");
    display(await response.json());
}

async function approve() {
    const response = await fetch("/design", {method: "POST", body: $("design").value});
    $("design-status").dataset.refused = String(!response.ok);
    $("design-status").textContent = await response.text();
    await status();
}

async function edit(action) {
    if (busy) return;
    busy = true;
    $("apply").disabled = $("preset").disabled = true;
    try {
        await action();
    } catch {
        $("design-status").dataset.refused = "true";
        $("design-status").textContent = "Could not reach the studio service";
    } finally {
        busy = false;
        $("apply").disabled = $("preset").disabled = false;
    }
}

$("apply").onclick = () => edit(approve);
$("preset").onchange = () => edit(async () => {
    const preset = $("preset").value;
    const response = await fetch(preset ? "/preset/" + preset : "/approved");
    if (!response.ok) throw Error("Preset unavailable");
    $("design").value = await response.text();
    if (preset) await approve();
});
for (const id of controls) $(id).addEventListener(id === "speed" ? "input" : "change", () => drive(id));

connect();
edit(async () => {
    const response = await fetch("/approved");
    if (!response.ok) throw Error("Design unavailable");
    $("design").value = await response.text();
});
setInterval(() => {
    if (socket?.readyState === WebSocket.OPEN) socket.send(live && !pending ? `hold ${live.id}` : "ping");
}, 350);
(async function poll() {
    try { await status(); }
    catch { $("vehicle").textContent = "Studio status unavailable"; }
    setTimeout(poll, 150);
})();
