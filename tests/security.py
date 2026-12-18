"""Transport policy, operator credentials and PCRE2 integration on loopback."""
from pathlib import Path
import secrets
import socket
import ssl
import subprocess
import sys
import tempfile

from smoke import HOST, ROOT, connect, expect, register


def test(binary, work, openssl):
    etc = work / "etc"
    etc.mkdir()
    (work / "logs").mkdir()
    for name in ("kline", "dline", "xline", "nresv", "cresv", "simbans"):
        (etc / f"{name}.conf").touch()
    with socket.socket() as probe:
        probe.bind((HOST, 0))
        port = probe.getsockname()[1]
    helper = binary.with_name("operhash" + binary.suffix)
    password = secrets.token_hex(16)
    hashed = subprocess.check_output([helper], input=password + "\n", text=True,
                                     timeout=10).strip()
    if not hashed.startswith("$argon2id$") or password in hashed:
        raise RuntimeError("Expected an Argon2id password hash")
    config = (ROOT / "etc/local.conf").read_text(encoding="ascii")
    config = config.replace("general {", "general {\n    throttle_time = 0;")
    config = config.replace("port = 6667;", f"sslport = {port};")
    config += f"""
operator "testop" {{
    user = "*@127.0.0.1";
    password = "{hashed}";
    encrypted = yes;
    flags = all;
}};
"""
    conf = etc / "ircd.conf"

    def check(text, success, mode="-conftest"):
        conf.write_text(text, encoding="ascii")
        result = subprocess.run([binary, mode], cwd=work, capture_output=True, timeout=8)
        if result.returncode != (0 if success else 1):
            raise RuntimeError(f"Unexpected config status {result.returncode}: {result.stderr!r}")

    check(config, False)
    check(config, False, "-foreground")
    for name in ("server", "other"):
        subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048",
                        "-nodes", "-days", "1", "-subj", "/CN=localhost",
                        "-addext", "subjectAltName=IP:127.0.0.1,DNS:localhost",
                        "-keyout", etc / (name + ".key"), "-out", etc / (name + ".crt")],
                       cwd=work, check=True, timeout=20, stderr=subprocess.PIPE)
    check(config.replace(f"sslport = {port};", f"sslport = {port}; port = 6667;"), False)
    check(config.replace(hashed, "invalid"), False)
    check(config.replace("encrypted = yes", "encrypted = no"), False)
    check(config.replace(f"sslport = {port};",
                         f'sslport = {port}; tls_key = "etc/other.key";'), False)
    check(config.replace(f"sslport = {port};", f'port = {port}; tls_key = "etc/server.key";'), False)
    check(config.replace(f"sslport = {port};", f"sslport = {port}; sslpoort = 6698;"), False)
    config = config.replace(f"sslport = {port};",
                            f'sslport = {port}; tls_certificate = "etc/other.crt"; tls_key = "etc/other.key";')
    check(config, True)
    ctx = ssl.create_default_context(cafile=str(etc / "other.crt"))
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    server = subprocess.Popen([binary, "-foreground"], cwd=work)
    try:
        with connect(server, port) as plain:
            plain.sendall(b"NICK plain\r\nUSER test 0 * :Not TLS\r\n")
            try:
                response = plain.recv(512)
            except (ConnectionResetError, ConnectionAbortedError):
                response = b""
            if response:
                raise RuntimeError("TLS port accepted plaintext")
        with ctx.wrap_socket(connect(server, port), server_hostname=HOST) as alice:
            register(alice, "alice")
            alice.sendall(b"OPER testop wrong\r\n")
            expect(alice, " 464 alice ")
            alice.sendall(f"OPER testop {password}\r\n".encode())
            expect(alice, " 381 alice ")
            alice.sendall(b"NLIST -lri ^AL(IC)E$\r\n")
            expect(alice, "User 1: alice ")
            alice.sendall(b"REHASH\r\n")
            expect(alice, " 382 alice ")
            ctx.maximum_version = ssl.TLSVersion.TLSv1_2
            with ctx.wrap_socket(connect(server, port), server_hostname=HOST) as bob:
                register(bob, "bob")
                alice.sendall(b"PRIVMSG #port :hello via TLS\r\n")
                expect(bob, " PRIVMSG #port :hello via TLS\r\n")
                print("Negotiated", alice.version(), "and", bob.version())
    finally:
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=5)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        test(Path(sys.argv[1]).resolve(), Path(directory),
             sys.argv[2] if len(sys.argv) > 2 else "openssl")
    print("TLS, Argon2id, REHASH and PCRE2 checks passed")
