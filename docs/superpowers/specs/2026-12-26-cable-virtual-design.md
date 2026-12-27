# Cable virtual: intercambios entre dos jugadores

**Estado:** Aprobado · **Fecha:** 2026-12-26 · Parte de la [investigación y la prueba](2026-12-26-intercambios-y-combates.md)

## Para qué

Que dos amigos de una sala intercambien Pokémon como lo harían con dos GBA y un cable, usando las reglas del propio juego.

**Objetivos**
- Intercambio en Emerald entre dos jugadores de la misma sala, desde ordenadores distintos.
- La aplicación no escribe en la memoria de la partida: lo hace el juego.
- Ninguna partida se pierde sin posibilidad de recuperarla.

**Fuera de esta versión**
- Combates (el cable no lo impide; se habilitan cuando se hayan probado).
- Unbound, hasta comprobar que su intercambio por cable funciona.
- Abrir la pantalla de intercambio sin ir al Centro Pokémon.
- Más de dos jugadores por cable.

**Lo que haría fracasar la función:** una partida dañada, o un juego congelado sin forma de salir.

## Enfoques considerados

| Enfoque | A favor | En contra |
|---|---|---|
| Escribir el Pokémon en memoria | Tolera cualquier latencia | Direcciones por juego, solo intercambios, riesgo para la partida |
| **Cable virtual por paquetes (elegido)** | Reglas del juego, sin tocar la partida, sirve para combates | Exige llegar al Centro Pokémon; hay que reproducir el cable con fidelidad |
| Dos emuladores en cada equipo, enviando teclas | Enlace exacto | Intercambiar partidas enteras, doble CPU, detectar desincronizaciones |

## Qué ve el jugador

1. En la lista de la sala pulsa un nombre → **Intercambiar**.
2. El otro recibe «Ash quiere conectar el cable» con **Aceptar** y **Rechazar**.
3. Al aceptar, ambos ven una barra sobre el juego: «Cable conectado con Misty — ve al Centro Pokémon» y el botón **Desconectar**.
4. Cada uno sube al Centro Pokémon de su juego y hace el intercambio como en la consola.
5. Al terminar pulsa **Desconectar**.

```
┌ Cable conectado con Misty · 80 ms ──────── [Desconectar] ┐
│                        (juego)                           │
└──────────────────────────────────────────────────────────┘
```

## Cómo funciona

El juego transmite en ciclos de 9 transferencias por cuadro: 8 palabras de orden y 1 suma de control. El cable virtual junta las 8 palabras de cada cuadro en un paquete numerado y entrega el paquete *n* de **los dos** jugadores en el cuadro *n + D*. Así ambos ven exactamente lo mismo y la suma la calcula cada lado.

- **D** se fija al conectar a partir de la latencia medida (ida más variación, más 2 cuadros de margen; entre 2 y 60).
- Si el paquete del otro no ha llegado, el juego **espera**. Pasados 5 s, se corta el cable.
- El **saludo** (`0xB9A0`/`0x8FFF`) no se retrasa: cada cliente lo representa localmente cuando sabe que los dos juegos están saludando. El juego reabre el enlace durante el intercambio, así que cada saludo nuevo vacía la cola.
- Mientras el cable está conectado se desactiva en mGBA la optimización de bucles de espera.
- Quien invita es el jugador principal (id 0); el invitado, el secundario.

### Piezas

| Pieza | Responsabilidad |
|---|---|
| `client/link/link_pipe` | Lógica de paquetes: saludo, numeración, retraso, suma, espera. Sin red ni emulador, probada sola |
| `client/emulator/link_cable` | `GBASIODriver` que conecta `link_pipe` con el núcleo |
| `client/networking` | Mensajes del cable |
| `server/link` | Parejas conectadas y reenvío; no interpreta los datos |
| `main_window` | Invitación, barra del cable y avisos |

### Protocolo

