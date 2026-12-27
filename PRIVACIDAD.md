# Política de privacidad

*English: [PRIVACY.md](PRIVACY.md). Última actualización: 23 de diciembre de 2026.*

**Tonalli no tiene cuentas, anuncios, estadísticas ni rastreo. El proyecto no tiene ningún servidor que reciba tus
datos, y no podemos ver lo que lees, escribes o guardas.**

## Lo que se queda en tu dispositivo

Tus notas, archivos, historial de lectura, marcadores, listas de música, chats, ajustes y los libros y mapas
descargados se guardan solo en tu dispositivo. Las notas se cifran con tu frase de contraseña. Los chats de radio y de
servidor guardados también van cifrados, pero su clave está en el mismo dispositivo. Tonalli no cifra las conversaciones
guardadas con la IA local ni tus demás archivos; dependen del bloqueo y el cifrado del propio dispositivo.

## Cuándo usa internet Tonalli

Solo cuando tú lo pides:

| Tú haces esto | Tonalli se conecta a |
| --- | --- |
| Descargar un libro del catálogo | El servidor de Kiwix `ftp.nluug.nl`. Si falla: `download.kiwix.org` y los servidores que elija, `mirror.accum.se`, `ftp.fau.de`, `mirrors.dotsrc.org`, `dumps.wikimedia.org`, `ftpmirror.your.org` |
| Descargar un modelo de IA | `huggingface.co` y sus servidores de descarga. Si falla: `modelscope.cn`, `modelers.cn` y `hub.opencsg.com` (en China) y sus servidores de descarga, `hf.huggingbay.xyz`, `hf-mirror.com` |
| Descargar el mapa de un país | `build-metadata.protomaps.dev` y `build.protomaps.com`. Si fallan: `data.source.coop` |
| Activar **Buscar actualizaciones** (desactivado al principio) | GitHub, en la dirección que escribiste |
| Conectarte a un servidor de chat | La dirección que escribiste |

Como cualquier sitio web, esos servicios pueden ver tu dirección de internet y lo que descargas, y tienen sus propias
políticas de privacidad. Tonalli no les envía tu nombre, notas, archivos ni búsquedas.

La IA local opcional funciona en tu dispositivo. Tus preguntas no se envían a ningún sitio.

## Compartir con dispositivos cercanos

La función está apagada hasta que la activas. Mientras está activa, los dispositivos de la misma red que escriban
tu código pueden leer los libros, mapas y archivos que compartes y usar el chat de la sala. Las notas, los ajustes y las
copias de seguridad nunca se comparten.

**El modo TV es distinto:** mientras está activo, cualquiera en la misma red puede abrir las fotos, la música y los
videos que elegiste, sin código. Los mensajes de radio viajan por el aire y por radios de otras personas. Los mensajes
enviados por un servidor de chat pueden quedar guardados por quien lo administra.

**Mensajeros ESP32:** si permites que una placa conectada pregunte a la IA y busque en los libros, quien la tenga podrá
hacerlo mientras esté conectada. La página para navegadores de la placa no está cifrada; quien vigile esa red podría leerla.

## Permisos

- **Ubicación:** mostrar tu posición en un mapa y encontrar la red Wi-Fi para compartir. Tu posición se usa en el
  dispositivo. Tonalli solo la envía si pulsas *Enviar mi ubicación* en el chat con un mensajero ESP32: llega a esa placa
  y a su grupo, y queda guardada en ese chat.
- **Dispositivos cercanos, Bluetooth y Wi-Fi:** compartir con dispositivos cercanos y conectar una radio.
- **Notificaciones:** avance de descargas, de compartir y de reproducción.
- **Instalar aplicaciones (Android):** solo para las actualizaciones que decidas instalar.

## Copias de seguridad

Solo se crean cuando tú lo pides y van solo a donde las guardes. Las notas siguen cifradas dentro; los demás archivos no.

## Eliminar tus datos

Elimina cosas dentro de la aplicación, o desinstálala para borrar todo. Desinstalar no se puede deshacer, así que haz
antes una copia de seguridad.

## Preguntas

Abre un [reporte](https://github.com/siskomx/tonalli-oss/issues) sin incluir información privada. Para problemas de
seguridad, sigue [SECURITY.md](SECURITY.md).
