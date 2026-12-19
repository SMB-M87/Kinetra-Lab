"""Records a lab's run over the agent channel and replays it, as an agent would (SMB-M87/Kinetra#427).

Usage: record_session.py RECORD PROGRAM [ARGS...]

Starts PROGRAM ARGS --control-port 0 --record RECORD, sends a short session of commands and
`quit`, then runs PROGRAM --replay RECORD --to 40 and PROGRAM --replay RECORD, and checks that
both replays pass. Exits non-zero with the reason on any difference. Run by CTest
(`kinetra_<lab>_control_record_session`).
"""

import json
import re
import socket
import subprocess
import sys
import threading

TIMEOUT = 60
SESSION = ["step 5", "run-to 30", "pause", "step 10", "run-to 60", "quit"]


def fail(message: str, process=None) -> None:
    if process:
        process.kill()
    print(f"record session: {message}", file=sys.stderr)
    sys.exit(1)


def record(program: list[str], path: str) -> None:
    process = subprocess.Popen(program + ["--control-port", "0", "--record", path], stdin=subprocess.DEVNULL,
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    port: list[int] = []
    found = threading.Event()

    def read_stderr() -> None:
        for line in process.stderr:
            sys.stderr.write(line)
            match = re.match(r"Control port: (\d+)$", line.strip())
            if match and not port:
                port.append(int(match.group(1)))
                found.set()
        found.set()

    threading.Thread(target=read_stderr, daemon=True).start()
    if not found.wait(TIMEOUT) or not port:
        fail("no `Control port: N` line on stderr", process)
    with socket.create_connection(("127.0.0.1", port[0]), timeout=TIMEOUT) as client:
        reader = client.makefile("r")
        for line in SESSION:
            client.sendall((line + "\n").encode())
            answer = json.loads(reader.readline())
            if not answer.get("ok"):
                fail(f"`{line}` failed: {answer}", process)
    try:
        code = process.wait(TIMEOUT)
    except subprocess.TimeoutExpired:
        fail("still running after `quit`", process)
    if code != 0:
        fail(f"exit code {code} after `quit`")


def replay(program: str, path: str, extra: list[str]) -> dict:
    done = subprocess.run([program, "--replay", path] + extra, capture_output=True, text=True, timeout=TIMEOUT)
    sys.stderr.write(done.stderr)
    lines = [line for line in done.stdout.splitlines() if line.startswith("{")]
    if done.returncode != 0 or not lines:
        fail(f"replay {extra} exited {done.returncode}: {done.stdout.strip()}")
    result = json.loads(lines[-1])
    if result.get("replay") != "passed":
        fail(f"replay {extra} did not pass: {result}")
    return result


def main() -> None:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    path, program = sys.argv[1], sys.argv[2:]
    record(program, path)
    partial = replay(program[0], path, ["--to", "40"])
    whole = replay(program[0], path, [])
    if partial["reached"]["tick"] != 40 or whole["reached"]["tick"] != 60:
        fail(f"replays reached {partial['reached']} and {whole['reached']}, not ticks 40 and 60")
    print(f"record session: {whole['frames']} frames recorded, replayed to tick 40 and to the end")


if __name__ == "__main__":
    main()
