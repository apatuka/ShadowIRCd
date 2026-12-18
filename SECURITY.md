# Seguridad

Este port recupera un servidor IRC de 2005. Las pruebas automatizadas cubren funciones concretas de IRC, TLS, autenticación y expresiones regulares. El resto del código histórico no ha pasado una auditoría completa.

## Informar un problema

Usá el [formulario privado de seguridad de GitHub](https://github.com/apatuka/ShadowIRCd/security/advisories/new). Incluí el identificador del commit, sistema operativo, versión del compilador y el comportamiento observado. Omití contraseñas, claves privadas, información de usuarios y configuraciones de producción. Evitá publicar los detalles de un problema de seguridad en un issue abierto.

## Antes de desplegar

- Compilá con CMake. El árbol conserva fuentes y guías antiguas, incluida la copia histórica de PCRE 5.5. El port usa PCRE2, OpenSSL 3 y libsodium.
- La [plantilla](etc/local.conf) acepta conexiones locales sin cifrar y no define operadores. En este modo, mensajes y contraseñas viajan en claro. Para conexiones externas usá [TLS obligatorio](README.es.md#tls-obligatorio) y verificá el certificado desde el cliente.
- Ejecutá el proceso con una cuenta sin privilegios administrativos. Restringí los permisos de los binarios, archivos de configuración, registros y claves privadas. Revisá los permisos de nuevo después de copiar una instalación.
- Para operadores, usá el generador local `operhash`, una máscara de administración limitada y los permisos necesarios para cada función.
- En el port para Windows las dependencias de la compilación cruzada son estáticas. Revisá las versiones y los hashes en [el script de compilación](cmake/build-mingw-deps.sh) al actualizarlas y recompilá.

## Estado de las compilaciones

Una compilación anterior de Linux recibió una alerta heurística de antivirus pendiente de revisión independiente. Las pruebas funcionales no permiten determinar el motivo de esa alerta. Este repositorio distribuye el código fuente y los procedimientos de compilación.
