"""Record the words scene in one interactive guest shell."""

from pathlib import Path
import re
import shlex
import subprocess
import sys
from time import sleep

import pexpect


def record(machine, out):
    tool = Path(__file__).resolve().parents[1] / "tools" / "qvm"
    info = subprocess.check_output(["bash", tool, "info", machine], text=True, timeout=20)
    port = re.search(r"\bssh_port=(\d+)", info)[1]
    remote = ("echo qnxuser | sudo -S -p '' sh -c "
              + shlex.quote("cd /tmp/qcv/run && PS1='QNX # ' ENV=/dev/null exec /bin/sh -i </dev/tty"))
    shell = shlex.join([
        "sshpass", "-p", "qnxuser", "ssh", "-q", "-tt", "-o", "StrictHostKeyChecking=no",
        "-o", "UserKnownHostsFile=/dev/null", "-p", port, "qnxuser@127.0.0.1", remote,
    ])
    flags = ["rec", "-q", "--cols", "80", "--rows", "18", "-c", shell, str(out / "words.cast")]
    with pexpect.spawn("asciinema", flags, dimensions=(18, 80), encoding="utf-8", timeout=20) as terminal:
        with (out / "terminal.txt").open("w", encoding="utf-8") as log:
            terminal.logfile_read = log
            command = terminal.sendline
            expect = terminal.expect_exact
            prompt = "QNX # "
            expect(prompt)
            sleep(0.6)
            command("sh words-guest.sh draft")
            expect("Draft ready for the checker.", timeout=240)
            expect(prompt)
            sleep(5)
            command(r"printf '\033[2J\033[H'")
            expect(prompt)
            command("./avas-designer guest draft.txt un_r138_01.profile active.design")
            expect("proposal accepted source=guest")
            expect(prompt)
            command("cat active.design")
            expect("peak_limit_dbfs=-3")
            expect(prompt)
            sleep(5)
            command("sh words-guest.sh play")
            expect("Engine playing at 5 km/h.")
            expect("Playback complete.")
            expect(prompt)
            command("sh words-guest.sh refusal")
            expect("proposal refused: expected the five line design draft")
            expect("Active design unchanged.")
            expect(prompt)
            sleep(6)
            command("exit")
            terminal.expect(pexpect.EOF)


if __name__ == "__main__":
    record(sys.argv[1], Path(sys.argv[2]).resolve())
