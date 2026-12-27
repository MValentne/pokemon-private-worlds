# ADR 002 — Protocolo de red y formato de paquetes

**Estado:** Aceptado · **Fecha:** 2026-12-23 (revisado 2026-12-26)

## Contexto

Los clientes deben descubrir mundos, entrar a salas con una versión exacta del juego, intercambiar presencia y chatear, sin que el servidor conozca estructuras internas de cada ROM hack.

## Decisión

- **WebSocket sobre TLS** para la conexión persistente; **JSON** en el MVP y **Protobuf** solo si el volumen de mensajes lo justifica.
- **HTTP/HTTPS** para catálogo y descarga de manifiestos y archivos distribuibles.
- Mensajes definidos en `protocol/messages/`, separando tráfico de control, presencia e interacciones.
- `PLAYER_STATE_UPDATE` conserva campos opcionales de presentación (`gender`, `avatar_mode`) además de mapa, posición y dirección. `avatar_mode` usa valores comunes (`walk`, `run`, `mach_bike`, `surf`, `field_move`, `fishing`); el cliente obtiene los sprites de su ROM local y el servidor solo reenvía JSON opaco. No se envían gráficos del juego por la red.
- El servidor reenvía `PLAYER_STATE_UPDATE` sin interpretarlo salvo por `player_name`, que rellena con el nombre de la sesión autenticada (sobrescribe lo que mande el cliente). El cliente lo dibuja sobre la cabeza del jugador.
- Cuentas persistentes: `REGISTER` recibe nombre, contraseña y confirmación; `LOGIN` recibe nombre y contraseña; `AUTHENTICATED` confirma la sesión. Las contraseñas se almacenan como PBKDF2-HMAC-SHA256 con salt aleatorio, nunca en texto plano. Salas y chat requieren autenticación.
- Abrir el WebSocket solo confirma transporte; la UI habilita funciones de cuenta/sala únicamente después de `AUTHENTICATED`. Un `ERROR` mientras `LOGIN`/`REGISTER` está pendiente cierra el transporte y cancela reconexiones automáticas. Un login incorrecto nunca crea sesión ni habilita acciones autenticadas.
- `CHAT_MESSAGE` con `scope: "room"` llega solo a la sala y no entra en el historial. `ROOM_JOINED` incluye `owner_name`; el dueño envía `MODERATE_PLAYER` (`kick`, `mute`, `unmute`) y la sala recibe `PLAYER_MODERATED`; el expulsado, `ROOM_KICKED`. Silencios y expulsiones viven en memoria: se pierden al reiniciar el servidor.
- Cable virtual (protocolo 2): `LINK_INVITE`, `LINK_INVITATION`, `LINK_RESPOND`, `LINK_OPENED`, `LINK_CLOSE` y `LINK_CLOSED` emparejan a dos jugadores de la misma sala; `LINK_DATA`, `LINK_PING` y `LINK_PONG` se reenvían al compañero sin interpretarlos. Los clientes con protocolo 1 siguen entrando, pero no pueden usar el cable. Cables e invitaciones (30 s) viven en memoria. El contenido de `LINK_DATA` lo definen los clientes: primero quien invitó envía `{delay}` (cuadros de retraso, 2 a 60, según la peor de 5 idas y vueltas) y después viajan los paquetes del juego `{kind, epoch, cycle, words}`.
- `LOGIN` y `REGISTER` envían `protocol`. El servidor puede rechazar versiones viejas (`MinProtocol`, hoy 0: admite todas). El aviso de versión nueva lo resuelve el cliente consultando el último release en GitHub.
- WSS es obligatorio fuera de loopback. Se permite WS en loopback para desarrollo local. Detrás de un proxy que termina TLS, el modo proxy (`PPW_TRUST_PROXY`) acepta lo que este declare como `https` ([guía de despliegue](../../infrastructure/deployment/README.md)).
- `ROOM_JOINED` incluye `players` (`player_id`, `name`) con quienes ya estaban en la sala, sin contar a quien entra. Después, `PLAYER_JOINED` y `PLAYER_LEFT` mantienen la lista; el cliente redacta con ellos los avisos del chat, que no se guardan en el historial.
- La cuenta que crea una sala queda como propietaria persistente. `EDIT_ROOM` permite cambiar nombre y cupo; `DELETE_ROOM` la elimina. El servidor valida propiedad y no permite reducir el cupo por debajo de jugadores presentes. `ROOM_UPDATED`, `ROOM_DELETED` y `ROOM_LIST_CHANGED` mantienen la vista actualizada. Los nombres de sala son únicos por servidor, comparados sin distinguir mayúsculas/minúsculas; al cargar registros viejos duplicados, se conservan las salas y se renombran con sufijos estables.
- **Manifiesto YAML versionado** por paquete con `package_id`, `package_version`, `sha256` de ROM base y ROM resultante, versión del adaptador y del core.
- **Sin actualizaciones silenciosas:** una sala fija su `package_version`; una nueva versión del juego crea un paquete nuevo.
- **ROM base aportada por el usuario**, parche aplicado localmente; el servidor no distribuye ROMs comerciales ni parcheadas.

## Alternativas consideradas

- TCP custom con Protobuf desde el inicio: más eficiente, pero dificulta despliegue web y depuración sin beneficio para un grupo reducido.
- HTTP polling: descartado por latencia en presencia.

## Consecuencias

- El servidor permanece agnóstico del juego: todos los detalles de memoria viven en `adapters/gba/gen3/` y `client/games/catalog.json`.
- La verificación SHA-256 impide mezclar versiones en una misma sala y detecta archivos corruptos.
