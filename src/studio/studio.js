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

function element(name, attributes, text) {
    const node = document.createElementNS(svg, name);
    for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
    if (text !== undefined) node.textContent = text;
    return node;
}

// A round gauge: 270 degrees of scale, a red needle and an amber fill up to the value.
const gauges = {};
function buildGauge(id, min, max, major, minor) {
    const centre = 120, radius = 100;
    const angle = (value) => (135 + 270 * (value - min) / (max - min)) * Math.PI / 180;
    const at = (value, size) => [centre + size * Math.cos(angle(value)), centre + size * Math.sin(angle(value))];
    const content = document.createDocumentFragment();
    const [x1, y1] = at(min, radius);
    const [x2, y2] = at(max, radius);
    content.append(element("path", {class: "track", d: `M${x1} ${y1} A${radius} ${radius} 0 1 1 ${x2} ${y2}`}));
    const fill = element("path", {class: "fill", d: ""});
    content.append(fill);
    for (let value = min; value <= max; value += minor) {
        const big = (value - min) % major === 0;
        const [ax, ay] = at(value, radius - (big ? 16 : 10));
        const [bx, by] = at(value, radius - 3);
        content.append(element("line", {class: big ? "tick major" : "tick", x1: ax, y1: ay, x2: bx, y2: by}));
        if (big) {
            const [tx, ty] = at(value, radius - 29);
            content.append(element("text", {x: tx, y: ty}, String(value)));
        }
    }
    const rotor = element("g", {class: "rotor"});
    rotor.append(element("line", {class: "needle", x1: centre, y1: centre, x2: centre + radius - 14, y2: centre}));
    content.append(rotor, element("circle", {class: "hub", cx: centre, cy: centre, r: 8}));
    $(id).replaceChildren(content);
    gauges[id] = {min, max, rotor, fill, at, radius, centre};
    setGauge(id, null);
}

function setGauge(id, value) {
    const gauge = gauges[id];
    const share = value === null ? 0 : Math.min(1, Math.max(0, (value - gauge.min) / (gauge.max - gauge.min)));
    gauge.rotor.style.transform = `rotate(${135 + 270 * share}deg)`;
    if (share === 0) {
        gauge.fill.setAttribute("d", "");
        return;
    }
    const [sx, sy] = gauge.at(gauge.min, gauge.radius);
    const [ex, ey] = gauge.at(gauge.min + share * (gauge.max - gauge.min), gauge.radius);
    gauge.fill.setAttribute("d", `M${sx} ${sy} A${gauge.radius} ${gauge.radius} 0 ${share * 270 > 180 ? 1 : 0} 1 ${ex} ${ey}`);
}

// The sound layers are read from the design file shown in the editor.
function layers() {
    const chips = [];
    const chip = (kind, name, words) => {
        const item = document.createElement("li");
        const label = document.createElement("b");
        const value = document.createElement("span");
        item.dataset.kind = kind;
        label.textContent = name;
        value.textContent = words;
        item.append(label, value);
        chips.push(item);
    };
    const settings = [];
    for (const line of $("design").value.split("\n")) {
        const split = line.indexOf("=");
        const key = line.slice(0, split);
        const value = line.slice(split + 1);
        if (split < 0) continue;
        if (key === "layer") {
            const [kind, low, high, level] = value.split(",");
            if (kind === "tone") chip("tone", "Tone", `${low} Hz, ${level} dBFS`);
            if (kind === "noise") chip("noise", "Noise", `${low} to ${high} Hz, ${level} dBFS`);
        } else if (key === "pitch_pct_per_kmh") {
            settings.push(["Pitch rise", `${value} % per km/h`]);
        } else if (key === "level_db_per_kmh") {
            settings.push(["Level change", `${value} dB per km/h`]);
        } else if (key === "peak_limit_dbfs") {
            settings.push(["Peak limit", `${value} dBFS`]);
        }
    }
    for (const [name, words] of settings) chip("setting", name, words);
    $("layers").replaceChildren(...chips);
}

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
    const driving = state.vehicleAvailable ? state.speed : null;
    setGauge("speed-gauge", driving);
    $("speed-readout").textContent = driving === null ? "0" : String(driving);
    setGauge("pitch-gauge", state.pitch);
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
    layers();
    if (preset) await approve();
});
for (const id of controls) $(id).addEventListener(id === "speed" ? "input" : "change", () => drive(id));

buildGauge("speed-gauge", 0, 60, 10, 5);
buildGauge("pitch-gauge", 200, 600, 100, 50);
$("design").addEventListener("input", layers);
connect();
edit(async () => {
    const response = await fetch("/approved");
    if (!response.ok) throw Error("Design unavailable");
    $("design").value = await response.text();
    layers();
});
setInterval(() => {
    if (socket?.readyState === WebSocket.OPEN) socket.send(live && !pending ? `hold ${live.id}` : "ping");
}, 350);
(async function poll() {
    try { await status(); }
    catch { $("vehicle").textContent = "Studio status unavailable"; }
    setTimeout(poll, 150);
})();
