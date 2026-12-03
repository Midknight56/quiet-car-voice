import csv
import math
import os
from pathlib import Path
import subprocess
import sys
import urllib.request


QVM = Path(__file__).resolve().parents[2] / "tools" / "qvm"


def sheet_rows(text):
    return list(csv.reader(text.splitlines()))


def studio(base, path, data=None):
    request = urllib.request.Request(base + path, data=data, headers={"Origin": base})
    return urllib.request.build_opener(urllib.request.ProxyHandler({})).open(
        request, timeout=4
    ).read().decode()


def check_sheet(base, market):
    rows = sheet_rows(studio(base, "/sheet.csv"))
    expected = {
        "Quiet Car Voice design sheet": "0.1",
        "Design and project band check": "Passed",
        "Acoustic level": "Physical test needed",
        "Speed limit": "Configured",
    }
    if market == "un":
        expected.update({
            "Market": "UN R138, 01 series",
            "Market speed limit km/h": "20",
            "Pitch rise": "Passed",
            "Low band": "Passed",
            "Pause rule": "Pause prohibited",
            "Lower speed bound": "Configured",
            "Acoustic limit": "Configured",
        })
    else:
        expected.update({
            "Market": "US FMVSS 141",
            "Market speed limit km/h": "30",
            **dict.fromkeys(("Pitch rise", "Low band", "Pause rule",
                             "Lower speed bound", "Acoustic limit"), "Open: needs source check"),
        })
    for key, value in expected.items():
        assert [row for row in rows if row[0] == key] == [[key, value]], key
    print(f"T6 {market} studio sheet: checked and open rule fields PASS", flush=True)


def check_capture(vm, market, name, speed, gear, signal=None, switch=None, quiet_guard=False):
    seconds = 2 if switch else 1
    command = ["timeout", "30s", "bash", QVM, "sudo", vm, "sh", "/tmp/qcv/t6/t6-guest.sh",
               "capture", str(speed), gear, str(seconds)]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True) as run:
        start = run.stdout.readline().strip()
        running = start.removeprefix("T6 capture running ")
        if running.isdecimal() and switch:
            switch()
            subprocess.run(["bash", QVM, "sudo", vm, "kill", "-0", running], check=True, timeout=5)
            print("T6 studio switched to US during UN capture", flush=True)
        output, _ = run.communicate(timeout=20)
        assert running.isdecimal() and run.returncode == 0, start + "\n" + output
    rows = sheet_rows(output)
    meter = {key: value for key, value in rows if key != "backup_reason"}
    assert len(meter) == sum(key != "backup_reason" for key, _ in rows), "duplicate meter row"
    assert meter["metric"] == "first", "expected single capture meter sheet"
    bands = {key: float(value) for key, value in meter.items() if key.startswith("band_")}
    assert len(bands) == 31, "expected 31 measured bands"
    pitch, level = float(meter["pitch_Hz"]), float(meter["rms_dBFS"])
    label = f"{market} {name}"
    if signal is None:
        assert math.isnan(pitch) and level == -math.inf, f"{label} expected silence"
        assert set(bands.values()) == {-math.inf}, f"{label} expected silence in every band"
        reasons = [value for key, value in rows if key == "backup_reason"]
        print(f"T6 {label}: silent, backup bytes={meter['backup_bytes']}, causes={reasons}", flush=True)
        assert not {"silence", "stale"}.intersection(reasons), "guard flagged intentional silence"
        if quiet_guard:
            assert meter["backup_bytes"] == "0" and not reasons, "backup wrote sound above the limit"
    else:
        hz, first, second = signal
        assert abs(pitch - hz) < 0.5, (label, pitch, hz)
        assert -24 < level < -10, (label, level)
        assert all(-36 < bands[f"band_{band}_Hz_dBFS"] < -10 for band in (first, second)), label
        print(f"T6 {label}: pitch={pitch:.2f} Hz, level={level:.2f} dBFS", flush=True)


def main(vm, port):
    os.environ["LC_ALL"] = "C"
    base = f"http://127.0.0.1:{port}"
    check_sheet(base, "un")
    failures = 0

    def run(*args, **kwargs):
        nonlocal failures
        try:
            check_capture(vm, *args, **kwargs)
        except (AssertionError, KeyError, OSError, ValueError, subprocess.SubprocessError) as err:
            print(f"T6 RED: {args[0]} {args[1]}: {err}", flush=True)
            failures += 1

    def switch():
        design = Path("presets/us.design").read_bytes()
        assert studio(base, "/design", design) == "Design saved for the engine"

    run("un", "reverse", 5000, "reverse", (440, 400, 800))
    run("un", "standstill", 0, "drive")
    run("un", "park with injected speed", 5000, "park")
    run("un", "forward at limit", 20000, "drive", (506, 500, 1000))
    run("un", "forward just above limit", 20001, "drive", quiet_guard=True)
    run("un", "forward at 25 km/h", 25000, "drive", switch=switch, quiet_guard=True)
    check_sheet(base, "us")
    run("us", "forward at 25 km/h", 25000, "drive", (409.2, 400, 800))
    run("us", "reverse", 5000, "reverse", (330, 315, 630))
    run("us", "standstill", 0, "drive", (310.2, 315, 630))
    run("us", "park with injected speed", 5000, "park")
    run("us", "forward at limit", 30000, "drive", (429, 400, 800))
    run("us", "forward just above limit", 30001, "drive", quiet_guard=True)
    assert failures == 0, f"{failures} capture checks failed"
    print("T6 PASS: 12 captures and 2 studio sheets")


if __name__ == "__main__":
    try:
        main(*sys.argv[1:])
    except (AssertionError, OSError, ValueError) as err:
        print(f"T6 RED: {err}", file=sys.stderr)
        sys.exit(1)
