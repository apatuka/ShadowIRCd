"""Run a real Anope 2.0.21 next to a disposable ShadowIRCd installation."""
from contextlib import contextmanager
import os
from pathlib import Path
import secrets
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import time

from smoke import HOST, ROOT, connect

sys.path.insert(0, str(ROOT / "tools"))
from setup_anope import setup


@contextmanager
def running(cwd, *args):
    with (cwd / "process.log").open("ab") as output:
        proc = subprocess.Popen(args, cwd=cwd, stdout=output, stderr=subprocess.STDOUT)
        try:
            yield proc
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=10)


class Client:
    def __init__(self, sock):
        self.sock = sock
        self.buffer = b""

    def send(self, line):
        self.sock.sendall((line + "\r\n").encode())

    def expect(self, text, timeout=10):
        end = time.monotonic() + timeout
        last = []
        while time.monotonic() < end:
            if b"\n" not in self.buffer:
                self.sock.settimeout(max(0.1, end - time.monotonic()))
                try:
                    packet = self.sock.recv(4096)
                except socket.timeout:
                    break
                if not packet:
                    break
                self.buffer += packet
                continue
            line, self.buffer = self.buffer.split(b"\n", 1)
            line = line.decode(errors="replace").replace("\x02", "").rstrip()
            if line.startswith("PING "):
                self.send("PONG " + line[5:])
            if text in line:
                return line
            last.append(line)
        raise AssertionError(f"Expected {text!r}, last replies {last[-4:]}")

    def register(self, name):
        self.send(f"NICK {name}\r\nUSER test 0 * :Integration test")
        self.expect(f" 001 {name} ")


def wait_online(client, process):
    for _ in range(60):
        if process.poll() is not None:
            raise AssertionError(f"Anope exited with code {process.returncode}")
        client.send("ISON NickServ ChanServ BotServ ShadowBot")
        line = client.expect(" 303 ")
        if all(nick in line for nick in ("NickServ", "ChanServ", "BotServ", "ShadowBot")):
            return
        time.sleep(.25)
    raise AssertionError("Services failed to synchronize")


def configure(ircd, anope, package, port, openssl):
    for directory in ("bin", "lib", "locale"):
        if (package / directory).is_dir():
            shutil.copytree(package / directory, anope / directory)
    (anope / "conf").mkdir()
    for example in (package / "conf").glob("*.example.conf"):
        shutil.copy(example, anope / "conf")
    (ircd / "etc").mkdir(parents=True)
    (ircd / "logs").mkdir()
    for name in ("kline", "dline", "xline", "nresv", "cresv", "simbans"):
        (ircd / f"etc/{name}.conf").touch()
    config = (ROOT / "etc/local.conf").read_text(encoding="ascii")
    config = config.replace("general {", "general {\n    throttle_time = 0;")
    if openssl:
        subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048",
                        "-nodes", "-days", "1", "-subj", "/CN=localhost",
                        "-addext", "subjectAltName=IP:127.0.0.1,DNS:localhost",
                        "-keyout", "etc/server.key", "-out", "etc/server.crt"],
                       cwd=ircd, check=True, timeout=20, stderr=subprocess.PIPE)
        config = config.replace("port = 6667;", "sslport = 6667;")
    main = ircd / "etc/ircd.conf"
    main.write_text(config.replace("port = 6667;", f"port = {port};"), encoding="ascii")
    original = main.read_bytes()
    setup(ircd, anope, port, tls=bool(openssl))
    if not main.read_bytes().startswith(original):
        raise AssertionError("Installer changed existing IRC settings")
    try:
        setup(ircd, anope, port, tls=bool(openssl))
    except (FileExistsError, ValueError):
        pass
    else:
        raise AssertionError("Installer accepted an existing configuration")
    for filename, old, new in (("nickserv.conf", "kill = 60s", "kill = 5s"),
                               ("services.conf", "updatetimeout = 1m", "updatetimeout = 2s")):
        path = anope / "conf" / filename
        data = path.read_text(encoding="utf-8")
        if old not in data:
            raise AssertionError(f"Missing option {old}")
        path.write_text(data.replace(old, new), encoding="utf-8")


