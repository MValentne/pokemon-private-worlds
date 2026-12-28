# Pokémon Radical Red 4.1

ROM local del usuario; no se distribuye. Hack de FireRed (BPRE).
SHA-256 `679d112cdfe699c2793d82c7e7999ac9dfca9e222ad5a85d4f8f1e457cd0283f`.

## Memoria (verificada jugando, 2026-12-28)

| Dato | Dirección | Comprobación |
|---|---|---|
| `gSaveBlock1Ptr` | `0x03005008` | Cuarto inicial (4.1) → Pueblo Paleta (3.0); la posición cambia una casilla por paso |
| `gSaveBlock2Ptr` | `0x0300500C` | Género en `+0x08` |
| `gMain.heldKeys` | `0x03003118` | Sigue a las teclas |
| Aspecto del jugador (variable `0x501F`) | `0x0203B3B2` | Cambia el dibujo en el juego; sobrevive a guardar y reabrir |
| `gBattleTypeFlags` / `gBattleOutcome` | `0x02022B4C` / `0x02023E8A` | Seguidas durante un combate por cable completo |

Las variables ampliadas están en `0x02031374 + número × 2`.

## Sprites del jugador

| Dato | Dirección |
|---|---|
| Tabla de gráficos | `0x08EB1000` (chico `0`–`4`, chica `7`–`11`: a pie, bici, surf, movimiento de campo, pesca) |
| Tabla de paletas | `0x0835CCC8` |
| Montura de surf | plantilla `0x083A556C`; siempre con la paleta `0x1100`, sea cual sea el personaje |

**Aspectos.** Además de chico y chica hay 12 personajes. El byte alto de la variable elige la tabla (`1` → `0x0934FD7C`, `2` → `0x0934FCB8`) y el bajo, la primera de cinco entradas seguidas: a pie, movimiento de campo, surf, bici y pesca. El orden no es el de chico y chica.

Valores: `0x1E1`, `0x1E6`, `0x1EB`, `0x200`, `0x205`, `0x20A`, `0x20F`, `0x214`, `0x219`, `0x21E`, `0x223`, `0x228`. Con `0` se usa el género.

El cliente envía ese valor en el campo `look` de la posición, solo si no es 0. El servidor lo retransmite sin mirarlo.

Los 12 coinciden con el dibujo del juego al caminar. En bici y pescando se compararon chico, chica y los aspectos `0x205`, `0x1EB`, `0x21E` y `0x228`; la montura de surf, con chica, `0x1EB` y `0x228`.

Frames por casilla: caminar 16, correr (con B) 8, surf 8, bici 6 (`bikeStepMs: 96`).

## Intercambio y combate (verificado 2026-12-28)

Las rutinas del cable son idénticas a las de Unbound: valen sus direcciones ([unbound.md](unbound.md#cable-intercambio-y-combate-verificado-2026-12-27)).

- Comprobado con dos emuladores: intercambio de Pokémon distintos, con guardado y vuelta al mapa; combate completo ganando cada uno de los dos lados, con la misma vida en ambos, los equipos curados y la mochila intacta al volver.
- Los combates fueron con equipos pequeños. Faltan equipos de seis, megaevoluciones y objetos equipados.
- **Fallo del juego:** la rutina de fin de combate (`0x09090958`) pone `gBattleTypeFlags` a 0 antes de avisar al otro jugador. El aviso no sale y el secundario se queda esperando para siempre. El cliente repone el valor una vez (`keepBattleLinked` en `client/link/direct_start.h`). Unbound no lo necesita.

## Otros

- «Save» no aparece en el menú al empezar: el juego lo muestra cuando avanza la historia (flag `0x91D`).
- El cuadro de texto, el menú, la mochila y el combate salvaje tapan a los demás jugadores.
- Dos ventanas del cliente contra un servidor local: se ven con su aspecto y abren y cierran un intercambio desde la lista de jugadores.
