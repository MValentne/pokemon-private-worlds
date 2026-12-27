# Añadir un juego de 3.ª generación

El servidor no sabe de juegos: cada sala guarda `package_id`, versión y SHA-256.
Todo lo específico vive en el cliente, en `client/games/catalog.json`.

| Parte | Dónde | Cambia por juego |
|---|---|---|
| Lectura de posición, mapa y género | `adapters/gba/gen3/` | Solo direcciones |
| Gráficos de los jugadores | `client/rendering/sprite_extractor.cpp` | Solo tablas y entradas |
| Entrada del juego | `client/games/catalog.json` (`games`) | Hash, nombre, color, direcciones, tablas |
| Disposición del jugador | `catalog.json` (`families`) | Se comparte entre juegos con la misma base |

## Pasos

1. `sha256sum juego.gba`. Si se genera con un parche `.ups`, anota también el
   hash de la ROM base (`baseSha256`).
2. Elige la familia de partida: `emerald` para hacks sobre Emerald; `unbound`
   usa la disposición de FireRed. Un hack que no cambie los gráficos del jugador
   reutiliza la familia tal cual.
3. `python3 tools/find_gen3_tables.py juego.gba` propone `gfxTable` y
   `paletteTable`. Confirma renderizando las entradas del jugador: los índices
   pueden no coincidir con los del juego original.
4. Direcciones `saveBlock1Ptr`, `saveBlock2Ptr` y `heldKeys`: los hacks suelen
   conservar las de su juego base, pero hay que comprobarlo jugando (la posición
   debe cambiar una casilla por paso y el mapa al cruzar una puerta).
5. Anota lo verificado en `docs/reverse-engineering/` y añade un manifiesto en
   `packages/manifests/`.
6. Prueba con dos ventanas contra un servidor local (`PPW_SERVER_URL`, ver la
   [guía de prueba](../testing/manual-smoke-test.md)): entrar a una sala,
   moverse y ver al otro con su animación.

Un juego con una estructura de guardado distinta (no descendiente de FireRed o
Emerald) necesitaría además un adaptador nuevo que implemente `IGameAdapter`.

## Matriz de funciones

Estado al 2026-12-27 (v0.5.2). «Probado» significa usado con la ROM, normalmente con dos emuladores en un mismo equipo; nada se probó todavía entre dos redes.

| Función | Unbound 2.1.1+ | Emerald 1.0 |
|---|---|---|
| Reconocer la ROM por SHA-256 | Probado | Probado |
| Preparar la ROM con `.ups` | Probado | No aplica |
| Posición y mapa | Probado | Probado |
| Caminar | Probado | Probado |
| Correr | Probado | Sin probar |
| Bicicleta, surf, pesca | Falta probar en partida | Sin probar |
| Personaje femenino | Sin probar en partida | Sin probar |
| Guardar y reabrir | Probado | Probado |
| Intercambio y combate | Probado | Probado |

La dirección y el movimiento del avatar se deducen de las teclas, no de la memoria del juego.
