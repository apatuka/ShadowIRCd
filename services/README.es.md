# Servicios IRC en ShadowIRCd

[English](README.md) · **Español** · [README del servidor](../README.es.md)

Este perfil conecta [Anope 2.0.21](https://github.com/anope/anope/releases/tag/2.0.21) a un servidor ShadowIRCd en el mismo equipo. NickServ administra cuentas y protege nicks, ChanServ registra canales y controla accesos, y BotServ permite asignar bots a canales registrados. El perfil incluye **ShadowBot**.

## Instalación

1. Compilá e instalá ShadowIRCd con CMake. Detené el servidor antes de reemplazar su ejecutable. El identificador del servidor (por defecto `1AA`) debe ser distinto al de Anope (por defecto `00A`).
2. Instalá Anope 2.0.21 en una carpeta **nueva** llamada `anope` dentro de la instalación del servidor. En Windows usá el [instalador oficial](https://github.com/anope/anope/releases/tag/2.0.21). En Linux seguí las [instrucciones de compilación](https://github.com/anope/anope/blob/2.0.21/docs/INSTALL) y elegí el destino al configurar. Conservá los ejemplos de configuración. El perfil usa los módulos `charybdis`, `db_flatfile` y `enc_bcrypt`.
3. Desde la raíz del repositorio, ejecutá el comando de tu plataforma con Python 3.8 o posterior. Limitá el acceso de escritura a la cuenta del servicio y a los administradores.

```powershell
python tools/setup_anope.py dist/windows-x64 dist/windows-x64/anope
```

```sh
python3 tools/setup_anope.py dist/linux-x64 dist/linux-x64/anope
```

Si usás `sslport = 6697;`, agregá `--tls --port 6697`. Al compilar Anope desde el código fuente, habilitá el módulo `m_ssl_openssl` para usar TLS. El puerto de IRC debe aceptar conexiones desde `127.0.0.1`. Reservá el modo sin cifrado para conexiones locales. También podés pasar `--host services.local.test`, `--sid 00A` y `--network ShadowLocal`.

El asistente añade una directiva de inclusión al final de `etc/ircd.conf`, conserva los operadores, genera una clave aleatoria de enlace y adapta los ejemplos de los tres servicios. Si ya hay un perfil, se detiene para evitar sobrescribirlo. Protegé `etc/anope.conf`, `anope/conf/services.conf`, los registros y las copias de la base. Mantenelos fuera de Git y evitá la depuración de protocolo con credenciales reales.

## Arranque y comprobación

- **Windows** — Desde la carpeta de instalación ejecutá `.\bin\ircd.exe -conftest` y luego `Iniciar.cmd`. Con la estructura indicada, el lanzador inicia ambos procesos. Dejá la consola abierta y usá Ctrl+C para detenerlos. Si elegiste otra carpeta para Anope, iniciá cada programa por separado.
- **Linux** — Como usuario sin privilegios, ejecutá `./bin/ircd -conftest` y `./bin/ircd -foreground`. En otra terminal, desde la misma carpeta, ejecutá `./anope/bin/services --nofork`.
- Esperá a que se sincronicen. El límite inicial de conexiones desde una misma IP puede requerir una espera de 10 segundos. Revisá `logs/ircd.log` y `anope/logs/`. En mIRC probá `/ison NickServ ChanServ BotServ ShadowBot`.
- Reiniciá Anope tras editar sus opciones. Si cambiás el enlace, reiniciá ambos procesos. Para desactivar la integración, detené ambos, eliminá la línea de inclusión generada en `etc/ircd.conf` y mové `etc/anope.conf` fuera de la instalación. Conservá la base para poder recuperarla.

## Primeros comandos

Usá una contraseña nueva para NickServ. Reemplazá los valores de ejemplo y entrá a un canal **nuevo** en el que tengas permisos de operador. Si tu cliente intercepta los atajos, usá `/msg NickServ`, `/msg ChanServ`, `/msg BotServ` o `/quote NS` según corresponda.

```irc
/msg NickServ REGISTER <contraseña-de-la-cuenta>
/join #lobby
/msg ChanServ REGISTER #lobby Sala de encuentro
/msg BotServ BOTLIST
/msg BotServ ASSIGN #lobby ShadowBot
/msg BotServ SAY #lobby ¡Bienvenidos!
```

Al reconectarte usá `/msg NickServ IDENTIFY <contraseña-de-la-cuenta>`. Para consultar la ayuda probá `/NS HELP SET KILL`, `/CS HELP ACCESS` y `/BS HELP`. La identificación activa el modo de usuario `+e`. Las cuentas de NickServ son independientes de la O:Line. El perfil deja sin configurar el administrador de servicios, el envío de correo y la recuperación por email.

## Opciones de configuración

| Archivo dentro de la instalación | Opciones |
| --- | --- |
| `etc/anope.conf` | Enlace local, identificador, clave compartida y reserva del nick ShadowBot. |
| `anope/conf/services.conf` | Puerto y TLS del enlace, identidad del bot, reintentos, política de contraseñas, costo de bcrypt y almacenamiento. Mantené los datos del enlace sincronizados en ambos lados. |
| `anope/conf/nickserv.conf` | `defaults` incluye `killprotect`. Podés cambiar `kill` (60s), `killquick` (20s), `guestnickprefix` (Guest), `releasetimeout` (1m), `regdelay`, `expire` (21d), `passlen` y `forceemail`. |
| `anope/conf/chanserv.conf` | `defaults` incluye `secureops` para canales nuevos. Ajustá `maxregistered`, `accessmax`, `expire` (90d), `mlock` (+nt) y los niveles de acceso. |
| `anope/conf/botserv.conf` | `minusers` (1), `botmodes` (o), prefijos de comandos en el canal y opciones de moderación. |

Para dar dos minutos de margen, cambiá a `kill = 120s` dentro del módulo `nickserv`. Para que cada usuario elija si quiere proteger su nick, quitá `killprotect` de `defaults`. Los valores predeterminados se aplican a registros nuevos. Los usuarios existentes pueden usar `/NS SET KILL ON`, `QUICK` u `OFF`. Si Anope se desconecta, los nombres de los tres servicios quedan reservados, pero la protección de nicks y la gestión de accesos quedan inactivas.

Para habilitar las traducciones al español, activá las opciones `languages` y `defaultlanguage` de `services.conf`. En Linux instalá la configuración regional `es_ES.UTF-8`. Si el ejecutable de Windows no reconoce el idioma, iniciá el lanzador desde PowerShell con `$env:LANGUAGE = "es_ES"` en esa sesión. El módulo `ns_resetpass` y su comando se dejan comentados mientras el correo está desactivado.

Guardá una copia de `anope/data/anope.db` y de la configuración tras una parada ordenada. El intervalo de guardado inicial es de un minuto. Este perfil cubre los tres servicios en un equipo. Otros protocolos, modos específicos de otros servidores, OperServ, SASL y redes con múltiples servidores quedan fuera del alcance probado.

## Pruebas

Ejecutá `python tests/anope.py <ejecutable-ircd> <carpeta-anope>`. Para probar con TLS, indicá la ruta del ejecutable de OpenSSL como tercer argumento. CMake también admite `-DSHADOW_ANOPE_ROOT=<carpeta-anope>` para CTest. Las pruebas usan instalaciones temporales y puertos locales libres, y verifican registros, permisos, mensajes del bot, reconexión de servicios, persistencia y protección de nicks.
