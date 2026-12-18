<p align="center">
  <img src="assets/shadowircd.png" alt="Monograma sd de ShadowIRCd" width="128" height="128">
</p>

<h1 align="center">ShadowIRCd 4.0-1 para Windows y Linux</h1>

<p align="center">
  <a href="README.md">English</a> · <strong>Español</strong>
</p>

<p align="center">
  <a href="https://github.com/apatuka/ShadowIRCd/actions/workflows/ci.yml"><img src="https://github.com/apatuka/ShadowIRCd/actions/workflows/ci.yml/badge.svg" alt="Compilación y pruebas"></a>
</p>

Port comunitario del servidor IRC **ShadowIRCd 4.0-1**, publicado en 2005. El proyecto recupera el código original en C para Linux y Windows x64. Permite elegir entre IRC sin cifrado y TLS obligatorio para clientes y usa Argon2id para las credenciales de operador.

[Compilar en Linux](#compilar-en-linux) · [Compilar en Windows](#compilar-en-windows-con-mingw-w64) · [Configurar TLS](#tls-obligatorio) · [Servicios IRC](#servicios-irc-con-anope) · [Seguridad](SECURITY.md) · [Origen y licencias](#origen-y-licencias)

## Primeros pasos

1. Cloná el repositorio con `git clone https://github.com/apatuka/ShadowIRCd.git` y entrá en `ShadowIRCd`.
2. Compilá e instalá con CMake siguiendo las instrucciones de tu sistema. Las guías de Autotools pertenecen a la versión histórica.
3. Desde la carpeta instalada, iniciá `Iniciar.cmd` en Windows o `./bin/ircd -foreground` en Linux.
4. Conectá tu cliente IRC a `127.0.0.1` por el puerto `6667`. Revisá las [recomendaciones de seguridad](SECURITY.md) antes de permitir conexiones externas.

El port CMake usa IPv4, PCRE2 de 8 bits, OpenSSL 3 y libsodium. Enlaza los módulos estándar en el ejecutable. La copia histórica de PCRE 5.5 queda fuera de la compilación. La plantilla [etc/local.conf](etc/local.conf) escucha en **127.0.0.1:6667** y no define operadores. CMake conserva la configuración de cada instalación al reinstalar.

## Elegir el modo de conexión

Editá **solo el bloque `listen`** de `etc/ircd.conf` en el directorio de la instalación. En Windows la ruta habitual es `dist/windows-x64/etc/ircd.conf`. Dejá el bloque `operator` intacto. Cambiar el modo de conexión requiere reiniciar el proceso.

### IRC sin cifrado

```conf
listen {
    ip = "127.0.0.1";
    port = 6667;
};
```

Los mensajes y la contraseña de `OPER` viajan en claro. Usá este modo en la interfaz local.

### TLS obligatorio

```conf
listen {
    ip = "127.0.0.1";
    sslport = 6697;
    tls_certificate = "etc/server.crt";
    tls_key = "etc/server.key";
};
```

- El cliente inicia TLS directamente al conectar. Se admiten TLS 1.2 y 1.3. El nombre histórico `sslport` se conserva por compatibilidad.
- Colocá la cadena de certificados PEM en `etc/server.crt` y la clave privada PEM correspondiente, sin frase de paso, en `etc/server.key`. Esas son las rutas predeterminadas relativas a la instalación. Protegé la clave con permisos de archivo y dejala fuera del control de versiones.
- Usá un certificado vigente, emitido para el nombre o IP de conexión y de confianza para el cliente. El servidor comprueba que puede cargar el par de archivos. El cliente verifica la identidad. Los certificados de las pruebas son efímeros.
- Todos los puertos deben usar el mismo modo. Si hay varios bloques con `sslport`, comparten un solo par de archivos. Especificá las rutas una sola vez. El arranque falla si se mezclan `port` y `sslport`, si faltan los archivos necesarios o si la clave no coincide.
- `REHASH` permite recargar certificados del mismo modo. Si la recarga del transporte se rechaza, los puertos anteriores siguen activos. Para pasar de IRC a TLS, validá la configuración, reiniciá y comprobá el puerto activo. La protección cubre conexiones entrantes de clientes. Este port no implementa TLS para enlaces salientes entre servidores ni STARTTLS.

### Validar y arrancar

Desde la raíz de la instalación en Windows, podés validar el archivo incluso con el proceso en marcha.

```powershell
.\bin\ircd.exe -conftest -pidfile etc/ircd-check.pid
```

Con el servidor detenido, ejecutá `Iniciar.cmd` o `.\bin\ircd.exe -foreground`. En Linux, usá `./bin/ircd -conftest -pidfile etc/ircd-check.pid` y después `./bin/ircd -foreground` con una cuenta sin privilegios. El proceso rechaza ejecutarse como root. La validación no reserva el puerto. Comprobá también el arranque y el registro `logs/ircd.log`.

## Servicios IRC con Anope

El perfil opcional de [Anope 2.0.21](https://github.com/anope/anope/releases/tag/2.0.21) incorpora **NickServ**, **ChanServ** y **BotServ**. Anope corre como segundo proceso en el mismo equipo y se enlaza por el puerto IRC existente. El servidor sigue funcionando por separado si no configurás el enlace.

[Instalación y configuración en español](services/README.es.md) · [Plantilla de Anope](services/services.conf.in)

Usá `/msg NickServ HELP`, `/msg ChanServ HELP` o `/msg BotServ HELP`. También están disponibles `/NS`, `/CS` y `/BS`. La configuración inicial permite 60 segundos para identificar un nick registrado y después lo cambia por uno de invitado. Podés ajustar esta política en `anope/conf/nickserv.conf`.

## Operadores

`operator` requiere `encrypted = yes;` y un hash Argon2id de libsodium. Al actualizar otra instalación, generá un hash por cada contraseña antes de arrancar. Las entradas antiguas con texto claro o MD5-crypt se rechazan. Para generar el hash sin mostrar la clave, ejecutá este código con Python desde la instalación.

```python
import getpass, os, subprocess
helper = "bin/operhash.exe" if os.name == "nt" else "./bin/operhash"
secret = getpass.getpass("Contraseña del operador ")
print(subprocess.check_output([helper], input=secret + "\n", text=True).strip())
```

Copiá el resultado completo en `password` entre comillas. Conservá la máscara del operador limitada a las direcciones de administración. `flags = all;` concede todos los permisos de IRC reconocidos por esta versión. El comando `MKPASSWD` queda reservado a operadores y solo devuelve el hash. Para evitar enviar secretos por IRC, preferí el generador local.

Limitá la escritura en `bin` y `etc` a las cuentas de mantenimiento y del sistema. En Linux, usá permisos privados para la configuración y la clave. En Windows, revisá también los permisos heredados de los directorios superiores. Consultá la [guía de seguridad](SECURITY.md) para conocer las limitaciones del port.

## Compilar en Linux

En Debian 12 instalá `build-essential cmake ninja-build libcrypt-dev libpcre2-dev libssl-dev libsodium-dev openssl python3`. Desde la raíz del código, con un usuario normal, ejecutá lo siguiente.

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --parallel
ctest --test-dir build-linux --output-on-failure
cmake --install build-linux --prefix "$PWD/dist/linux-x64"
```

## Compilar en Windows con MinGW-w64

En la consola UCRT64 de MSYS2 instalá las dependencias y compilá en un directorio nuevo. Detené el proceso antes de reemplazar el ejecutable en uso.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pcre2,openssl,libsodium,python}
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
ctest --test-dir build-win --output-on-failure
cmake --install build-win --prefix dist/windows-x64
```

El ejecutable `ircd.exe` incluye el [icono de ShadowIRCd](assets/shadowircd.ico) en diez tamaños de 16 a 256 píxeles. Para cambiarlo, reemplazá [el PNG cuadrado](assets/shadowircd.png), ejecutá `.\tools\New-ShadowIcon.ps1` desde PowerShell en Windows y recompilá. La compilación normal y la cruzada usan el archivo ICO incluido en el repositorio.

## Compilación cruzada con Docker

El entorno probado usa Debian 12, GCC y MinGW-w64. [cmake/build-mingw-deps.sh](cmake/build-mingw-deps.sh) descarga y comprueba por SHA-256 las fuentes de OpenSSL, PCRE2 y libsodium para Windows. Para usar el almacén de confianza de Windows en la descarga, ejecutá primero `.\cmake\Cache-Dependencies.ps1` en PowerShell. Docker reutilizará los archivos de `cmake/deps`.

```sh
docker build -f cmake/Dockerfile -t shadowircd-build:secure .
```

[cmake/build-both.sh](cmake/build-both.sh) compila las dos plataformas y ejecuta las pruebas nativas de Linux dentro de la imagen. Espera el código montado en `/src` para lectura y una carpeta de salida escribible en `/out`. Usá un usuario sin privilegios. Para compilar solo Windows dentro de esa imagen, usá `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake` con CMake.

## Pruebas

CTest registra `irc-local` con Python 3.8 o posterior y `irc-security` si también encuentra la herramienta `openssl`. Para probar los ejecutables de Windows en el propio Windows, ejecutá desde el código fuente con Python y OpenSSL disponibles.

```powershell
python tests/smoke.py dist/windows-x64/bin/ircd.exe
python tests/security.py dist/windows-x64/bin/ircd.exe
```

El segundo script admite la ruta de `openssl.exe` como argumento adicional. Cada prueba crea una instalación temporal en un puerto local libre. Se comprueban el registro, la mensajería entre dos clientes, la política TLS, la autenticación, una consulta con PCRE2 y la recarga de configuración.

## Origen y licencias

El [primer commit](https://github.com/apatuka/ShadowIRCd/commit/7cabd40ac10a9101319257ff205e2796449130e5) reproduce los archivos de la [distribución original de ShadowIRCd 4.0-1](https://sourceforge.net/projects/shadowircd.berlios/files/) del 30 de abril de 2005. El SHA-256 de `shadowircd-4.0-1.tar.gz` es `9f8d9f4bdf05cd1d00056e9c2ebc82815462edbad201d551b826aeea479da945`. Los commits posteriores contienen las adaptaciones para este port.

Se conservan los [créditos del equipo original](Shadow-team), la [Shadow Public License 1.0](LICENSE) y los avisos de licencia de cada archivo. Se incluye el [texto de la GNU GPL versión 2](LICENSES/GPL-2.0.txt) para los componentes que la mencionan. Las dependencias conservan sus propias licencias.
