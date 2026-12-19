"""Records a lab's run over the agent channel and replays it, as an agent would (SMB-M87/Kinetra#427).

Usage: record_session.py [--session "CMD|CMD|..." --ticks PART WHOLE] RECORD PROGRAM [ARGS...]

Starts PROGRAM ARGS --control-port 0 --record RECORD, sends a short session of commands and
`quit`, then runs PROGRAM --replay RECORD --to PART and PROGRAM --replay RECORD, and checks that
both replays pass and reach ticks PART and WHOLE. The default session is a few steps and run-tos
with PART 40 and WHOLE 60. Exits non-zero with the reason on any difference. Run by CTest
(`kinetra_<lab>_control_record_session` and its variants).
"""

import json
import re
import socket
import subprocess
import sys
import threading

TIMEOUT = 60
SESSION = ["step 5", "run-to 30", "pause", "step 10", "run-to 60"]


def fail(message: str, process=None) -> None:
    if process:
        process.kill()
    print(f"record session: {message}", file=sys.stderr)
    sys.exit(1)


def record(program: list[str], path: str, session: list[str]) -> None:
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
        for line in session + ["quit"]:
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
    arguments = sys.argv[1:]
    session, part, whole_tick = SESSION, 40, 60
    if arguments[:1] == ["--session"] and len(arguments) >= 5 and arguments[2] == "--ticks":
        session = arguments[1].split("|")
        part, whole_tick = int(arguments[3]), int(arguments[4])
        arguments = arguments[5:]
    if len(arguments) < 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    path, program = arguments[0], arguments[1:]
    record(program, path, session)
    partial = replay(program[0], path, ["--to", str(part)])
    whole = replay(program[0], path, [])
    if partial["reached"]["tick"] != part or whole["reached"]["tick"] != whole_tick:
        fail(f"replays reached {partial['reached']} and {whole['reached']}, not ticks {part} and {whole_tick}")
    print(f"record session: {whole['frames']} frames recorded, replayed to tick {part} and to the end")


if __name__ == "__main__":
    main()
