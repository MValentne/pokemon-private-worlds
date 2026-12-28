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

1. `sha256sum juego.gba`, sobre la ROM tal como se va a jugar.
2. Elige la familia de partida: `emerald` para hacks sobre Emerald; `unbound`
   usa la disposición de FireRed. Un hack que no cambie los gráficos del jugador
   reutiliza la familia tal cual.
3. `python3 tools/find_gen3_tables.py juego.gba` propone `gfxTable` y
   `paletteTable`. Confirma renderizando las entradas del jugador: los índices
   pueden no coincidir con los del juego original.
4. Direcciones `saveBlock1Ptr`, `saveBlock2Ptr` y `heldKeys`: los hacks suelen
   conservar las de su juego base, pero hay que comprobarlo jugando (la posición
   debe cambiar una casilla por paso y el mapa al cruzar una puerta).
5. Si la hoja de pesca empieza por los cuadros de costado, como en los juegos
   actuales, el modo `fishing` de la familia lleva `"stand": "anim"`; si falta,
   quien pesca se ve mirando a otro lado.
6. Mide cuántos cuadros tarda la bici por casilla. Si no son 4, pon
   `bikeStepMs` (cuadros × 16) en la entrada del juego.
7. Anota lo verificado en `docs/reverse-engineering/` y añade un manifiesto en
   `packages/manifests/`.
8. Prueba con dos ventanas contra un servidor local (`PPW_SERVER_URL`, ver la
   [guía de prueba](../testing/manual-smoke-test.md)): entrar a una sala,
   moverse y ver al otro con su animación.

Si el hack deja elegir personaje más allá de chico o chica, añade `look` en
`memory` (dirección del valor), `looks` en `sprites` (tablas y valores) y `look`
en cada modo de la familia (desplazamiento de su entrada). Ejemplo: Radical Red.

Para el cable, comprueba un combate **hasta volver al mapa en los dos lados**: el
juego puede borrar el tipo de combate antes de avisar al otro (`battleType` y
`battleOutcome` en `client/link/direct_start.h`).

Un juego con una estructura de guardado distinta (no descendiente de FireRed o
Emerald) necesitaría además un adaptador nuevo que implemente `IGameAdapter`.

## Matriz de funciones

Estado al 2026-12-28. «Probado» significa usado con la ROM, normalmente con dos emuladores en un mismo equipo; nada se probó todavía entre dos redes.

| Función | Unbound 2.1.1+ | Emerald 1.0 | Radical Red 4.1 |
|---|---|---|---|
| Reconocer la ROM por SHA-256 | Probado | Probado | Probado |
| Posición y mapa | Probado | Probado | Probado |
| Caminar | Probado | Probado | Probado |
| Correr | Probado | Probado | Probado |
| Bicicleta (en Unbound, la moto), surf, pesca y movimientos de campo | Probado | Probado | Probado |
| Bicicleta acrobática | El juego no la tiene | Probado | El juego no la tiene |
| Personaje femenino | Probado | Probado | Probado |
| Personajes extra | No se reflejan | El juego no los tiene | Probado (12) |
| Los demás no tapan textos, menús, mochila ni combates | Probado | Probado | Probado |
| Guardar y reabrir | Probado | Probado | Probado |
| Intercambio y combate | Probado | Probado | Probado |

La orientación y el modo salen del gráfico que el juego tiene cargado; el movimiento, de las teclas.

Límites comunes a todos los juegos:

- Si alguien pulsa direcciones en un menú o un combate, los demás lo ven caminar en el sitio.
- Los demás jugadores no toman el tono de la noche, la lluvia o las cuevas: se ven más claros que el resto.
- El otro jugador, al pescar, se dibuja unos 8 píxeles más arriba que en su propia pantalla.
