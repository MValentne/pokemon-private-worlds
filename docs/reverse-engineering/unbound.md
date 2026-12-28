# Ficha de ingeniería inversa — Pokémon Unbound (GBA)

**Estado:** Fase 0 verificada empíricamente · **Adaptador:** `adapters/gba/gen3/`

> No se registran direcciones ni hashes inventados. Cada valor se completó tras
> verificarlo en memoria con una copia legítima de la ROM y se acompaña de evidencia.

## Identificación del juego

| Campo | Valor |
|---|---|
| Nombre del paquete | `pokemon_unbound` |
| Versión del juego | Unbound 2.1.1+ (parche oficial `Pokemon Unbound Official.ups`) |
| Juego base / decomp de referencia | FireRed `BPRE` (header `POKEMON FIREBPRE01`, magic `0x96` en `0xB2`); layout de `SaveBlock1`/`SaveBlock2` verificado contra `rh-hideout/pokeemerald-expansion` (`include/global.h`, `include/global.fieldmap.h`) |
| SHA-256 ROM base requerida | `3d0c79f1627022e18765766f6cb5ea067f6b5bf7dca115552189ad65a5c3a8ac` |
| SHA-256 ROM resultante (parche aplicado) | `7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7` |
| SHA-256 parche UPS | `9b321914cf4acc22f6ef842cfab837a42d5ca031b76b88cb6a9d05818c8c04fa` |
| Versión del adaptador | `0.1.0-dev` |
| Commit del core mGBA usado en el análisis | `d77f1f6be967d6b13d4a2798f0a24196194bbc29` (`mgba-emu/mgba`, `libmgba.a` estática, `ENABLE_VFS ENABLE_DIRECTORIES M_CORE_GBA`) |

## Punteros base (IWRAM, verificados)

| Variable | Dirección | Tamaño / tipo | Evidencia |
|---|---|---|---|
| `gSaveBlock1Ptr` | `0x03005008` | `u32` (puntero a EWRAM) | Escaneo de IWRAM→EWRAM tras arranque y en savestate de overworld: `0x03005008 -> 0x0202552C`; coherente con `SaveBlock1.pos`/`location` |
| `gSaveBlock2Ptr` | `0x0300500C` | `u32` (puntero a EWRAM) | `0x0300500C -> 0x02024588`; `0x02024588 + 0` contiene `playerName[8]` en charset GBA (`"UNBOUND"` = `C0 E6 D5 E2 D7 DD E7 FF`) |
| `gMain.heldKeys` | `0x03003118` | `u16` (máscara de teclas GBA) | Con `setKeys`: `0x01→0x0001`, `0x10→0x0010`, `0x20→0x0020`, `0x40→0x0040`, `0x80→0x0080`, `0→0x0000` tras `runFrame` |

La tabla en `0x030053B0` contiene 13 pares `{ptr, size}` de los bloques de guardado de
Unbound; la primera entrada apunta a `SaveBlock2` (`size=0x0F24`) y la segunda a
`SaveBlock1` (`size=0x0FF0`). No son `gSaveBlock*Ptr`.

## Variables a localizar

