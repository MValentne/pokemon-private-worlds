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

Pendiente en juego: correr, bicis, surf, pesca y el personaje femenino.
