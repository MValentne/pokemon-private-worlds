# Intercambios y combates — propuesta

**Estado:** Propuesta sin aprobar, con prueba hecha · **Fecha:** 2026-12-26

## Qué hay hoy

Las opciones **Intercambiar** y **Combate** figuran deshabilitadas. libmgba trae la emulación del cable link entre núcleos de un mismo proceso (`src/gba/sio/lockstep.c`, interfaz `GBASIODriver`), no a través de la red. No hay direcciones verificadas del equipo (party) en ningún juego.

## Enfoques

| Enfoque | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **A. Intercambio directo** | El cliente lee el Pokémon elegido de la memoria, el servidor coordina la oferta y la aceptación, y cada cliente escribe el recibido en su equipo | Tolera cualquier latencia; acotado | Solo intercambios; hay que verificar direcciones por juego; un error puede dañar la partida; sin evoluciones por intercambio ni registro en la Pokédex salvo que se programe |
| **B. Cable link por red** | Un `GBASIODriver` propio reenvía cada transferencia al otro cliente | Intercambios y combates con las reglas del juego | Esperando cada transferencia es inviable; agrupada por cuadro funcionó en la prueba |
| **C. Dos núcleos por equipo** | Cada cliente emula también al otro y por la red viajan solo las teclas, con retardo de entrada | El link es local y fiel; sirve para todo | Hay que intercambiar partidas completas y detectar desincronizaciones; el doble de CPU; el más grande |

## Resultado de la prueba (2026-12-26)

Prueba desechable, fuera del repositorio: dos núcleos libmgba con Pokémon Emerald en un proceso, unidos por un `GBASIODriver` propio. Se invoca `OpenLink` del juego en ambos y el contenido del cable llega con un retraso fijo.

- El juego hace **9 transferencias por cuadro** (8 palabras de orden y 1 suma de control).
- **Esperar la red en cada transferencia no sirve:** son 9 viajes de ida y vuelta por cuadro; con 100 ms de ida y vuelta, cerca de 1 cuadro por segundo (cálculo, no medición).
- **Agrupar las 8 palabras de un cuadro y entregarlas D cuadros tarde a los dos lados sí funciona.** Ambos ven exactamente lo mismo, cada uno recalcula la suma de control, y la emulación no se frena mientras el paquete ajeno llegue a tiempo.

| Retraso de ida | Saludo e intercambio de jugadores | Bloque de 200 bytes en cada sentido | Errores de enlace |
|---|---|---|---|
| 0 ms | 22 cuadros | 200/200 y 200/200 | ninguno |
| 100 ms | 34 cuadros | 200/200 y 200/200 | ninguno |
| 200 ms | 46 cuadros | 200/200 y 200/200 | ninguno |
| 500 ms | 82 cuadros | 200/200 y 200/200 | ninguno |

### Intercambio completo (mismo día, mismo montaje)

Dos Pokémon por lado creados con `CreateMon` y la pantalla de intercambio abierta directamente. Se recorrió elegir, confirmar, animación, guardado, reconexión y vuelta al menú, y se comprobó en memoria que los dos Pokémon elegidos cambiaron de partida y los otros no.

| Retraso de ida | Intercambio | Errores de enlace |
|---|---|---|
| 0, 100, 200 y 500 ms | completo en los cuatro | ninguno |

Lo que la implementación tiene que respetar:

- El juego **cierra y reabre el enlace** durante el intercambio (antes de la animación y después de guardar). Cada saludo nuevo (`0xB9A0`/`0x8FFF`) va sin retraso y vacía la cola de paquetes.
- Los dos núcleos deben emularse con la optimización de bucles de espera de mGBA desactivada (`IDLE_LOOP_IGNORE`).
- La sala de cable guarda cuántos jugadores hay antes de intercambiar; al saltársela, la prueba tuvo que escribir ese dato. Jugando normal lo hace el juego.

**Combates:** probados después (2026-12-27), ver el [plan del cable](../plans/2026-12-26-cable-virtual.md).

**No probado:** llegar al intercambio caminando por el Centro Pokémon; Pokémon que evolucionan al intercambiarse; Unbound (otro código de enlace); red real con variación de latencia o cortes; el saludo a través de la red (la prueba lo pasa al instante, así que cada cliente tendría que simularlo localmente).

## Recomendación

Una variante de **B**: cable link por red **agrupado por cuadro**, con el servidor reenviando un paquete pequeño por jugador y por cuadro. Sirve sin tocar la memoria de la partida. Pendiente antes de anunciarlo: un combate en Emerald y un intercambio en Unbound.

## Antes de cualquiera

- Copia de seguridad del `.sav` de ambos antes de empezar.
- Solo entre jugadores de la misma sala (mismo SHA-256) y con confirmación de los dos.