| Variable | Dirección | Tamaño / tipo | Condiciones de validez | Evidencia |
|---|---|---|---|---|
| `map_id` (`mapGroup`, `mapNum`) | `*gSaveBlock1Ptr + 0x04` (`+0x04` group, `+0x05` num) | `s8` + `s8`; `map_id = (group << 8) \| num` | `group >= 0`, `num >= 0`; punteros en EWRAM `0x02000000..0x02040000` | En overworld/intro: `location = {mapGroup=31, mapNum=5, warpId=0xFF, x=8, y=4}` (`1F 05 FF 00 08 00 04 00`); coincide con `struct WarpData` de pokeemerald-expansion |
| Coordenada X | `*gSaveBlock1Ptr + 0x00` | `s16` | `0 <= x <= 0x3FF` | `0x0202552C` = `08 00` ⇒ `pos.x = 8`; coincide con `SaveBlock1.pos.x` y `location.x` |
| Coordenada Y | `*gSaveBlock1Ptr + 0x02` | `s16` | `0 <= y <= 0x3FF` | `0x0202552C + 2` = `04 00` ⇒ `pos.y = 4`; coincide con `SaveBlock1.pos.y` y `location.y` |
| Dirección provisional | `0x03003118` (`gMain.heldKeys`, bits `0x10/0x20/0x40/0x80`) | máscara `u16` → `right/left/up/down`; conserva la última dirección al soltar | derivada de entrada, no de `ObjectEvent` | Entrada de juego verificada; facing real pendiente |
| Estado de movimiento provisional | `0x03003118` (`gMain.heldKeys`, bits direccionales) | máscara `u16` → `moving/idle` | `moving` si alguna direccional activa; `idle` si no | Derivada de entrada; movimiento real del avatar pendiente |
| Estado de warp / transición | `*gSaveBlock1Ptr + 0x06` (`warpId`) | `s8` | `0xFF` = sin warp activo; `0..254` = warp en curso | En estado estable: `warpId = 0xFF` (`location` byte `+0x06`) |
| Género del jugador | `*gSaveBlock2Ptr + 0x08` (`playerGender`) | `u8` | `0 = male`, `1 = female` | Verificado empíricamente con dos clientes locales (uno masculino y otro femenino): el atlas por género dejó de clonar el sprite opuesto y ambos mostraron dirección simétrica |

**Orientación y modo reales (2026-12-25):** con el personaje visible, el cliente ignora la
aproximación por teclas y lee `direction` y `avatar_mode` del cuadro que el juego tiene cargado
en el OBJ del jugador (ver *Sprites del jugador*). `movement` sigue saliendo de las teclas.
Fuera del mapa (combates, algunos menús) no hay cuadro reconocible y vuelve a usarse la tabla
de arriba.

## Sprites del jugador (verificado 2026-12-25)

Todo se lee de la ROM y la memoria locales; no se versiona ni se envía ningún gráfico.

| Dato | Valor |
|---|---|
| `gObjectEventGraphicsInfoPointers` | `0x088110E0`; jugador masculino en entradas `0..6`, femenino `7..13` |
| `gObjectEventSpritePalettes` | `0x08EB9E9C`; jugador `tag 0x1100`, montura de surf `tag 0x11A2` |
| `ObjectEventGraphicsInfo` | `paletteTag +0x02`, `size +0x06`, `width +0x08`, `height +0x0A`, `anims +0x18`, `images +0x1C` (`{ptr u32, size u16}`, 8 bytes) |
| `AnimCmd` (`u32`) | cuadro en bits 0-15 (`0xFFFF` fin, `0xFFFE` salto, `0xFFFD` bucle), duración en 1/60 s en bits 16-21, `hFlip` bit 22 |
| Orden de animaciones | abajo, arriba, izquierda, derecha |
| `SpriteTemplate` de la montura de surf | `0x083A556C` (`anims 0x083A555C`, `images 0x083A54FC`, 6 cuadros 32×32, 48 ticks) |

| Entrada | Modo | Animaciones usadas |
|---|---|---|
| 0 | caminar / correr | caminar `4..7` (8 ticks por cuadro), correr `20..23` |
| 1 | bicicleta | `8..11` (pedaleo de 4 ticks) |
| 2 | surf (sentado) | `0..3`, quietas |
| 3 | movimiento de campo (MO) | `0`, única |
| 4 | pesca | `0..3`; los cuadros 0–3 son de costado, 4–7 arriba y 8–11 abajo, así que el cuadro quieto sale de la animación |
| 5, 6 | variantes sin uso en el cliente | — |

El mapeo anterior (`acro_bike` en la entrada 2, `surf` en la 3, `watering` en la 6) era
incorrecto: se verificó dibujando los cuadros de cada entrada. Unbound no tiene bicicleta
acrobática ni regadera para el jugador.

**Evidencia dentro del juego:** el jugador es un OBJ 32×32 de 4bpp en `x=104, y=56`, y sus 512
bytes en OBJ VRAM coinciden exactamente con el cuadro de la ROM. Correr (sin B, por defecto)
tarda 8 frames por casilla; caminar (con B), 16. `SaveBlock1.pos` cambia al **empezar** el paso.

