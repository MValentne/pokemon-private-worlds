# Pokémon Private Worlds

![Icono de Pokémon Private Worlds](assets/icon.png)

Juega Pokémon Emerald, Unbound o Radical Red con tus amigos y véanse caminar por el mismo mapa. Cada quien tiene su propia partida, su equipo y su progreso. Desde el mapa pueden chatear, intercambiar y combatir.

Funciona en Windows, Mac y Linux. No incluye juegos: cada jugador pone su propia ROM.

Todavía es un prototipo. Falta probarlo entre dos redes distintas y a fondo en Windows y Mac.

## Descargar

Windows, Mac y Linux: sigue la [guía de instalación](docs/INSTALAR.md).

## Cómo se juega

1. **Crea una cuenta** o inicia sesión.
2. **Abre tu ROM.** En la pantalla **ROM**, el botón **Ver ROMs soportados** muestra los juegos y sus versiones.
3. **Entra a una sala** del mismo juego o crea la tuya.
4. **Juega.** Verás a los demás en tu mapa, con su nombre encima. La lista de jugadores y el chat están al costado.

Pulsa a un jugador de la lista para intercambiar o combatir con él. No hace falta ir al Centro Pokémon. El dueño de la sala también puede silenciar o expulsar.

Controles por defecto: flechas, `Z` = A, `X` = B, `Enter` = Start, `Backspace` = Select, `A` = L, `S` = R y `T` para abrir el chat. Se cambian con el botón **Controles**.

Toda la aplicación se maneja con el teclado: flechas para moverte, `Enter` para elegir y `Esc` para volver. Jugando, `Esc` salta a los botones y otra vez `Esc` vuelve al juego.

## Cómo funciona

Cada equipo ejecuta su propio juego. El servidor solo guarda las cuentas y las salas, y reparte el chat y la posición de cada jugador. Los NPC, los eventos y el progreso no se comparten, y las partidas se guardan en tu equipo.

El cliente reconoce cada ROM por su SHA-256, y para entrar a una sala hay que tener la misma. El servidor guarda las contraseñas como hash con salt y exige TLS a las conexiones externas.

En **Mis salas** puedes cambiar el nombre o el cupo de las tuyas, o eliminarlas. No puede haber dos salas con el mismo nombre.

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

El cliente se conecta a `wss://ppw-server-kexs.onrender.com/ws`. El servidor corre en el plan gratis de Render, según [`render.yaml`](render.yaml), y guarda las cuentas y las salas en Postgres, en el plan gratis de [Neon](https://neon.com).

Render lo duerme tras 15 minutos sin uso, así que la primera conexión puede tardar un minuto. Al dormirse se pierde el historial del chat, pero no las cuentas ni las salas. Más detalles en la [guía de despliegue](infrastructure/deployment/README.md).

## Tecnología

| Componente | Elección |
|---|---|
| Cliente | C++ + Qt 6 + núcleo **libmgba** (MPL-2.0), Windows / Linux / macOS x86-64 |
| Servidor | Go + WebSocket sobre TLS; SQLite en local y Postgres en el servidor público |
| Protocolo | WebSocket + JSON en el MVP; Protobuf si hace falta optimizar |
| Paquetes | Manifiestos YAML con el SHA-256 de cada ROM |
| Hosting | Imagen Docker en Render gratis + Postgres gratis en Neon ([ADR 003](docs/architecture/003-hosting.md)) |

Las direcciones de memoria de cada juego están en los adaptadores del cliente; el servidor no las conoce.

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
├── packages/                   # manifiestos/ (sin ROMs)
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
- [Ficha de ingeniería inversa: Radical Red](docs/reverse-engineering/radical-red.md)
- [Añadir un juego y matriz de funciones](docs/architecture/adding-a-game.md)
- [Guía de despliegue](infrastructure/deployment/README.md)
- [ADR 001: Stack y emulador](docs/architecture/001-stack-y-emulador.md)
- [ADR 002: Protocolo y paquetes](docs/architecture/002-protocolo-y-paquetes.md)
- [ADR 003: Hosting](docs/architecture/003-hosting.md)
- [Avisos legales y licencias](NOTICE.md)
- [Prueba manual del MVP](docs/testing/manual-smoke-test.md)

## Hoja de ruta

| Fase | Objetivo | Estado |
|---|---|---|
| 0 | Investigación: mGBA, Unbound, direcciones de memoria, licencias, hosting | Hecha |
| 1 | Cliente Qt 6 + libmgba ejecutando GBA | Hecha |
| 2 | Servicio central: WebSocket, cuentas, catálogo y salas | Hecha; desplegado con cuentas y salas persistentes |
| 3 | Chat global y de sala, avisos de entrada y salida, silenciar y expulsar | Hecha |
| 4 | Manifiestos y verificación SHA-256 de la ROM | Hecha |
| 5 | Presencia: jugadores remotos con los sprites de la ROM local | Probada con dos clientes locales en los tres juegos, con todos los modos de movimiento |
| 6 | Guardados individuales | `.sav` por perfil; guardar y reabrir comprobado en Emerald, Unbound y Radical Red |
| 7 | Más juegos | Emerald y Radical Red añadidos, con lo mismo que Unbound ([matriz](docs/architecture/adding-a-game.md#matriz-de-funciones)) |
| | Sonido | Hecho; falta escucharlo en los tres sistemas |
| | Intercambios y combates | Hechos en los tres juegos, desde cualquier lugar del mapa ([plan](docs/superpowers/plans/2026-12-26-cable-virtual.md)); falta probarlos entre dos redes |
| | Distribución | [Paquetes](docs/INSTALAR.md) para Windows, Linux y macOS, sin probar aún en equipos reales |

Criterio de éxito del MVP: dos personas en redes distintas se conectan al servicio público, crean o entran a una sala de Unbound con el mismo hash, chatean y se ven moverse en el mismo mapa, cada una con su propia partida. Falta probarlo desde dos redes. El ciclo de guardado está comprobado en los tres juegos.

## Legal

Este proyecto **no está afiliado a Nintendo, Game Freak ni The Pokémon Company**. No incluye ROMs, parches de juegos comerciales ni assets protegidos. El código propio se publica bajo [MIT](LICENSE); los componentes de terceros y el icono se detallan en [NOTICE.md](NOTICE.md). Ver §15 del informe antes de incorporar código o archivos externos.
