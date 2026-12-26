# Intercambios y combates — propuesta

**Estado:** Propuesta sin aprobar · **Fecha:** 2026-12-26

## Qué hay hoy

Las opciones **Intercambiar** y **Combate** figuran deshabilitadas. libmgba trae la emulación del cable link entre núcleos de un mismo proceso (`src/gba/sio/lockstep.c`, interfaz `GBASIODriver`), no a través de la red. No hay direcciones verificadas del equipo (party) en ningún juego.

## Enfoques

| Enfoque | Cómo funciona | A favor | En contra |
|---|---|---|---|
| **A. Intercambio directo** | El cliente lee el Pokémon elegido de la memoria, el servidor coordina la oferta y la aceptación, y cada cliente escribe el recibido en su equipo | Tolera cualquier latencia; acotado | Solo intercambios; hay que verificar direcciones por juego; un error puede dañar la partida; sin evoluciones por intercambio ni registro en la Pokédex salvo que se programe |
| **B. Cable link por red** | Un `GBASIODriver` propio reenvía cada transferencia al otro cliente | Intercambios y combates con las reglas del juego | Cada transferencia espera un viaje de red; no está demostrado que los juegos lo toleren |
| **C. Dos núcleos por equipo** | Cada cliente emula también al otro y por la red viajan solo las teclas, con retardo de entrada | El link es local y fiel; sirve para todo | Hay que intercambiar partidas completas y detectar desincronizaciones; el doble de CPU; el más grande |

## Recomendación

1. **Prueba corta (spike) de B** en una red local con latencia simulada: si el juego completa un intercambio con 100–200 ms, B sirve para las dos cosas.
2. Si no lo tolera, **A para intercambios** y decidir aparte si los combates justifican C.

## Antes de cualquiera

- Copia de seguridad del `.sav` de ambos antes de empezar.
- Solo entre jugadores de la misma sala (mismo SHA-256) y con confirmación de los dos.
