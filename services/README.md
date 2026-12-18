# IRC services on ShadowIRCd

**English** · [Español](README.es.md) · [Server README](../README.md)

This profile runs [Anope 2.0.21](https://github.com/anope/anope/releases/tag/2.0.21) alongside one ShadowIRCd server. NickServ manages accounts and protected nicknames, ChanServ tracks channel ownership and access, and BotServ assigns bots to registered channels. The included bot is **ShadowBot**.

## Install

1. Build and install ShadowIRCd with CMake. Stop the instance before replacing its executable. Keep the local server ID (default `1AA`) distinct from the Anope ID (default `00A`).
2. Install Anope 2.0.21 into a **fresh** directory under the server installation, named `anope`. On Windows use the [official installer](https://github.com/anope/anope/releases/tag/2.0.21). On Linux follow the [upstream build instructions](https://github.com/anope/anope/blob/2.0.21/docs/INSTALL) and select the installation directory when configuring. Keep the example configuration files. The profile uses the stock `charybdis`, `db_flatfile` and `enc_bcrypt` modules.
3. From the repository root run one of the following commands with Python 3.8 or later. Use a private installation directory writable only by the service account and administrators.

```powershell
python tools/setup_anope.py dist/windows-x64 dist/windows-x64/anope
```

```sh
python3 tools/setup_anope.py dist/linux-x64 dist/linux-x64/anope
```

For a listener using `sslport = 6697;`, add `--tls --port 6697` during setup. Enable the Anope `m_ssl_openssl` module when building from source. The IRC listener must accept connections from `127.0.0.1`. Keep plaintext IRC on loopback. Optional arguments include `--host services.local.test`, `--sid 00A` and `--network ShadowLocal`.

The script appends one include directive to `etc/ircd.conf`, keeps operator settings intact, generates a random shared link password and copies the three service configuration examples with local defaults. It refuses to overwrite an existing profile. Protect `etc/anope.conf`, `anope/conf/services.conf`, logs and database backups. Never commit them or run protocol debugging with real credentials.

## Run and verify

- **Windows** — From the installation directory run `.\bin\ircd.exe -conftest` and then `Iniciar.cmd`. With the paired directory layout, the launcher starts ShadowIRCd and Anope together. Keep the console open. Use Ctrl+C to stop the pair. For a different Anope path, start each program separately.
- **Linux** — As an unprivileged user run `./bin/ircd -conftest` and `./bin/ircd -foreground`. In another terminal run `./anope/bin/services --nofork` from the installation directory.
- Wait for synchronization. The default local connection throttle can delay a second connection from the same IP by 10 seconds. Check `logs/ircd.log` and `anope/logs/`. Run `/ison NickServ ChanServ BotServ ShadowBot` in a client.
- Restart Anope after editing its settings. Restart both processes if changing the link. To disable the integration, stop both processes, remove the generated include from `etc/ircd.conf` and move `etc/anope.conf` outside the installation. Keep the database for future use.

## Try the services

Use a new password for NickServ. Replace the placeholders and join a **new** channel where you have operator status. For clients that intercept shortcuts, use `/msg NickServ`, `/msg ChanServ`, `/msg BotServ` or `/quote NS` etc.

```irc
/msg NickServ REGISTER <account-password>
/join #lobby
/msg ChanServ REGISTER #lobby Community lounge
/msg BotServ BOTLIST
/msg BotServ ASSIGN #lobby ShadowBot
/msg BotServ SAY #lobby Welcome!
```

On reconnect use `/msg NickServ IDENTIFY <account-password>`. For help try `/NS HELP SET KILL`, `/CS HELP ACCESS` and `/BS HELP`. Identification sets user mode `+e`. NickServ accounts are independent of IRC operators. No services administrator, mail delivery or email recovery is enabled by this profile.

## Settings

| File relative to the installation | What to adjust |
| --- | --- |
| `etc/anope.conf` | The local server link, SID, shared password and ShadowBot name reservation. |
| `anope/conf/services.conf` | Uplink port and TLS, bot identity, retry interval, password policy, bcrypt cost and storage. Keep the link settings synchronized on both sides. |
| `anope/conf/nickserv.conf` | `defaults` includes `killprotect`. Set `kill` (60s), `killquick` (20s), `guestnickprefix` (Guest), `releasetimeout` (1m), `regdelay`, `expire` (21d), `passlen` or `forceemail`. |
| `anope/conf/chanserv.conf` | `defaults` includes `secureops` for new channels. Set `maxregistered`, `accessmax`, `expire` (90d), `mlock` (+nt) and privilege levels. |
| `anope/conf/botserv.conf` | `minusers` (1), `botmodes` (o), fantasy command prefixes and moderation commands. |

To change the default grace period to two minutes, set `kill = 120s` in the existing `nickserv` module. To make protection opt-in, remove `killprotect` from its `defaults`. Defaults apply to new registrations. Existing accounts can change their preference with `/NS SET KILL ON`, `QUICK` or `OFF`. Anope controls protection while connected. With Anope offline the three service names stay reserved but nickname enforcement and channel access management are unavailable.

To enable Spanish translations, uncomment `languages` and `defaultlanguage` in `services.conf`. On Linux install the `es_ES.UTF-8` locale. If the Windows binary does not recognize the language, run the launcher from a PowerShell session with `$env:LANGUAGE = "es_ES"` set. The `ns_resetpass` module and command are commented out while mail is disabled.

Back up `anope/data/anope.db` with the configuration after an orderly shutdown. The default save interval is one minute. The adapter targets these three services on one host. Other IRCd protocols, arbitrary channel modes, OperServ, SASL and multi-server networks are outside this profile.

## Test

Run `python tests/anope.py <ircd-binary> <anope-directory>`. An optional third argument points to the OpenSSL executable for a TLS run. CMake also accepts `-DSHADOW_ANOPE_ROOT=<anope-directory>` for CTest. The tests create disposable installations, use ephemeral loopback ports and verify registration, permissions, bot messages, service reconnection, persistence and nickname protection.
