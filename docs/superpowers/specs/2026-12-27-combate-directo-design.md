# Intercambio y combate desde cualquier lugar

**Fecha:** 2026-12-27 · **Estado:** implementado · Pokémon Emerald y Pokémon Unbound

Al aceptar la invitación, el combate o el menú de intercambio se abre donde esté cada jugador y, al terminar, ambos siguen en el mismo sitio.

## Enfoques

| Enfoque | A favor | En contra |
|---|---|---|
| Llamar al mostrador desde cualquier lugar | Casi todo lo hace el juego | Diálogos y una sala de por medio |
| **Abrir la pantalla directamente (elegido)** | Es lo pedido | La aplicación reproduce lo que hace el mostrador |

Descartados: copiar Pokémon entre partidas y un sistema de combate propio.

## Cómo funciona

`client/link/direct_start.h` escribe en la memoria del juego (direcciones en [emerald.md](../../reverse-engineering/emerald.md) y [unbound.md](../../reverse-engineering/unbound.md)):

1. **Esperar** a que el jugador camine libre y tenga al menos un Pokémon. Cada lado avisa `{ready}` por el cable; se empieza cuando los dos lo están.
2. **Enlazar:** un guion bloquea los controles, guarda el equipo (en combate, además copia la mochila y cura al equipo) y abre el enlace.
3. **Jugar:** rellena las fichas de entrenador con los datos del enlace y crea la misma tarea que el mostrador (`Task_StartWiredTrade` o `Task_StartWiredCableClubBattle`).
4. **Volver:** detiene el envío de teclas de la sala del cable, cierra el enlace en los dos lados y devuelve la entrada normal del mapa. Sin esto el juego muestra un error de comunicación o no responde.
5. Cada lado avisa `{done}`; el cable se quita cuando los dos terminaron.

Si el otro no llega a enlazar en 30 s, se cierra el enlace y el jugador recupera el control. Un juego con `link` en el catálogo pero sin direcciones en `directGame()` usa el Centro Pokémon.

## Lo que el mostrador prepara y no se puede omitir

- **La mochila** (`LoadPlayerBag`): al volver del combate el juego la repone desde esa copia. Sin ella queda vacía; la 0.5.0 tenía este fallo en Emerald.
- **Las fichas de entrenador** (`gTrainerCards`): el resultado se anota con el nombre del rival. Sin nombre terminado en `0xFF`, Unbound desborda la pila y se reinicia.
- **El punto de regreso** (`dynamicWarp`, `gSaveBlock1Ptr + 0x14`): el juego guarda la partida durante el intercambio y tras el combate, y al reabrirla coloca al jugador ahí. Vacío es el mapa 0.0 (la sala de combate en Unbound, Petalburg en Emerald); la 0.5.0 y la 0.5.1 tenían este fallo. Se anota la posición actual y al terminar se devuelve el valor anterior, porque ascensores y otros sitios lo usan para saber adónde salir.
