"""Create a private ShadowIRCd / Anope 2.0.21 profile for a single host."""
import argparse
import os
from pathlib import Path
import re
import secrets
import string

ROOT = Path(__file__).resolve().parents[1]


def setup(ircd, anope, port=6667, tls=False, host="services.local.test",
          sid="00A", network="ShadowLocal"):
    if not re.fullmatch(r"[0-9][A-Z0-9]{2}", sid):
        raise ValueError("Invalid Anope server ID")
    if (not re.fullmatch(r"[A-Za-z0-9.-]{1,63}", host) or "." not in host
            or not re.fullmatch(r"[A-Za-z0-9.-]{1,63}", network) or not 0 < port < 65536):
        raise ValueError("Invalid server name, network or port")

    etc, conf = ircd / "etc", anope / "conf"
    main = etc / "ircd.conf"
    existing = main.read_bytes()
    if b"anope_sid" in existing or b"anope.conf" in existing:
        raise ValueError("An Anope link is already configured")
    if re.search(rb'\bsid\s*=\s*"' + sid.encode() + rb'"', existing, re.I):
        raise ValueError("Choose an Anope SID different from the IRC server SID")
    if not re.search(rb'\bsid\s*=\s*"[0-9][a-zA-Z0-9]{2}"', existing):
        raise ValueError("Set serverinfo::sid before enabling services")
    if (anope / "data/anope.db").exists():
        raise ValueError("Use a fresh Anope installation, an existing database was found")

    files = {}
    for service in ("nickserv", "chanserv", "botserv"):
        template = (conf / (service + ".example.conf")).read_text(encoding="utf-8")
        if service == "nickserv":
            if "forceemail = yes" not in template:
                raise ValueError("Expected the Anope 2.0.21 configuration examples")
            template = template.replace("forceemail = yes", "forceemail = no")
            # Mail is off in the profile. Leave reset-by-email available as an opt-in.
            template = re.sub(r'^(module \{ name = "ns_resetpass" \}|command \{ service = '
                              r'"NickServ"; name = "RESETPASS";[^}]+\})$', r'#\1',
                              template, flags=re.M)
            # The charybdis protocol does not support SVSJOIN.
            template = re.sub(r'module\s*\{\s*name = "ns_ajoin".*?\n\}\s*'
                              r'command \{ service = "NickServ"; name = "AJOIN";[^}]+\}',
                              "", template, flags=re.S)
        if service == "chanserv":
            template = template.replace("cs_secure securefounder signkick\"",
                                        "cs_secure securefounder signkick secureops\"")
        if service == "botserv":
            template = template.replace('botmodes = "ao"', 'botmodes = "o"')
        files[conf / (service + ".conf")] = template

    secret = "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(20))
    profile = (ROOT / "services/services.conf.in").read_text(encoding="utf-8")
    for key, value in {
        "HOST": host, "SID": sid, "PORT": str(port), "SECRET": secret, "NETWORK": network,
        "SSL": "yes" if tls else "no",
        "SSL_MODULE": 'module { name = "m_ssl_openssl"; }' if tls else "",
    }.items():
        profile = profile.replace("@" + key + "@", value)
    files[conf / "services.conf"] = profile
    files[etc / "anope.conf"] = f'''/* Private, incoming loopback connection only. */
connect "{host}" {{
    host = "127.0.0.1";
    anope_sid = "{sid}";
    accept_password = "{secret}";
    send_password = "{secret}";
    autoconn = no;
}};
resv {{
    reason = "Channel service bot";
    nick = "ShadowBot";
}};
'''
    for path in files:
        if path.exists():
            raise FileExistsError(f"Refusing to replace {path}")
    for path in (anope / "logs", anope / "data", anope / "data/backups", anope / "data/runtime"):
        path.mkdir(mode=0o700, parents=True, exist_ok=True)
    created = []
    try:
        for path, data in files.items():
            fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            created.append(path)
            with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as out:
                out.write(data)
        with main.open("ab") as out:
            out.write(b'\n.include "etc/anope.conf"\n')
    except OSError:
        for path in created:
            path.unlink()
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ircd", type=Path, help="ShadowIRCd installation directory")
    parser.add_argument("anope", type=Path, help="fresh Anope installation directory")
    parser.add_argument("--port", type=int, default=6667)
    parser.add_argument("--tls", action="store_true", help="use sslport and Anope m_ssl_openssl")
    parser.add_argument("--host", default="services.local.test")
    parser.add_argument("--sid", default="00A")
    parser.add_argument("--network", default="ShadowLocal")
    setup(**vars(parser.parse_args()))
    print("Profile created. Check ircd -conftest and start ShadowIRCd before Anope.")
