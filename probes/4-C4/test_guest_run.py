import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_check_design import DESIGN


class GuestRunTest(unittest.TestCase):
    def test_transfers_existing_model_and_checks_six_designs(self):
        probe = Path(__file__).resolve().parent
        with tempfile.TemporaryDirectory(dir=probe) as directory:
            scratch = Path(directory)
            runner = scratch / "probe"
            runner.mkdir()
            for name in ("run.sh", "check_design.py", "prompt.txt", "design.gbnf"):
                shutil.copyfile(probe / name, runner / name)

            assets = scratch / "shared assets"
            assets.mkdir()
            model = assets / "qwen2.5-0.5b-instruct-q4_k_m.gguf"
            model.touch()
            (scratch / "completion.txt").write_text(DESIGN + " [end of text]\n\n\n")
            qvm = scratch / "qvm"
            qvm.write_text(r'''#!/usr/bin/env bash
set -eu
[[ $2 == guest ]]
case $1 in
    put)
        [[ $3 == "$MODEL_PATH" ]] || { echo 'shared model path was not used' >&2; exit 1; }
        [[ -f $3 && -f $4 && -f $5 && $6 == quiet-car-c4 ]]
        ;;
    ssh)
        if [[ $3 == *llama-completion* ]]; then
            printf '%s\n' "$3" >> "$TEST_DIR/commands.txt"
            cat "$TEST_DIR/completion.txt"
            echo 'eval time = 40 tokens per second' >&2
        fi
        ;;
    *) exit 1 ;;
esac
''')
            qvm.chmod(0o755)
            env = dict(os.environ, MODEL_PATH=str(model), TEST_DIR=str(scratch))
            env["PATH"] = f"{scratch}:{env['PATH']}"
            result = subprocess.run(
                ["bash", str(runner / "run.sh"), "guest"],
                cwd=scratch, env=env, capture_output=True, text=True, timeout=20,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.count("parses=yes"), 6)
            self.assertEqual(result.stdout.count("40 tokens per second"), 6)
            commands = (scratch / "commands.txt").read_text().splitlines()
            self.assertEqual(len(commands), 6)
            for command in commands:
                self.assertIn("OPENBLAS_NUM_THREADS=1", command)
            self.assertTrue(all("on -p" not in command for command in commands[:5]))
            self.assertIn("on -p 8 llama-completion", commands[-1])
            self.assertIn("--seed 6", commands[-1])
