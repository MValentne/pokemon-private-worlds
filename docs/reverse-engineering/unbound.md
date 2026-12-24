# Ficha de ingeniería inversa — Pokémon Unbound (GBA)

**Estado:** Fase 0 verificada empíricamente · **Adaptador:** `adapters/gba/pokemon-unbound/`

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

**Limitación documentada:** `direction` y `movement` se derivan de `gMain.heldKeys`
(entrada verificada), no del `facingDirection`/`movementActionId` de `struct ObjectEvent`.
El adaptador conserva la última dirección pulsada para que el avatar provisional no cambie
a `none` al soltar la tecla; `movement` pasa a `idle` al quedar sin teclas. Esto representa
la entrada del jugador y **no confirma** hacia dónde mira el avatar dentro del juego. La
verificación dinámica de facing/movement requiere un `.sav` válido o una partida ya iniciada.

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
- El mismo lector precarga las entradas contiguas `0..6` (masculino) y `7..13` (femenino) de `gObjectEventGraphicsInfoPointers`; el orden usado por el cliente es `walk`, `mach_bike`, `acro_bike`, `surf`, `field_move`, `fishing`, `watering`. Los nombres de modo siguen el orden estándar de gráficos de objeto de FireRed; un test opcional con la ROM local decodifica ambos géneros, las siete variantes y las cuatro direcciones y comprueba bici/surf contra los gráficos reales. Según el comportamiento observado por el usuario en Unbound, moverse sin B se representa como `run` por defecto y mantener B como `walk`; ambos modos se derivan de `gMain.heldKeys` (`0x10/0x20/0x40/0x80`, B=`0x02`). Bici/surf se detectan comparando el OBJ del jugador en OAM con las variantes decodificadas localmente; se exige similitud ≥78% y una ventaja de al menos 4 puntos porcentuales contra caminar para reducir falsos positivos. No se envían sprites ni bytes de ROM por la red.
- Verificación local reproducible (la variable apunta a un archivo aportado por el usuario y no se versiona): `PPW_UNBOUND_ROM=/ruta/local/unbound.gba ctest --test-dir build --output-on-failure`.
- Límite actual: `run` usa la silueta local de caminar con un bob alternado de 1 px; todavía no reproduce el ciclo de pasos original de Unbound. La detección de bicicleta/surf se cubrió con sprites sintéticos, pero falta prueba manual en overworld para confirmar las variantes reales y su animación.
- Todo cambio de versión de Unbound exige una nueva ficha y un nuevo `package_version`, con su propio SHA-256.
- Copias locales de trabajo del usuario (fuera del repo, **nunca versionar**): `~/Games/Pokemon Private Worlds/roms/unbound-2.1.1-patched.gba`, `~/Games/Pokemon Private Worlds/roms/firered-base.gba`, `~/Games/Pokemon Private Worlds/patches/Pokemon Unbound Official.ups`. Ver `README.md` de esa carpeta para hashes e inventario.
- El parche oficial de Unbound 2.1.1+ está en formato **UPS**; `server/packages/manifest.go` soporta ahora IPS y UPS1 (`go test ./server/packages/...` 12/12 en verde; falta integrar el flujo guiado en la UI).
