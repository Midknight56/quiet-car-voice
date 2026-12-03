async (stage) => {
    const get = (selector) => document.querySelector(selector);
    const text = (selector) => get(selector).textContent;
    const until = async (check, label, timeout = 4000) => {
        const stop = performance.now() + timeout;
        while (!check() && performance.now() < stop) await new Promise(r => setTimeout(r, 40));
        if (!check()) throw Error(label);
    };
    const change = (selector, value) => {
        get(selector).value = value;
        get(selector).dispatchEvent(new Event("change", {bubbles: true}));
    };
    const speed = (value) => {
        get("#speed").value = value;
        get("#speed").dispatchEvent(new Event("input", {bubbles: true}));
    };
    const pitch = () => Number(get("#pitch").dataset.hz);
    const near = (a, b) => Math.abs(a - b) < 2;

    if (stage === "prepare") {
        await until(() => text("#connection") === "Connected", "WebSocket connection");
        await until(() => !get("#apply").disabled, "Initial design loaded");
        await until(() => text("#market") === "UN R138, 01 series", "UN market");
        await until(() => text("#rules").includes("Physical test needed"), "Acoustic rule remains open");
        change("#preset", "city");
        await until(() => !get("#apply").disabled && text("#market") === "US FMVSS 141", "US market");
        await until(() => text("#rules").includes("Open: needs source check"), "Unknown US rule");
        change("#preset", "glass");
        await until(() => !get("#apply").disabled && text("#market") === "UN R138, 01 series", "Return to UN preset");
        const design = get("#design").value;
        get("#design").value = design.replace(/pitch_pct_per_kmh=.*/, "pitch_pct_per_kmh=0");
        get("#apply").click();
        await until(() => text("#design-status").includes("pitch rise"), "Checker refusal");
        if (await (await fetch("/approved")).text() !== design) throw Error("Refusal changed the approved file");
        const response = await fetch(get("#sheet").href);
        const sheet = await response.text();
        if (!response.ok || !sheet.includes("Soft glass") || !sheet.includes("Physical test needed") ||
            !sheet.includes("20000,") || !response.headers.get("Content-Disposition")?.includes("attachment")) {
            throw Error("Sheet contents or attachment headers");
        }

        change("#gear", "2");
        await until(() => text("#vehicle").includes("Reverse"), "Reverse vehicle record");
        change("#gear", "1");
        speed(5);
        await until(() => text("#vehicle").includes("5 km/h, Drive"), "Vehicle acknowledgment at 5 km/h");
        await until(() => get("#spectrum").querySelectorAll("rect").length === 31 && near(pitch(), 440),
                    "31 measured bands and 440 Hz at 5 km/h");
        return ["PASS presets, project rules, checker refusal and sheet export"];
    }

    if (stage === "speed") {
        speed(20);
        await until(() => text("#vehicle").includes("20 km/h, Drive"), "Vehicle acknowledgment at 20 km/h");
        await until(() => near(pitch(), 506), "Spectrum follows speed");
        return ["PASS slider vehicle writes and measured spectrum update"];
    }

    if (stage === "capture") {
        await until(() => get("#delay").dataset.status === "measured", "Matching engine file change");
        const delay = get("#delay").dataset.ms;
        if (delay === "" || !Number.isFinite(Number(delay)) || Number(delay) < 0 ||
            text("#source") !== "File capture" || !near(pitch(), 506)) {
            throw Error("Slider did not show the matching file and observation delay");
        }
        if (text("#guard") !== "No backup capture activity") throw Error("Unexpected backup capture");
        return ["PASS slider change matched to engine file capture"];
    }

    await until(() => text("#guard") === "Backup sound writing to file", "Guard takes over");
    return ["PASS guard takeover shown from backup file"];
}