**Cámara (verificado 2026-12-26):** el desplazamiento del mapa se lee de `BG1HOFS`/`BG1VOFS`
(`0x04000014`/`0x04000016`, lectura cruda del core porque son de solo escritura). Cambia en el
mismo frame que la imagen, 1 px por frame caminando y 2 corriendo; en reposo, horizontal `16n` y
vertical `16n+8`.

## Modos verificados jugando (2026-12-28)

Dos ventanas del cliente sin pantalla contra un servidor local, él en una y ella en la otra, en la ruta 3.79. Los objetos, el equipo y el teletransporte se dieron con guiones del propio juego.

- Caminar, correr, moto (objeto 360, `mach_bike`), caña (262), movimiento de campo y surf: cada ventana ve a la otra en el modo y la orientación correctos.
- Frames por casilla medidos: caminar 16, correr y surf 8–9, moto 6–7 (en Emerald, 4). El catálogo lleva `bikeStepMs: 96`; antes la moto del otro avanzaba a tirones.
- **Corregido:** quien pescaba mirando abajo o arriba se veía de costado en la otra ventana.
- El cuadro de texto, el menú, la ficha, la mochila y el combate salvaje tapan a los demás jugadores.
- Intercambio y combate pedidos desde la lista de jugadores, completos y de vuelta en el mismo sitio.
- Guardar partiendo de un `.sav` vacío de 131072 bytes funciona.
- `registeredItem` de FireRed (`SaveBlock1 + 0x296`) no sirve: Unbound registra varios objetos en otro sitio.

`gMapGroups` está en `0x08B70498` y sus punteros van ofuscados: `grupo = tabla[g] ^ 0x00B749DE` (rutina en `0x09ED15D4`).

## Cable: intercambio y combate (verificado 2026-12-27)

Las rutinas del cable son las de FireRed y Unbound no las modifica, salvo la elección de música del combate (`0x080813B8`). Se localizaron comparando con las de Emerald y se comprobaron con dos emuladores unidos por el cable virtual, desde el mapa y de vuelta. Las constantes están en `client/link/direct_start.h`.

| Qué | Dirección |
|---|---|
| `gMain.callback1` / `callback2` | `0x030030F0` / `0x030030F4` |
| `CB1_Overworld` / `CB2_Overworld` (con bit Thumb) | `0x08056535` / `0x080565B5` |
| Controles bloqueados, estado y contexto del guion | `0x03000F9C`, `0x03000EA8`, `0x03000EB0` |
| `gScriptCmdTable` / fin | `0x0815F9B4` / `0x0815FD08` |
| `gPlayerPartyCount`, `gTasks`, `gLinkCallback`, `gReceivedRemoteLinkPlayers` | `0x02024029`, `0x03005090`, `0x03003F80`, `0x03003F64` |
| `gLinkPlayers`, `gTrainerCards` (`0x60` cada una) | `0x0202273C`, `0x02039624` |
| Tareas de intercambio / combate | `0x08081850` / `0x08081318` |
| `SavePlayerParty`, `LoadPlayerBag`, `HealPlayerParty` | `0x0804C1F0`, `0x0804C320`, `0x080A0058` |
| `OpenLink`, `CloseLink`, `SetCloseLinkCallback` | `0x08009804`, `0x080098B8`, `0x0800AAC0` |
| RAM sin usar para el guion | `0x0203FFA0` |
| `gSaveBlock1Ptr` (posición `+0x00`, mapa `+0x04`, `continueGameWarp` `+0x0C`, `dynamicWarp` `+0x14`) | `0x03005008` |

