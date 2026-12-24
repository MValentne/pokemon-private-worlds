# Pokémon Private Worlds

![Icono de Pokémon Private Worlds](assets/icon.png)

> **Estado:** prototipo local funcional con dos clientes; faltan guardados de juego completos, validación remota y empaquetado
> **Primer juego objetivo:** Pokémon Unbound (GBA, Generación III)

Plataforma propia, multiplataforma y autogestionada para jugar ROM hacks de Pokémon de tercera generación en **mundos compartidos**: cada participante conserva su partida, equipo, inventario y progreso individual, pero puede encontrarse con otros jugadores dentro de los mapas del juego.

No busca replicar PokeMMO ni ser compatible con su cliente. Tampoco distribuye ROMs comerciales ni material protegido.

## Cómo funciona

- **Servicio central permanente:** catálogo de mundos, salas públicas, presencia y chat global.
- **Cliente de escritorio:** integra el emulador, el menú inicial, la verificación de archivos y la conexión al servicio. El usuario no configura manualmente emuladores ni versiones.
- **Mundo compartido, partidas individuales:** la posición y el movimiento se sincronizan; el progreso, los NPC y los eventos son propios de cada jugador.
- **Cuentas:** crea una cuenta con nombre y contraseña confirmada, o inicia sesión; el servidor conserva un hash de contraseña con salt y requiere TLS para conexiones externas.
- **Salas propias:** la pestaña **Configuración** muestra las salas de la cuenta; su creador puede renombrarlas, cambiar el cupo o eliminarlas. Los nombres son únicos por servidor, sin distinguir mayúsculas. Otros jugadores pueden entrar, pero no administrarlas.
- **Paquetes versionados:** cada sala exige un hash SHA-256 exacto. El cliente comprueba localmente la ROM resultante antes de entrar; la aplicación del parche a la ROM base aún no está integrada en la UI.

## Stack elegido (Opción A)

| Componente | Elección |
|---|---|
| Cliente | C++ + Qt 6 + núcleo **libmgba** (MPL-2.0), Windows / Linux / macOS x86-64 |
| Servidor | Go + WebSocket sobre TLS + SQLite |
| Protocolo | WebSocket + JSON en el MVP; Protobuf si hace falta optimizar |
| Paquetes | Manifiestos YAML con SHA-256; parches y recursos distribuibles en repositorio externo |
| Hosting | Servidor Go desplegable en VM; falta validar la imagen Docker en un entorno con daemon |

El servidor **no ejecuta el juego**: la emulación ocurre localmente en cada cliente. El servidor no conoce direcciones de memoria; eso vive en los adaptadores.

## Estructura del repositorio

```text
pokemon-private-worlds/
├── assets/                     # Icono del proyecto
├── client/                     # Aplicación Qt 6 + libmgba
│   ├── application/  emulator/  networking/
│   ├── rendering/    package-manager/  ui/
├── server/                     # Servicio central en Go
│   ├── api/  directory/  rooms/  players/
│   ├── chat/  synchronization/  persistence/
├── adapters/gba/pokemon-unbound/# Adaptador de memoria del primer juego
├── packages/                   # manifiestos/ y patches/ (sin ROMs)
├── protocol/                   # messages/ y schemas/
├── infrastructure/             # docker/ y deployment/
├── docs/
│   ├── spec/                   # Informe técnico original
│   ├── superpowers/            # Diseño aprobado y plan de implementación
│   ├── architecture/           # ADR
│   └── reverse-engineering/    # Fichas de investigación por juego
└── tests/
```

## Documentación

- [Informe técnico y de viabilidad (v0.2)](docs/spec/Pokemon%20Private%20Worlds.md)
- [Diseño aprobado](docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md)
- [Plan de implementación del MVP (Unbound)](docs/superpowers/plans/2026-12-23-mvp-unbound-implementation.md)
- [Ficha de ingeniería inversa: Unbound](docs/reverse-engineering/unbound.md)
- [ADR 001 — Stack y emulador](docs/architecture/001-stack-y-emulador.md)
- [ADR 002 — Protocolo y paquetes](docs/architecture/002-protocolo-y-paquetes.md)
- [ADR 003 — Hosting](docs/architecture/003-hosting.md)
- [Avisos legales y licencias](NOTICE.md)
- [Prueba manual local del MVP](docs/testing/manual-smoke-test.md)

## Hoja de ruta

| Fase | Objetivo | Estado |
|---|---|---|
| 0 | Investigación: mGBA, Unbound, direcciones de memoria, licencias, hosting | Hecha; dirección y movimiento del avatar requieren más evidencia |
| 1 | Cliente Qt 6 + libmgba ejecutando GBA | Integrado, compilado y con tests en verde |
| 2 | Servicio central: WebSocket, catálogo y salas | Implementado; cliente reintenta conexión; dos clientes locales probados |
| 3 | Chat global | Implementado en servidor y cliente |
| 4 | Manifiestos y SHA-256 | Verificación de ROM resultante y soporte IPS/UPS1 en Go implementados; aplicación de parches en UI pendiente |
| 5 | Presencia: adaptador Unbound y marcadores remotos | Dos clientes locales se ven; usuario confirmó facing adecuado; avatar pixelado propio provisional |
| 6 | Guardados individuales | Save `.sav` por perfil integrado con mGBA y validación básica de archivo; falta correr `ctest` y confirmar manualmente guardar, cerrar y reabrir |
| 7 | Compatibilidad ampliada a otros ROM hacks | Pendiente, posterior al MVP |

Criterio de éxito del MVP: dos personas en redes distintas se conectan al servicio público, crean/entran a una sala de Unbound con el mismo hash, chatean y se ven moverse en el mismo mapa, cada una con su propia partida. El flujo de salas, chat y presencia ya se probó con dos clientes locales. Faltan la validación remota, un ciclo de guardado individual del juego completo y el flujo guiado para preparar el paquete desde los archivos que aporta el usuario.

## Legal

Este proyecto **no está afiliado a Nintendo, Game Freak ni The Pokémon Company**. No incluye ROMs, parches de juegos comerciales ni assets protegidos. El código propio se publica bajo [MIT](LICENSE); los componentes de terceros y el icono se detallan en [NOTICE.md](NOTICE.md). Ver §15 del informe antes de incorporar código o archivos externos.
