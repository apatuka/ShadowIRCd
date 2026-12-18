<p align="center">
  <img src="assets/shadowircd.png" alt="ShadowIRCd sd monogram" width="128" height="128">
</p>

<h1 align="center">ShadowIRCd 4.0-1 for Windows and Linux</h1>

<p align="center">
  <strong>English</strong> · <a href="README.es.md">Español</a>
</p>

<p align="center">
  <a href="https://github.com/apatuka/ShadowIRCd/actions/workflows/ci.yml"><img src="https://github.com/apatuka/ShadowIRCd/actions/workflows/ci.yml/badge.svg" alt="Build and test"></a>
</p>

This community port brings the original C code of **ShadowIRCd 4.0-1**, an IRC server released in 2005, to Linux and 64-bit Windows. You can run the server in plain IRC mode or require TLS for all client connections. The server uses Argon2id to hash operator passwords.

[Build on Linux](#build-on-linux) · [Build on Windows](#build-on-windows-with-mingw-w64) · [Configure TLS](#require-tls) · [IRC services](#irc-services-with-anope) · [Security (Spanish)](SECURITY.md) · [Origins and licenses](#origins-and-licenses)

## Quick start

1. Run `git clone https://github.com/apatuka/ShadowIRCd.git` and change into the `ShadowIRCd` directory.
2. Follow the CMake build and installation instructions for your platform. The Autotools guides describe the original release.
3. From the installation directory, run `Iniciar.cmd` on Windows or `./bin/ircd -foreground` on Linux.
4. Connect your IRC client to `127.0.0.1` on port `6667`. Read the [security guidelines (in Spanish)](SECURITY.md) before allowing remote connections.

The [default configuration](etc/local.conf) listens only on **127.0.0.1:6667** and defines no operators. CMake preserves your existing configuration when you reinstall.

The CMake build uses IPv4, the 8-bit PCRE2 library, OpenSSL 3 and libsodium. It links the standard modules into the executable and excludes the historical copy of PCRE 5.5.

## Choose a connection mode

Edit **only the `listen` block** in your installation’s `etc/ircd.conf`. On Windows, the usual path is `dist/windows-x64/etc/ircd.conf`. Leave any `operator` blocks intact. Restart the server to switch modes.

### Plain IRC

```conf
listen {
    ip = "127.0.0.1";
    port = 6667;
};
```

Messages and the `OPER` password travel in cleartext. Keep this mode on the loopback interface.

### Require TLS

```conf
listen {
    ip = "127.0.0.1";
    sslport = 6697;
    tls_certificate = "etc/server.crt";
    tls_key = "etc/server.key";
};
```

- Clients start the TLS handshake as soon as they connect. The server supports TLS 1.2 and 1.3 and keeps the historical `sslport` setting for compatibility.
- Place the PEM certificate chain in `etc/server.crt` and its matching PEM private key, without a passphrase, in `etc/server.key`. These default paths are relative to the installation directory. Restrict access to the key and keep it out of version control.
- Use a valid certificate that the client trusts and that covers the hostname or IP address the client connects to. The server checks that it can load the certificate and key. The client verifies the server’s identity. The tests generate temporary certificates.
- All ports must use the same mode. If you have multiple `listen` blocks with `sslport`, they share one certificate and key. Specify the paths only once. The server refuses to start if you mix `port` and `sslport`, omit required files or provide a mismatched key.
- Use `REHASH` to reload certificates without switching modes. If the server rejects the new listener settings, the existing ports remain active. To switch from plain IRC to TLS, validate the configuration, restart the server and check the listening port.

TLS applies to incoming client connections. This port does not support STARTTLS or TLS for outgoing server links.

### Validate the configuration and start the server

On Windows, run this command from the installation directory to check the configuration, even while the server is running.

```powershell
.\bin\ircd.exe -conftest -pidfile etc/ircd-check.pid
```

Once the server is stopped, start it with `Iniciar.cmd` or `.\bin\ircd.exe -foreground`.

On Linux, run `./bin/ircd -conftest -pidfile etc/ircd-check.pid` and then `./bin/ircd -foreground` as an unprivileged user. The server refuses to run as root.

The configuration check does not reserve the port. Confirm that the server starts and check `logs/ircd.log`.

## IRC services with Anope

The optional [Anope 2.0.21](https://github.com/anope/anope/releases/tag/2.0.21) profile adds **NickServ**, **ChanServ** and **BotServ**. Anope runs as a second process on the same host and connects to the existing IRC port. ShadowIRCd can still run independently without the link.

[Installation and configuration guide](services/README.md) · [Anope template](services/services.conf.in)

Use `/msg NickServ HELP`, `/msg ChanServ HELP` or `/msg BotServ HELP`. The server also accepts `/NS`, `/CS` and `/BS`. New accounts have 60 seconds to identify before NickServ changes their nickname to a guest name. Adjust this policy in `anope/conf/nickserv.conf`.

## Operators

Each `operator` block requires `encrypted = yes;` and a libsodium Argon2id hash. If you are upgrading an existing installation, generate a new hash for each operator password before starting the server. The server rejects plaintext and MD5-crypt entries.

To generate a hash without displaying the password, run this Python snippet from the installation directory.

```python
import getpass, os, subprocess
helper = "bin/operhash.exe" if os.name == "nt" else "./bin/operhash"
secret = getpass.getpass("Operator password ")
print(subprocess.check_output([helper], input=secret + "\n", text=True).strip())
```

Copy the entire output into the `password` field, enclosed in double quotes. Restrict the operator mask to the addresses you use for administration. The setting `flags = all;` grants every IRC operator privilege this version recognizes. Only operators can use `MKPASSWD`, which returns just the hash. Prefer the local helper to avoid sending passwords over IRC.

Limit write access to `bin` and `etc` to system and maintenance accounts. On Linux, restrict access to the configuration and private key. On Windows, also check permissions inherited from parent directories. See the [security guide (in Spanish)](SECURITY.md) for known limitations.

## Build on Linux

On Debian 12, install `build-essential cmake ninja-build libcrypt-dev libpcre2-dev libssl-dev libsodium-dev openssl python3`. From the repository root, run the following commands as a regular user.

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --parallel
ctest --test-dir build-linux --output-on-failure
cmake --install build-linux --prefix "$PWD/dist/linux-x64"
```

## Build on Windows with MinGW-w64

In the MSYS2 UCRT64 shell, install the dependencies and build in a fresh directory. Stop any running instance before replacing its executable.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pcre2,openssl,libsodium,python}
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
ctest --test-dir build-win --output-on-failure
cmake --install build-win --prefix dist/windows-x64
```

The Windows executable `ircd.exe` includes the [ShadowIRCd icon](assets/shadowircd.ico) in ten sizes from 16 to 256 pixels. To change it, replace the [square PNG](assets/shadowircd.png), run `.\tools\New-ShadowIcon.ps1` in PowerShell on Windows and rebuild. Native and cross-compiled builds use the ICO file in the repository.

## Cross-compile with Docker

The tested environment uses Debian 12, GCC and MinGW-w64. [cmake/build-mingw-deps.sh](cmake/build-mingw-deps.sh) downloads the OpenSSL, PCRE2 and libsodium sources for the Windows build and verifies their SHA-256 checksums. To use the Windows certificate store for downloads, first run `.\cmake\Cache-Dependencies.ps1` in PowerShell. Docker will reuse the files in `cmake/deps`.

```sh
docker build -f cmake/Dockerfile -t shadowircd-build:secure .
```

[cmake/build-both.sh](cmake/build-both.sh) builds for both platforms and runs the native Linux tests inside the container. Mount the source tree read-only at `/src` and a writable output directory at `/out`. Run the script as an unprivileged user. To build only for Windows inside the container, pass `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake` to CMake.

## Tests

CTest registers `irc-local` when it finds Python 3.8 or later. It also registers `irc-security` when the `openssl` command is available. To test the Windows executables on Windows, run these commands from the repository root with Python and OpenSSL installed.

```powershell
python tests/smoke.py dist/windows-x64/bin/ircd.exe
python tests/security.py dist/windows-x64/bin/ircd.exe
```

The second script accepts the path to `openssl.exe` as an optional argument. Each test creates a temporary installation on an available local port. The tests cover client registration, messaging between two clients, TLS enforcement, authentication, a PCRE2 query and configuration reloads.

## Origins and licenses

The [first commit](https://github.com/apatuka/ShadowIRCd/commit/7cabd40ac10a9101319257ff205e2796449130e5) reproduces the files from the [original ShadowIRCd 4.0-1 release](https://sourceforge.net/projects/shadowircd.berlios/files/) dated April 30, 2005. The SHA-256 checksum of `shadowircd-4.0-1.tar.gz` is `9f8d9f4bdf05cd1d00056e9c2ebc82815462edbad201d551b826aeea479da945`. Subsequent commits contain the changes made for this port.

The repository preserves the [original team credits](Shadow-team), the [Shadow Public License 1.0](LICENSE) and the license notices in individual files. It includes the [GNU GPL version 2](LICENSES/GPL-2.0.txt) for components that reference it. Dependencies retain their own licenses.
