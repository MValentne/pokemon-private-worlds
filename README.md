# Pokémon Private Worlds

![Icono de Pokémon Private Worlds](assets/icon.png)

> **Estado:** prototipo jugable en Linux con servidor público gratuito (Render + Neon); paquetes para Windows, Linux y macOS; faltan probarlos en equipos reales y la prueba desde dos redes
> **Juegos soportados:** Pokémon Unbound 2.1.1+ y Pokémon Emerald 1.0 (USA, Europe) — [cómo añadir otro](docs/architecture/adding-a-game.md)

Plataforma propia, multiplataforma y autogestionada para jugar ROM hacks de Pokémon de tercera generación en **mundos compartidos**: cada participante conserva su partida, equipo, inventario y progreso individual, pero puede encontrarse con otros jugadores dentro de los mapas del juego.

No busca replicar PokeMMO ni ser compatible con su cliente. Tampoco distribuye ROMs comerciales ni material protegido.

## Descargar

Windows, Mac y Linux: sigue la [guía de instalación](docs/INSTALAR.md).

## Cómo se juega

1. **Cuenta:** crea una cuenta o inicia sesión. El cliente se conecta solo al servidor; no hay que escribir ninguna dirección.
2. **ROM:** abre tu ROM, o genérala con **Preparar ROM…** a partir de tu ROM base y tu parche `.ups`. Al cargarla vuelves al menú con un aviso.
3. **Salas:** crea un mundo o entra a uno del mismo juego.
4. **Juego:** ves a los demás moverse en tu mapa, con su nombre sobre la cabeza. Al costado están la lista de jugadores de la sala y el chat, global o solo de la sala, que avisa quién entra y sale. El dueño de la sala puede silenciar o expulsar.

Al pulsar un jugador de la lista aparecen **Intercambiar** y **Combate**. Funcionan en Emerald y, desde la 0.5.1, en Unbound, mediante un [cable virtual](docs/superpowers/specs/2026-12-26-cable-virtual-design.md) (intercambio desde la 0.3.0 y combate desde la 0.4.0; falta probarlos entre dos redes). Desde la 0.5.0 [empiezan desde cualquier lugar del mapa](docs/superpowers/specs/2026-12-27-combate-directo-design.md), sin ir al Centro Pokémon.

> **No combatas con la 0.5.0:** al terminar un combate en Emerald vacía la mochila. Está corregido en la 0.5.1. Los intercambios no tienen ese fallo.
>
> **Con la 0.5.0 y la 0.5.1, guarda desde el menú después de intercambiar o combatir y antes de cerrar.** Si no, al reabrir apareces en otro lugar del juego. Corregido en la 0.5.2.

Controles: flechas, `Z` = A, `X` = B, `Enter` = Start, `Backspace` = Select, `A` = L y `S` = R.

## Cómo funciona

- **Servicio central:** cuentas, catálogo de salas, presencia y chat global.
- **Cliente de escritorio:** integra el emulador, verifica los archivos y se conecta al servicio.
- **Mundo compartido, partidas individuales:** la posición y el movimiento se sincronizan; el progreso, los NPC y los eventos son propios de cada jugador. Las partidas se guardan en tu equipo.
- **Cuentas:** el servidor conserva un hash de contraseña con salt y exige TLS para conexiones externas.
- **Salas propias:** en **Mis salas** su creador puede renombrarlas, cambiar el cupo o eliminarlas. Los nombres son únicos por servidor, sin distinguir mayúsculas.
- **Varios juegos:** cada ROM se reconoce por su SHA-256; solo se entra a una sala con la misma ROM cargada.

## Compilar y ejecutar

Para desarrollar se compila a mano en Linux x86-64. Los paquetes de los tres sistemas los genera [GitHub Actions](.github/workflows/release.yml); una etiqueta `v*` publica el release. Las dependencias y los comandos de `cmake` están en la [guía de prueba](docs/testing/manual-smoke-test.md). Una vez compilado:

```bash
./build/ppw_client
```

Para usar un servidor local en lugar del de Render:

```bash
go run ./server/cmd/server -addr 127.0.0.1:8080 -db /tmp/ppw-manual/catalog.sqlite
```

```bash
PPW_SERVER_URL=ws://127.0.0.1:8080/ws ./build/ppw_client
```

Tests:

```bash
go test ./...
```

```bash
ctest --test-dir build
```

## Servidor público

