"""Exercise an installed or freshly built IRC daemon on an ephemeral local port."""
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
HOST = "127.0.0.1"


def connect(server, port):
    deadline = time.monotonic() + 10
    while server.poll() is None:
        try:
            return socket.create_connection((HOST, port), timeout=3)
        except ConnectionRefusedError:
            if time.monotonic() > deadline:
                raise
            time.sleep(0.1)
    raise RuntimeError(f"ircd exited with status {server.returncode}")


def expect(client, text):
    data = b""
    deadline = time.monotonic() + 30
    while text.encode() not in data:
        client.settimeout(max(0.1, deadline - time.monotonic()))
        try:
            chunk = client.recv(4096)
        except socket.timeout:
            chunk = b""
        if not chunk or time.monotonic() >= deadline:
            raise RuntimeError(f"Expected {text!r}, received {data!r}")
        data += chunk


def register(client, nick):
    client.sendall(f"NICK {nick}\r\nUSER test 0 * :Local test\r\n".encode())
    expect(client, f" 001 {nick} ")
    client.sendall(b"JOIN #port\r\n")
    expect(client, f" 366 {nick} #port ")


def test(binary, work):
    (work / "etc").mkdir()
    (work / "logs").mkdir()
    with socket.socket() as probe:
        probe.bind((HOST, 0))
        port = probe.getsockname()[1]
    config = (ROOT / "etc/local.conf").read_text(encoding="ascii")
    if "port = 6667;" not in config:
        raise RuntimeError("Unexpected local.conf port")
    # The two clients connect from the same IP without waiting ten seconds.
    config = config.replace("general {", "general {\n    throttle_time = 0;")
    (work / "etc/ircd.conf").write_text(config.replace("port = 6667;", f"port = {port};"))
    for name in ("kline", "dline", "xline", "nresv", "cresv", "simbans"):
        (work / f"etc/{name}.conf").touch()

    subprocess.run([binary, "-version"], cwd=work, check=True, timeout=10)
    subprocess.run([binary, "-conftest"], cwd=work, check=True, timeout=10)
    server = subprocess.Popen([binary, "-foreground"], cwd=work)
    try:
        with connect(server, port) as alice, connect(server, port) as bob:
            register(alice, "alice")
            register(bob, "bob")
            alice.sendall(b"PRIVMSG #port :hello from alice\r\n")
            expect(bob, " PRIVMSG #port :hello from alice\r\n")
            bob.sendall(b"PING :ping-test\r\n")
            expect(bob, " PONG irc.local.test :ping-test\r\n")
            alice.sendall(b"QUIT :done\r\n")
            expect(bob, " QUIT :")
    finally:
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=5)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        try:
            test(Path(sys.argv[1]).resolve(), work)
        except Exception:
            log = work / "logs/ircd.log"
            if log.exists():
                print(log.read_text(errors="replace"), file=sys.stderr)
            raise
    print("IRC smoke test passed")
