import json
import signal
import socket
import subprocess
import sys
import time

TIMEOUT = 30
SECOND_SIGNAL = 0.001
CONNECT, CONNACK, PUBLISH, DISCONNECT = 1, 2, 3, 14


def packet(stream) -> tuple[int, int, bytes] | None:
    first = stream.read(1)
    if not first:
        return None
    size = shift = 0
    while True:
        byte = stream.read(1)[0]
        size |= (byte & 0x7F) << shift
        shift += 7
        if byte < 0x80:
            return first[0] >> 4, first[0] & 0xF, stream.read(size)


def main() -> None:
    with socket.create_server(("127.0.0.1", 0)) as server:
        server.settimeout(TIMEOUT)
        address = f"127.0.0.1:{server.getsockname()[1]}"
        process = subprocess.Popen([*sys.argv[1:], "--mqtt", address], stdin=subprocess.DEVNULL)
        try:
            peer, _ = server.accept()
            peer.settimeout(TIMEOUT)
            stream = peer.makefile("rb")
            assert packet(stream)[0] == CONNECT
            peer.sendall(bytes([CONNACK << 4, 2, 0, 0]))
            kept: dict[str, bytes] = {}
            last = None
            interrupted = False
            while received := packet(stream):
                last, flags, body = received
                if last != PUBLISH or not flags & 1:
                    continue
                end = 2 + int.from_bytes(body[:2], "big")
                topic = body[2:end].decode()
                kept[topic] = body[end:]
                if not interrupted and "/mover/" in topic:
                    process.send_signal(signal.SIGINT)
                    time.sleep(SECOND_SIGNAL)
                    process.send_signal(signal.SIGINT)
                    interrupted = True
            code = process.wait(TIMEOUT)
        finally:
            process.kill()
    left = {topic: payload for topic, payload in kept.items() if payload}
    assert interrupted, "no mover came"
    assert last == DISCONNECT, f"the last packet is of type {last}, not a goodbye"
    assert list(left) == ["kinetra/i4sim/main/status"], f"still on the broker: {sorted(left)}"
    assert json.loads(left["kinetra/i4sim/main/status"])["state"] == "gone"
    assert code == 128 + signal.SIGINT, f"exit code {code}"
    print(f"interrupted run: {len(kept) - 1} topics cleared")


if __name__ == "__main__":
    main()