def test(binary, package, work, openssl):
    ircd, anope = work / "ircd", work / "anope"
    services = anope / "bin" / ("anope.exe" if os.name == "nt" else "services")
    with socket.socket() as probe:
        probe.bind((HOST, 0))
        port = probe.getsockname()[1]
    configure(ircd, anope, package, port, openssl)

    def open_client():
        sock = connect(server, port)
        if not openssl:
            return sock
        context = ssl.create_default_context(cafile=str(ircd / "etc/server.crt"))
        return context.wrap_socket(sock, server_hostname=HOST)

    subprocess.run([binary, "-conftest"], cwd=ircd, timeout=10, check=True)
    password = secrets.token_hex(12)
    with running(ircd, binary, "-foreground") as server, open_client() as sock:
        client = Client(sock)
        client.send("NICK nIcKsErV")
        client.expect(" 432 ")
        client.register("Testing")
        client.send("NS HELP")
        client.expect(" 440 Testing NickServ ")
        with running(anope, services, "--nofork") as svc:
            wait_online(client, svc)
            client.send("PRIVMSG NickServ,#room :HELP")
            client.expect("Message IRC services separately")
            client.send(f"PRIVMSG NickServ :REGISTER {password}")
            client.expect("Nickname Testing registered")
            client.expect(" MODE Testing :+e")
            client.send("JOIN #room")
            client.expect(" 366 Testing #room ")
            client.send("CS REGISTER #room Test channel")
            client.expect("Channel #room registered")
            client.send("BS BOTLIST")
            client.expect("ShadowBot")
            client.send("BS ASSIGN #room ShadowBot")
            client.expect("has been assigned to #room")
            client.send("BS SAY #room integration-ok")
            client.expect("ShadowBot!shadow@services.local.test PRIVMSG #room :integration-ok")
            with open_client() as other:
                guest = Client(other)
                guest.register("Visitor")
                guest.send("JOIN #room")
                guest.expect(" 366 Visitor #room ")
                guest.send("BS UNASSIGN #room")
                guest.expect("You must be logged into an account")
            client.send("NS LOGOUT")
            client.expect(" MODE Testing :-e")
            client.send(f"NICKSERV IDENTIFY {password}")
            client.expect(" MODE Testing :+e")
            db = anope / "data/anope.db"
            for _ in range(40):
                if db.exists() and b"#room" in db.read_bytes() and b"ShadowBot" in db.read_bytes():
                    break
                time.sleep(.25)
            else:
                raise AssertionError("No persistent channel and bot registration")
            if password.encode() in db.read_bytes():
                raise AssertionError("Plaintext password in database")
        client.expect(" MODE Testing :-e")
        client.send("BS HELP")
        client.expect(" 440 Testing BotServ ")
        with running(anope, services, "--nofork") as svc:
            wait_online(client, svc)
            client.send(f"NS IDENTIFY {password}")
            client.expect(" MODE Testing :+e")
            client.send("BS SAY #room persisted")
            client.expect(" PRIVMSG #room :persisted")
            client.send("NICK Different")
            client.expect(" NICK :Different")
            with open_client() as other:
                guest = Client(other)
                guest.register("Testing")
                guest.expect("I will change your nick")
                guest.expect(" NICK :Guest", timeout=13)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        try:
            test(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), work,
                 sys.argv[3] if len(sys.argv) > 3 else None)
        except Exception:
            for path in (work / "ircd/logs/ircd.log", work / "anope/process.log"):
                if path.exists():
                    print(path.read_text(errors="replace")[-1200:], file=sys.stderr)
            raise
    print("Anope integration test passed")
