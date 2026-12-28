# Pokémon Emerald 1.0 (USA, Europe)

ROM local del usuario; no se distribuye.
SHA-256 `a9dec84dfe7f62ab2220bafaef7479da0929d066ece16a6885f6226db19085af`.

## Verificado jugando (partida nueva, camión y casa inicial, sin pantalla)

| Dato | Dirección | Comprobación |
|---|---|---|
| `gSaveBlock1Ptr` | `0x03005D8C` | Mapa 25.40 (camión) → 0.9 (Littleroot) → 1.0 (casa); la posición cambia una casilla por paso |
| `gSaveBlock2Ptr` | `0x03005D90` | Género masculino en `+0x08` |
| `gMain.heldKeys` | `0x030022EC` | Dirección y movimiento siguen a las teclas |
| `gObjectEventGraphicsInfoPointers` | `0x08505620` | El gráfico en OAM del jugador se reconoce al caminar en las cuatro direcciones |
| `gObjectEventSpritePalettes` | `0x0850BBC8` | Paletas `0x1100` (chico) y `0x1110` (chica) |

## Comprobado solo sobre la ROM (cuadros renderizados, no jugado todavía)

- Entradas del jugador: caminar/correr `0`/`89`, bici `1`/`90`, acrobática
  `63`/`91`, surf `2`/`92`, movimiento de campo `3`/`93`, pesca `137`/`138`.
- El personaje a pie mide 16×32 (256 bytes por cuadro) aunque su ficha declara
  512.
- Montura de surf: plantilla `0x0850CBC4`, sin paleta propia (usa `0x1100`).

## Modos verificados jugando (2026-12-27)

Dos ventanas del cliente sin pantalla contra un servidor local. La situación se prepara con guiones del propio juego escritos en memoria (teletransporte, entrega de la bici, la caña y un Pokémon con Surf). Probado mirando hacia abajo y a la izquierda: caminar y correr, bici de carreras, acrobática, MO Surf, surf y pesca, con personaje masculino y femenino.

- La montura de surf usa la paleta del jugador: `0x1100` él, `0x1110` ella.
- La bici acrobática tiene cuadros propios (rueda levantada) fuera de las animaciones normales; se reconocen como `acro_bike` sin orientación. El otro jugador ve la bici, pero no la rueda levantada.
- Quieta, la acrobática comparte cuadros con la de carreras y se anuncia como `mach_bike`; se ven iguales.

## Intercambio y combate directos (2026-12-27)

Direcciones de `pokeemerald.sym` (pret/pokeemerald, rama `symbols`) comprobadas sobre la ROM con dos procesos unidos por el cable virtual, desde el mapa y de vuelta. Las constantes están en `client/link/direct_start.h`.

| Qué | Dirección |
|---|---|
| `gMain.callback1` / `callback2` | `0x030022C0` / `0x030022C4` |
| `CB1_Overworld` / `CB2_Overworld` (con bit Thumb) | `0x08085E05` / `0x08085E5D` |
| `sLockFieldControls`, `sGlobalScriptContextStatus`, `sGlobalScriptContext` | `0x03000F2C`, `0x03000E38`, `0x03000E40` |
| `gScriptCmdTable` / fin | `0x081DB67C` / `0x081DBA08` |
| `gPlayerPartyCount`, `gTasks`, `gLinkCallback`, `gReceivedRemoteLinkPlayers` | `0x020244E9`, `0x03005E00`, `0x03003140`, `0x03003124` |
| `Task_StartWiredTrade` / `Task_StartWiredCableClubBattle` | `0x080B37FC` / `0x080B32B4` |
| `gSaveBlock1Ptr` (mismos campos que en Unbound; `dynamicWarp` en `+0x14`) | `0x03005D8C` |
| `LoadPlayerBag`, `gTrainerCards` (`0x64` cada una) | `0x08076ECC`, `0x02039B58` |
| `SavePlayerParty`, `HealPlayerParty`, `OpenLink`, `CloseLink`, `SetCloseLinkCallback` | `0x08076D8C`, `0x080F9180`, `0x08009734`, `0x080097E8`, `0x0800AC34` |

- Asiento del cable (2026-12-28): `LinkPlayer.id` (`+0x18`) va en `gLocalLinkPlayer` (`0x020229CC`) antes de `OpenLink`. Sin él, el combate lee el nombre del rival de `gLinkPlayers[4]`.
