import json
import os
import pathlib
import select
import subprocess
import sys
import time


QVM = pathlib.Path(__file__).resolve().parents[2] / "tools" / "qvm"


def read_message(fd, buffer, deadline):
    while b"\0" not in buffer:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([fd], [], [], remaining)[0]:
            raise TimeoutError("Browser reply timed out")
        data = os.read(fd, 65536)
        if not data:
            raise RuntimeError("Browser closed its control pipe")
        buffer.extend(data)
    end = buffer.index(0)
    message = json.loads(buffer[:end])
    del buffer[:end + 1]
    return message


def run(browser, base, scratch, vm):
    with open(pathlib.Path(scratch) / "browser.log", "wb") as log:
        process = subprocess.Popen(
            ["bash", "-c", 'exec "$@" 3<&0 4>&1 1>&2', "browser", browser,
             "--headless", "--mute-audio", "--disable-gpu", "--no-sandbox",
             "--remote-debugging-pipe", "--user-data-dir=" + scratch + "/profile"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log)
        try:
            buffer = bytearray()
            call_id = 0

            def call(method, params=None, session=None, timeout=15):
                nonlocal call_id
                call_id += 1
                request = dict(id=call_id, method=method, params=params or {})
                if session:
                    request["sessionId"] = session
                process.stdin.write(json.dumps(request).encode() + b"\0")
                process.stdin.flush()
                deadline = time.monotonic() + timeout
                while True:
                    message = read_message(process.stdout.fileno(), buffer, deadline)
                    if message.get("id") == call_id:
                        if "error" in message:
                            raise RuntimeError(message["error"])
                        return message["result"]

            target = call("Target.createTarget", {"url": "about:blank"})["targetId"]
            session = call("Target.attachToTarget", {"targetId": target, "flatten": True})["sessionId"]
            call("Page.enable", session=session)
            call("Page.navigate", {"url": base}, session)
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                ready = call("Runtime.evaluate", {"expression": "!!document.querySelector('#preset')"},
                             session)["result"].get("value")
                if ready:
                    break
                time.sleep(0.1)
            else:
                raise RuntimeError("Designer page did not load")

            checks = pathlib.Path(__file__).with_name("t7-checks.js").read_text()
            def stage(name):
                # A check that fails reports its own message. A thrown error returned by value has no text.
                wrapped = ("(async (stage) => { try { return await (" + checks + ")(stage); } "
                           "catch (error) { return {failure: String(error && error.message || error)}; } })("
                           + json.dumps(name) + ")")
                result = call("Runtime.evaluate",
                              {"expression": wrapped, "awaitPromise": True, "returnByValue": True},
                              session)
                if "exceptionDetails" in result:
                    raise RuntimeError(result["result"].get("description") or str(result["exceptionDetails"])[:600])
                value = result["result"]["value"]
                if isinstance(value, dict):
                    raise RuntimeError(f"T7 {name} stage failed: {value['failure']}")
                for row in value:
                    print(row, flush=True)

            def guest(action):
                return subprocess.run(["bash", QVM, "sudo", vm, "sh", "/tmp/qcv/studio/t7-guest.sh", action],
                                      timeout=30).returncode

            stage("prepare")
            engine = guest("engine")
            stage("speed")
            if engine == 3:
                print("RED engine capture change: approved design input is pending on this branch")
                print("RED guard takeover: the approved design engine session is required")
                return 1
            if engine:
                raise RuntimeError("Could not start the approved design engine session")
            stage("capture")
            if guest("verify"):
                raise RuntimeError("Engine file did not contain the expected pitch at each speed")
            print("PASS engine file pitch checked at 5 and 20 km/h", flush=True)
            if guest("takeover"):
                raise RuntimeError("Could not stop the test engine")
            stage("guard")
            return 0
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
            if process.returncode not in (0, -15):
                print(pathlib.Path(log.name).read_text(errors="replace")[-3000:], file=sys.stderr)


if __name__ == "__main__":
    sys.exit(run(*sys.argv[1:]))
