"""Record the guest shell and studio on one host clock."""

import base64
from contextlib import contextmanager
import importlib.util
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile
from time import monotonic, sleep

import pexpect


ROOT = Path(__file__).resolve().parents[1]
QVM = ROOT / "tools" / "qvm"
BROWSER = ROOT / "tests" / "target" / "t7-browser.py"
spec = importlib.util.spec_from_file_location("browser_protocol", BROWSER)
protocol = importlib.util.module_from_spec(spec)
spec.loader.exec_module(protocol)
WIDTH, HEIGHT = 1280, 1000


def machine_tool(*args):
    return subprocess.check_output(["bash", QVM, *args], text=True, timeout=20)


class Studio:
    def __init__(self, process, url):
        self.process = process
        self.buffer = bytearray()
        self.sequence = 0
        target = self.call("Target.createTarget", url="about:blank")["targetId"]
        self.session = self.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]
        self.call("Page.enable")
        self.call("Emulation.setDeviceMetricsOverride", width=WIDTH, height=HEIGHT,
                  deviceScaleFactor=1.5, mobile=False)
        self.call("Page.navigate", url=url)
        self.until("document.querySelector('#connection')?.textContent === 'Connected'")
        # The film uses the separate device recording, so the studio's file capture row stays out of it.
        self.run("document.querySelector('#delay').parentElement.style.display = 'none'")

    def call(self, method, **params):
        self.sequence += 1
        request = dict(id=self.sequence, method=method, params=params)
        if hasattr(self, "session"):
            request["sessionId"] = self.session
        self.process.stdin.write(json.dumps(request).encode() + b"\0")
        self.process.stdin.flush()
        end = monotonic() + 15
        while True:
            reply = protocol.read_message(self.process.stdout.fileno(), self.buffer, end)
            if reply.get("id") == self.sequence:
                if "error" in reply:
                    raise RuntimeError(reply["error"])
                return reply["result"]

    def run(self, expression):
        reply = self.call("Runtime.evaluate", expression=expression, returnByValue=True)
        if "exceptionDetails" in reply:
            raise RuntimeError(reply["result"]["description"])
        return reply["result"].get("value")

    def until(self, expression):
        end = monotonic() + 10
        while monotonic() < end:
            result = self.run(expression)
            if result:
                return result
            sleep(0.05)
        raise RuntimeError("Studio did not acknowledge: " + expression)

    def speed(self, value):
        self.run(f"""(() => {{
            const slider = document.querySelector('#speed');
            slider.focus();
            slider.value = {value};
            slider.dispatchEvent(new Event('input', {{bubbles: true}}));
        }})()""")
        self.until(f"document.querySelector('#vehicle').textContent === '{value} km/h, Drive'")

    def choose_design(self):
        self.run("""(() => {
            const preset = document.querySelector('#preset');
            preset.focus();
            preset.value = 'city';
            preset.dispatchEvent(new Event('change', {bubbles: true}));
        })()""")
        self.until("""document.querySelector('#design-status').dataset.refused === 'false'
                   && document.querySelector('#design').value.includes('name=City hum')""")