El cliente usa por defecto `wss://ppw-server-kexs.onrender.com/ws`, desplegado desde [`render.yaml`](render.yaml), y no cuesta nada: el servidor corre en el plan gratis de Render y las cuentas y salas se guardan en Postgres en el plan gratis de [Neon](https://neon.com). Render duerme el servicio tras 15 minutos sin tráfico, así que la primera conexión puede tardar un minuto; las cuentas y salas se conservan. El historial del chat vive en memoria y sí se pierde. Las partidas están en cada equipo. Detalles en la [guía de despliegue](infrastructure/deployment/README.md).

## Stack elegido (Opción A)

| Componente | Elección |
|---|---|
| Cliente | C++ + Qt 6 + núcleo **libmgba** (MPL-2.0), Windows / Linux / macOS x86-64 |
| Servidor | Go + WebSocket sobre TLS; SQLite en local y Postgres en el servidor público |
| Protocolo | WebSocket + JSON en el MVP; Protobuf si hace falta optimizar |
| Paquetes | Manifiestos YAML con SHA-256; parches y recursos distribuibles en repositorio externo |
| Hosting | Imagen Docker en Render gratis + Postgres gratis en Neon ([ADR 003](docs/architecture/003-hosting.md)) |

El servidor **no ejecuta el juego**: la emulación ocurre localmente en cada cliente. El servidor no conoce direcciones de memoria; eso vive en los adaptadores.

## Estructura del repositorio

```text
pokemon-private-worlds/
├── adapters/gba/gen3/          # Lectura de memoria de juegos de 3.ª gen
├── assets/                     # Icono y recursos propios de la interfaz
├── client/                     # Aplicación Qt 6 + libmgba
│   ├── application/  emulator/  networking/  rendering/
│   └── games/  package-manager/  ui/
├── server/                     # Servicio central en Go
│   └── accounts/  api/  chat/  cmd/  directory/  packages/  persistence/
├── protocol/messages/          # Mensajes compartidos
├── packages/                   # manifiestos/ y patches/ (sin ROMs)
├── infrastructure/             # docker/ y deployment/
├── tools/                      # Búsqueda de tablas de gráficos en una ROM
├── tests/                      # Tests de cliente y adaptadores
├── docs/                       # Informe, diseño, plan, ADR e investigación
└── render.yaml                 # Despliegue de prueba en Render
```

## Documentación

- [Informe técnico y de viabilidad (v0.2)](docs/spec/Pokemon%20Private%20Worlds.md)
- [Diseño aprobado](docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md)
- [Plan de implementación del MVP (Unbound)](docs/superpowers/plans/2026-12-23-mvp-unbound-implementation.md)
- [Ficha de ingeniería inversa: Unbound](docs/reverse-engineering/unbound.md)
- [Ficha de ingeniería inversa: Emerald](docs/reverse-engineering/emerald.md)
- [Añadir un juego y matriz de funciones](docs/architecture/adding-a-game.md)
- [Guía de despliegue](infrastructure/deployment/README.md)
- [ADR 001 — Stack y emulador](docs/architecture/001-stack-y-emulador.md)
- [ADR 002 — Protocolo y paquetes](docs/architecture/002-protocolo-y-paquetes.md)
- [ADR 003 — Hosting](docs/architecture/003-hosting.md)
- [Avisos legales y licencias](NOTICE.md)
- [Prueba manual del MVP](docs/testing/manual-smoke-test.md)

## Hoja de ruta

| Fase | Objetivo | Estado |
|---|---|---|
| 0 | Investigación: mGBA, Unbound, direcciones de memoria, licencias, hosting | Hecha |
| 1 | Cliente Qt 6 + libmgba ejecutando GBA | Hecha |
| 2 | Servicio central: WebSocket, cuentas, catálogo y salas | Hecha; desplegado con cuentas y salas persistentes |
| 3 | Chat global y de sala, avisos de entrada y salida, silenciar y expulsar | Hecha |
| 4 | Manifiestos, SHA-256 y preparación de la ROM con `.ups` | Hecha |
| 5 | Presencia: jugadores remotos con los sprites de la ROM local | Probada con dos clientes locales; falta probar bicicleta y surf en partida |
| 6 | Guardados individuales | `.sav` por perfil; guardar y reabrir comprobado en Emerald y Unbound |
| 7 | Más juegos | Pokémon Emerald añadido; en él faltan probar correr, bicis, surf, pesca y el personaje femenino |
| — | Sonido | Hecho; falta escucharlo en los tres sistemas |
| — | Intercambios y combates | Intercambio en Emerald publicado en la 0.3.0, sin probar entre dos redes ([plan](docs/superpowers/plans/2026-12-26-cable-virtual.md)); combate publicado en la 0.4.0; inicio desde cualquier lugar en la 0.5.0; Unbound en la 0.5.1 |
| — | Distribución | [Paquetes](docs/INSTALAR.md) para Windows, Linux y macOS, sin probar aún en equipos reales |

Criterio de éxito del MVP: dos personas en redes distintas se conectan al servicio público, crean o entran a una sala de Unbound con el mismo hash, chatean y se ven moverse en el mismo mapa, cada una con su propia partida. **Falta probarlo desde dos redes**. El ciclo de guardado está comprobado en los dos juegos.

## Legal

Este proyecto **no está afiliado a Nintendo, Game Freak ni The Pokémon Company**. No incluye ROMs, parches de juegos comerciales ni assets protegidos. El código propio se publica bajo [MIT](LICENSE); los componentes de terceros y el icono se detallan en [NOTICE.md](NOTICE.md). Ver §15 del informe antes de incorporar código o archivos externos.