- Unbound arranca con el puerto serie ya en modo multijugador. mGBA conserva entonces el papel de «secundario»; `LinkCable` lo corrige al escribir `SIOCNT`.
- Tras el combate el juego guarda la partida solo.
- El asiento de cada jugador (`LinkPlayer.id`, `+0x18`) hay que ponerlo en `gLocalLinkPlayer` (`gLinkPlayers - 0x1C`) antes de `OpenLink`: cada enlace lo vuelve a enviar. Con los dos en 0, el juego busca al rival en `gLinkPlayers[4]`, que no existe, y muestra texto sin sentido en lugar de su nombre. Corregido y comprobado en el combate (2026-12-28).
- Comprobado entre dos emuladores: equipos de seis hasta el final, objetos equipados, cambios de forma, megaevolución y movimientos Z, con la misma vida en los dos lados. Con la Dynamax Band el juego no ofreció Dynamax en este combate.

## Metodología (§8 del informe)

1. Análisis estático: formato de la ROM, versión base, comparación con documentación de decompilación y cambios del hack.
2. Análisis dinámico con sonda C++ enlazada a `libmgba.a` (`mCoreLoadFile` + `reset` +
   `runFrame`/`setKeys`/`busRead8`), sin distribuir ROMs ni parches en el repo.
3. Validación de los valores contra `struct SaveBlock1`, `struct WarpData` y `struct SaveBlock2`
   de `rh-hideout/pokeemerald-expansion`.
4. Evidencia registrada: direcciones, volcados y secuencia reproducible de arranque.
5. `UnboundAdapter` implementa validación de hash y de rangos; todo valor fuera de rango
   o puntero no válido ⇒ `GameState.valid = false`.

## Herramientas

libmgba (sonda C++ local) · Ghidra · ImHex · Python · Git

## Notas

- La estrategia del MVP es externa (leer memoria del emulador, sin modificar la ROM).
- Para mostrar el sprite del personaje sin incluir assets del juego en el repo, `GbaSpriteExtractor::loadPairFromROM` precarga ambos géneros (`down`, `up`, `left` y `right` espejado) directamente desde la ROM local al abrirla:
  - `gObjectEventGraphicsInfoPointers` @ `0x088110E0` (referenciado en `0x0805F2F4`, 141 entradas válidas): `[0]` = jugador masculino (`32×32`, `size=0x200`, `palTag=0x1100`, `images=0x08EC0FF0`), `[7]` = jugadora femenina (`32×32`, `size=0x200`, `palTag=0x1100`, `images=0x08EC0C20`).
  - `gObjectEventSpritePalettes` @ `0x08EB9E9C` (`tag 0x1100` → paleta 16 colores BGR555 en `0x08EF66C8`).
  - Evidencia adicional: `0x08EF42C8` (`male frame[2]`) y `0x08FCAFA8` (`female frame[2]`) observados cargándose a VRAM `0x06010000` vía SWI `0x0B` durante ejecución en mGBA. Si falla la precarga, se mantiene el fallback OAM/avatar pixelado.
- El cliente precarga esas entradas al abrir la ROM y reconoce el estado del jugador local comparando byte a byte su OBJ (ver *Sprites del jugador*). Los jugadores remotos se animan con las tablas de la ROM y avanzan de casilla al ritmo del modo.
- Verificación local reproducible (la variable apunta a un archivo aportado por el usuario y no se versiona): `PPW_UNBOUND_ROM=/ruta/local/unbound.gba ctest --test-dir build --output-on-failure`.
- Límites actuales: los remotos usan la paleta por defecto (no reflejan el tono de piel o pelo elegido en el juego), ni el tono de la noche o la lluvia, y en el menú pulsar direcciones puede verse como caminar en el sitio.
- Todo cambio de versión de Unbound exige una nueva ficha y un nuevo `package_version`, con su propio SHA-256.
- Copias locales de trabajo del usuario (fuera del repo, **nunca versionar**): `~/Games/Pokemon Private Worlds/roms/unbound-2.1.1-patched.gba`, `~/Games/Pokemon Private Worlds/roms/firered-base.gba`, `~/Games/Pokemon Private Worlds/patches/Pokemon Unbound Official.ups`. Ver `README.md` de esa carpeta para hashes e inventario.
- El parche oficial de Unbound 2.1.1+ está en formato **UPS**; el proyecto no lo aplica: el cliente abre la ROM ya parcheada.