@contextmanager
def open_studio(url, out):
    binary = Path(os.environ.get(
        "QCV_FILM_BROWSER",
        Path.home() / ".cache/qnx-browser/chrome-headless-shell-linux64/chrome-headless-shell",
    ))
    with tempfile.TemporaryDirectory(prefix="qcv-film-browser-") as profile:
        with (out / "browser.txt").open("wb") as log:
            process = subprocess.Popen(
                ["bash", "-c", 'exec "$@" 3<&0 4>&1 1>&2', "browser", binary, "--headless",
                 "--mute-audio", "--disable-gpu", "--no-sandbox", "--hide-scrollbars", "--remote-debugging-pipe",
                 f"--user-data-dir={profile}"],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log,
            )
            try:
                yield Studio(process, url)
            finally:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def record(machine, out):
    info = machine_tool("info", machine)
    port = re.search(r"\bport8080=(\d+)", info)[1]
    ssh_port = re.search(r"\bssh_port=(\d+)", info)[1]
    remote = ("echo qnxuser | sudo -S -p '' sh -c "
              + shlex.quote("cd /tmp/qcv/run && PS1='QNX # ' ENV=/dev/null exec /bin/sh -i </dev/tty"))
    shell = shlex.join([
        "sshpass", "-p", "qnxuser", "ssh", "-q", "-tt", "-o", "StrictHostKeyChecking=no",
        "-o", "UserKnownHostsFile=/dev/null", "-p", ssh_port, "qnxuser@127.0.0.1", remote,
    ])
    frames = out / "studio"
    frames.mkdir()
    start = monotonic()
    metadata = {"frames": [], "events": {}, "layout": {}}
    events = metadata["events"]

    def stamp(label):
        events[label] = round(monotonic() - start, 5)

    def hold(studio, seconds):
        until = monotonic() + seconds
        while monotonic() < until:
            before = monotonic()
            shot = studio.call("Page.captureScreenshot", format="jpeg", quality=94, fromSurface=True)
            metadata["frames"].append(round((before + monotonic()) / 2 - start, 5))
            name = f"{len(metadata['frames']):04d}.jpg"
            (frames / name).write_bytes(base64.b64decode(shot["data"]))
            sleep(max(0, before + 0.1 - monotonic()))

    with pexpect.spawn("asciinema", ["rec", "-q", "--cols", "80", "--rows", "18",
                                    "-c", shell, str(out / "guest.cast")],
                       encoding="utf-8", dimensions=(18, 80), timeout=20) as terminal:
        with (out / "terminal.txt").open("w", encoding="utf-8") as transcript:
            terminal.logfile_read = transcript
            terminal.expect_exact("QNX # ")
            sleep(1.0)
            terminal.sendline("uname -a")
            terminal.expect_exact("QNX # ")
            sleep(2)
            terminal.sendline("sh film-guest.sh start")
            terminal.expect_exact("Engine running. Sound output open.")
            stamp("engine_ready")
            terminal.expect_exact("QNX # ")
            with open_studio(f"http://127.0.0.1:{port}/", out) as studio:
                # Where the sound layers row ends, so the film can crop the studio below it.
                studio.until("document.querySelectorAll('#layers li').length > 0")
                metadata["layout"]["layers_bottom"] = studio.run(
                    "document.querySelector('.layers').getBoundingClientRect().bottom")
                hold(studio, 1.5)
                stamp("glass_5")
                studio.speed(5)
                stamp("speed_5")
                hold(studio, 4)
                stamp("preset")
                studio.choose_design()
                hold(studio, 2)
                stamp("city_5")
                terminal.sendline("sh film-guest.sh reload")
                terminal.expect_exact("name=City hum")
                terminal.expect_exact("QNX # ")
                hold(studio, 3.5)
                for speed in (10, 15):
                    stamp(f"city_{speed}")
                    studio.speed(speed)
                    hold(studio, 3.4)
                terminal.sendline(r"printf '\033[2J\033[H'")
                terminal.expect_exact("QNX # ")
                with subprocess.Popen(["bash", QVM, "list"], stdout=subprocess.PIPE, text=True) as count:
                    stamp("city_20")
                    studio.speed(20)
                    hold(studio, 4.2)
                    deadline = monotonic() + 15
                    while count.poll() is None:
                        if monotonic() >= deadline:
                            count.kill()
                            raise TimeoutError("Could not count active guests")
                        hold(studio, 0.25)
                    running = count.communicate()[0].splitlines()
                    if count.returncode:
                        raise RuntimeError("Could not count active guests")
                metadata["guests"] = sum(row.split()[1] == "active" for row in running[1:] if row)
                if not metadata["guests"]:
                    raise ValueError("The capture guest was not counted")
                stamp("stop")
                terminal.sendline("sh film-guest.sh takeover")
                terminal.expect_exact("Engine stop sent")
                stamp("stop_reply")
                terminal.expect(r"Stop to backup write: (\d+) ns\. Limit: (\d+) ns\.")
                metadata["stop_ns"], metadata["limit_ns"] = map(int, terminal.match.groups())
                terminal.expect_exact("QNX # ")
                hold(studio, 8)
            stamp("end")
            terminal.sendline("exit")
            terminal.expect(pexpect.EOF)
    (out / "timeline.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    record(sys.argv[1], Path(sys.argv[2]).resolve())
