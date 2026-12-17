#!/usr/bin/env python3

import argparse
import socket
import statistics
import subprocess
import tempfile
import time
from pathlib import Path


def run_trial(command, payload):
    with tempfile.TemporaryDirectory(prefix="task30-", dir="/tmp") as directory:
        socket_path = str(Path(directory) / "task30.sock")
        with subprocess.Popen(
            command, cwd=directory, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True
        ) as server:
            try:
                deadline = time.monotonic() + 5
                while True:
                    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
                        client.settimeout(10)
                        try:
                            client.connect(socket_path)
                        except (FileNotFoundError, ConnectionRefusedError):
                            if server.poll() is not None or time.monotonic() >= deadline:
                                raise RuntimeError("Server did not start")
                        else:
                            start = time.perf_counter()
                            client.sendall(payload)
                            client.shutdown(socket.SHUT_WR)
                            if client.recv(1) != b"":
                                raise RuntimeError("Unexpected response from server")
                            elapsed_ms = (time.perf_counter() - start) * 1000
                            break
                    time.sleep(0.005)

                _, diagnostics = server.communicate(timeout=5)
                if server.returncode != 0:
                    raise RuntimeError(f"Server failed during the trial: {diagnostics.strip()}")
                return elapsed_ms
            finally:
                if server.poll() is None:
                    server.kill()


def main():
    parser = argparse.ArgumentParser(description="Compare task30 server read modes")
    parser.add_argument("server", nargs="?", default="./server", type=Path)
    args = parser.parse_args()
    server = str(args.server.resolve())
    modes = {"blocking": [server], "nonblocking": [server, "--nonblocking"]}
    timings = {mode: [] for mode in modes}
    payload_size = 4 * 1024**2
    pattern = b"HeLLo, WoRld! 123 "
    payload = (pattern * (1 + payload_size // len(pattern)))[:payload_size - 1] + b"\n"
    trials = 20

    for trial in range(trials):
        order = list(modes) if trial % 2 == 0 else list(reversed(modes))
        for mode in order:
            timings[mode].append(run_trial(modes[mode], payload))

    print(f"{len(payload):,} bytes per transfer, {trials} trials per mode")
    for mode, samples in timings.items():
        print(f"{mode:11s} median {statistics.median(samples):.3f} ms"
              f" (min {min(samples):.3f}, max {max(samples):.3f})")


if __name__ == "__main__":
    main()
