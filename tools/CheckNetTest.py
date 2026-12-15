"""Exercise both ends of a built NetTest directly and through a local packaged relay."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
import re
import socket
import subprocess
import time


def ephemeral_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return str(sock.getsockname()[1])


def launch(stack, argv):
    proc = subprocess.Popen(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            encoding="utf-8", errors="replace",
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))

    def close():
        if proc.poll() is None:
            proc.kill()
        proc.wait(timeout=5)
        proc.stdout.close()

    stack.callback(close)
    return proc


def registration(stream, relayed):
    for line in stream:
        if relayed:
            code = re.search(r"JOIN CODE:\s+([A-Z2-9]{6})", line)
            if code:
                return code[1]
        elif any(word in line.lower() for word in ("waiting", "hosting", "hosted")):
            return None
    raise RuntimeError("Host exited before registration")


def result(mode, role, seconds, proc, output):
    if f"Testing for {seconds} seconds" not in output:
        raise RuntimeError(f"{mode} {role} did not start its requested measurement")
    checks = [line.strip() for line in output.splitlines() if line.strip().startswith(("PASS", "FAIL"))]
    if proc.returncode or len(checks) != 4 or any(not line.startswith("PASS") for line in checks):
        raise RuntimeError(f"{mode} {role} failed the connection diagnostic")
    print(" | ".join((mode, role, f"{seconds}s", *checks)), flush=True)


def exercise(exe, bundle, relayed, host_seconds, guest_seconds):
    mode = "relay" if relayed else "direct"
    # End the subprocesses before joining any readers on timeout.
    with ThreadPoolExecutor(max_workers=1) as pool, ExitStack() as stack:
        host_port = ephemeral_port()
        endpoint = "none"
        if relayed:
            relay_port = ephemeral_port()
            while relay_port == host_port:
                relay_port = ephemeral_port()
            endpoint = "127.0.0.1:" + relay_port
            relay = launch(stack, [bundle / "runtime/python.exe", "-I", "-B", bundle / "Relay.pyz",
                                   "--bind", "127.0.0.1", "--port", relay_port, "--lag", "20",
                                   "--jitter", "5", "--loss", "1"])
            time.sleep(.6)
            if relay.poll() is not None:
                raise RuntimeError("Relay exited during startup")
        host = launch(stack, [exe, "host", host_port, "--seconds", str(host_seconds), "--relay", endpoint])
        code = pool.submit(registration, host.stdout, relayed).result(timeout=12)
        remaining_host_output = pool.submit(host.stdout.read)
        client = launch(stack, [exe, "join", code if relayed else "127.0.0.1:" + host_port,
                                "--seconds", str(guest_seconds), "--relay", endpoint])
        client_output, _ = client.communicate(timeout=max(host_seconds, guest_seconds) + 25)
        host.wait(timeout=12)
        result(mode, "host", host_seconds, host, remaining_host_output.result(timeout=5))
        result(mode, "client", guest_seconds, client, client_output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("nettest", type=Path)
    parser.add_argument("relay_bundle", type=Path)
    args = parser.parse_args()
    for relayed, host, guest in ((False, 10, 10), (True, 10, 10), (False, 7, 10), (True, 11, 7)):
        exercise(args.nettest.resolve(), args.relay_bundle.resolve(), relayed, host, guest)
