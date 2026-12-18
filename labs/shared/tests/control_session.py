"""Drives a lab's executable over the agent channel, as an agent would (SMB-M87/Kinetra#425).

Usage: control_session.py PROGRAM [ARGS...]

Starts PROGRAM ARGS --control-port 0, reads the port from its `Control port: N` line on
stderr, sends `step 1` and `quit`, and checks both answers and exit code 0. Exits non-zero with
the reason on any difference. Run by CTest (`kinetra_<lab>_control_session`).
"""

import json
import re
import socket
import subprocess
import sys
import threading

TIMEOUT = 30


def fail(message: str, process: subprocess.Popen) -> None:
    process.kill()
    print(f"control session: {message}", file=sys.stderr)
    sys.exit(1)


def main() -> None:
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    process = subprocess.Popen(sys.argv[1:] + ["--control-port", "0"], stdin=subprocess.DEVNULL,
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    port: list[int] = []
    found = threading.Event()

    def read_stderr() -> None:
        # Reads every line, so a program that logs to stderr never blocks on a full pipe.
        for line in process.stderr:
            sys.stderr.write(line)
            match = re.match(r"Control port: (\d+)$", line.strip())
            if match and not port:
                port.append(int(match.group(1)))
                found.set()
        found.set()

    reader = threading.Thread(target=read_stderr, daemon=True)
    reader.start()
    if not found.wait(TIMEOUT) or not port:
        fail("no `Control port: N` line on stderr", process)

    answers = []
    with socket.create_connection(("127.0.0.1", port[0]), timeout=TIMEOUT) as client:
        client.sendall(b"step 1\nquit\n")
        buffer = b""
        while len(answers) < 2:
            chunk = client.recv(4096)
            if not chunk:
                break
            buffer += chunk
            while b"\n" in buffer and len(answers) < 2:
                line, buffer = buffer.split(b"\n", 1)
                answers.append(json.loads(line))
    if len(answers) != 2:
        fail(f"expected 2 answers, got {answers}", process)
    step, quit_answer = answers
    if not (step.get("ok") and step.get("command") == "step" and step.get("ticks") == 1 and step.get("tick", 0) >= 1):
        fail(f"unexpected answer to `step 1`: {step}", process)
    if not (quit_answer.get("ok") and quit_answer.get("command") == "quit"):
        fail(f"unexpected answer to `quit`: {quit_answer}", process)
    try:
        code = process.wait(TIMEOUT)
    except subprocess.TimeoutExpired:
        fail("still running after `quit`", process)
    if code != 0:
        print(f"control session: exit code {code} after `quit`", file=sys.stderr)
        sys.exit(1)
    print(f"control session: step answered at tick {step['tick']}, quit, exit 0")


if __name__ == "__main__":
    main()