| Mensaje | Dirección | Contenido |
|---|---|---|
| `LINK_INVITE` / `LINK_INVITATION` | cliente → servidor → invitado | jugador |
| `LINK_RESPOND` | invitado → servidor | aceptar o rechazar |
| `LINK_OPENED` | servidor → ambos | compañero y papel |
| `LINK_DATA` | reenvío entre los dos | número de paquete y palabras, o estado del saludo |
| `LINK_PING` / `LINK_PONG` | entre los dos | medir latencia |
| `LINK_CLOSED` | servidor → ambos | motivo |

- El servidor solo conecta jugadores de la **misma sala** (misma ROM verificada), una pareja a la vez por jugador, y cierra el cable si uno sale, es expulsado o se desconecta.
- La invitación caduca a los 30 s.
- Sube `ProtocolVersion` a 2; no se puede invitar a un cliente anterior.
- El reenvío no debe hacerse con el candado global del servidor: hoy `enqueue` se bloquea si el destinatario va lento.

## Seguridad de las partidas

- Antes de conectar, cada cliente copia su `.sav` (se conservan las últimas 5 copias).
- Cerrar la aplicación con el cable conectado pide confirmación.
- Si el cable se corta, el juego muestra su propio error de comunicación; la aplicación ofrece reiniciar el juego.
- **Riesgo que no se elimina:** un corte justo mientras el juego guarda puede dejar un Pokémon duplicado o perdido, como al arrancar el cable de una GBA. La copia permite restaurar, y restaurar solo un lado duplica un Pokémon; la aplicación lo advierte antes.

Ajustes al implementarlo: el retraso lo calcula quien invita y se lo envía al otro (los dos deben usar el mismo), y las copias se llaman `<partida>.sav.cable.<marca de tiempo>`, aparte de las que ya se hacían al cargar la ROM.

## Qué juegos

El manifiesto de cada juego declara `link: true` solo cuando su intercambio se ha probado. En los demás, **Intercambiar** sigue deshabilitado. **Combate** sigue deshabilitado en todos.

## Prueba con dos programas independientes (2026-12-26)

Un proceso por jugador, cada uno con su núcleo y su reloj, unidos por un socket con retraso y variación simulados. Intercambio completo (hasta guardar y volver al menú) con Emerald:

| Ida (variación) | D | Errores de enlace | Cuadros por segundo |
|---|---|---|---|
| 0 ms | 2 | ninguno | 59,7 |
| 100 ms (±30) | 10 | ninguno | 59,6–59,7 |
| 200 ms (±60) | 18 | ninguno | 59,4–59,7 |
| 500 ms (±100) | 38 | ninguno | 59,1–59,7 |

Quedó demostrado cómo hacer lo que antes era incierto:

- **Secundario:** el driver genera sus transferencias con un temporizador propio: una por cuadro durante el saludo; con el enlace establecido, 9 por cuadro separadas 19200 ciclos, empezando 3 cuadros después del aviso de arranque.
- **Saludo:** cada lado reenvía su palabra y el otro la representa. La palabra de arranque (`0x8FFF`) viaja **solo** como aviso de arranque; repetirla como saludo desplaza al secundario una transferencia.
- **Cierre del enlace:** se detecta cuando el juego quita la interrupción serie o cambia de modo; ahí se vacía la cola.

Obligaciones nuevas:

- **D** incluye la variación: `ceil((ida + variación) / 16,7) + 2`.
- **Desconectar** solo corta cuando el otro ya no está usando el enlace o confirma; si un lado se va antes, el otro se queda sin datos.
- La espera no puede bloquear la interfaz: se comprueba antes de avanzar el cuadro.

## Riesgos sin resolver

- La red real a través de Render (TCP, cortes, picos de latencia).
- Un corte mientras el juego guarda.
- La prueba abrió la pantalla de intercambio directamente; falta el camino por el Centro Pokémon.

## Orden de construcción

1. Prueba con dos procesos independientes (desechable).
2. `link_pipe` con sus pruebas.
3. Servidor y protocolo con sus pruebas.
4. Driver e interfaz.
5. Intercambio entre dos redes reales.

## Decisiones tomadas sin consultar

Se pueden cambiar al revisar: copia automática de las 5 últimas partidas, corte a los 5 s sin datos, invitación de 30 s, el invitador es el principal, y Unbound deshabilitado hasta probarlo.
