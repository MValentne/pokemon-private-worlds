# Pokémon Private Worlds — Diseño aprobado

**Fecha:** 2026-12-23 · **Versión:** 1.1 · **Estado:** Aprobado por el dueño del proyecto
**Especificación base:** `docs/spec/Pokemon Private Worlds.md` (informe v0.2)

## Intento y motivo

Construir una plataforma propia para que un grupo reducido de personas juegue ROM hacks de Pokémon de Generación III en un **mundo compartido**, conservando cada una su partida individual. Se busca una experiencia propia, sin depender de PokeMMO ni de servidores de terceros, con cliente de escritorio que automatice la obtención y validación de archivos.

## Objetivos

- Cliente multiplataforma (Windows, Linux, macOS) que integre emulación, menú, paquetes y red.
- Servicio central permanente con catálogo de mundos, salas públicas, presencia y chat global.
- Un primer juego funcional de punta a punta: **Pokémon Unbound**.
- Verificación SHA-256 exacta por sala; sin distribución de ROMs comerciales ni parcheadas.
- Guardados individuales con copias de seguridad.

## No objetivos / anti-objetivos

- No replicar PokeMMO ni ser compatible con su cliente o servidor.
- No distribuir ROMs ni assets protegidos desde el servicio.
- No implementar en el MVP: lista de amigos, invitaciones, salas privadas, chat por sala, intercambios ni combates.
- No modificar ROMs en el MVP (estrategia externa: leer memoria del emulador y dibujar capa de sprites remotos).

## Restricciones

- Generación III / GBA; primer objetivo Unbound; arquitectura modular con adaptadores por juego.
- El servidor no conoce direcciones de memoria ni ejecuta el juego.
- Salas públicas sin contraseña; cuenta con nombre y contraseña; rate limiting y moderación básica.
- Todo archivo de juego se identifica por SHA-256; la ROM base la aporta el usuario desde su copia legítima.
- Separación legal entre código propio, open source y archivos del juego; aviso de no afiliación.

## Enfoques considerados

| Opción | Descripción | Trade-off | Decisión |
|---|---|---|---|
| **A** | Cliente C++/Qt 6 + libmgba embebido; servidor Go + WebSocket + SQLite | Fiel al informe, control total sobre UI y capa de render; build multiplataforma de Qt+mGBA es la parte más pesada | **Elegida** |
| **B** | Cloudflare Workers + Durable Objects como servicio central | Casi sin mantenimiento, pero reescribe el backend y complica sesiones de cable link futuras | Descartada para el MVP; se reevalúa en Fase 2 |
| **C** | Spike sobre un wrapper existente tipo `AdishAZ/Unbound` | Validaría presencia rápido, pero con licencia no declarada y menos control del cliente | Descartada; solo referencia de arquitectura |

**Por qué A:** el riesgo principal del proyecto está en el cliente (integración del núcleo, lectura de memoria y render de otros jugadores), no en el servidor. Elegir A mantiene el backend simple y portable (Go + SQLite, desplegable en cualquier VM) y deja la puerta abierta a migrar el servicio a Cloudflare más adelante sin reescribir el cliente.

## Decisiones tomadas

1. **Lenguaje/UI del cliente:** C++ + Qt 6, con libmgba (MPL-2.0) compilado como biblioteca estática/dinámica integrada. Primera arquitectura objetivo: x86-64.
2. **Emulación:** núcleo mGBA vía API C (`mCore`: `loadROM`, `busRead8/16/32`, save states), sin parchear la ROM en el MVP.
3. **Servidor:** Go, WebSocket sobre TLS (JSON en el MVP), SQLite para catálogo, salas e historial reciente de chat. Un único proceso administra todos los mundos lógicos.
4. **Protocolo:** mensajes independientes del juego (§10 del informe), separando control, presencia e interacciones.
5. **Paquetes:** manifiesto YAML por versión de juego con `sha256` de ROM base y ROM resultante, versión de adaptador y versión de emulador. El cliente aplica parches localmente.
6. **Primer juego:** Pokémon Unbound. Su hash exacto y las direcciones de memoria se determinan en Fase 0/5 y se documentan en `docs/reverse-engineering/unbound.md`; ningún valor se inventa de antemano.
7. **Hosting:** evaluar Oracle Cloud Always Free (VM Debian + Go) como primera opción y Cloudflare Workers + Durable Objects como alternativa tras el prototipo. Despliegue reproducible; no asumir disponibilidad garantizada de free tiers. **Decidido el 2026-12-27:** Render + Neon, ambos gratis ([ADR 003](../../architecture/003-hosting.md)).
8. **Repositorio:** público, código bajo MIT, icono y componentes de terceros detallados en `NOTICE.md`. Estructura del §16 del informe.

## Queda para el constructor

- Fase 0: obtener hash SHA-256 de la ROM objetivo, confirmar versión/base de Unbound, mapear direcciones de memoria (mapa, X, Y, dirección, estado de movimiento) con mGBA Debugger, y auditar licencias.
- Definir el formato concreto de los mensajes JSON y el esquema del manifiesto (ver plan).
- Elegir proveedor de hosting tras prototipo de conexión y chat.
- Confirmar con el autor del icono los términos de publicación y redimensionar a formatos de app cuando se necesiten.
- Decisiones futuras (fuera del MVP): Protobuf, chat por sala, intercambios/combates vía cable link emulado, soporte ARM64.

## Revisión de alcance — 2026-12-24

El dueño del proyecto aprobó añadir cuentas antes de la siguiente prueba manual. El cliente permite crear una cuenta con nombre, contraseña y confirmación, o iniciar sesión con nombre y contraseña. El servidor guarda únicamente un hash PBKDF2-HMAC-SHA256 con salt aleatorio, exige WSS a clientes externos y limita las operaciones de salas y chat a sesiones autenticadas. `ws://` queda disponible para pruebas desde loopback. El protocolo usa `REGISTER`, `LOGIN` y `AUTHENTICATED`.

Cada cuenta es propietaria de las salas que crea. La pantalla **Mis salas** (antes pestaña Configuración) muestra sus salas y permite cambiar nombre/cupo o eliminarlas; el servidor comprueba la propiedad. Los nombres son únicos por servidor, sin distinguir mayúsculas/minúsculas. Al cargar un catálogo legado con duplicados, el primer nombre se conserva y los siguientes reciben sufijos numéricos deterministas, sin perder salas. La eliminación avisa a los participantes y los saca de la sala. Las salas legadas sin propietario conservan el acceso público, pero no se pueden administrar desde una cuenta.
