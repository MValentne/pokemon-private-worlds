# Instalar y jugar

Los tres paquetes están en el [último release](https://github.com/MValentne/pokemon-private-worlds/releases/latest). No hace falta cuenta de GitHub.

## Windows 10 u 11

**[Descargar PokemonPrivateWorlds-Setup.exe](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds-Setup.exe)**

1. Abre el archivo descargado.
2. Windows puede mostrar **«Windows protegió su PC»**, porque el instalador no está firmado. Pulsa **Más información** y después **Ejecutar de todas formas**. Si el navegador avisa al descargar, elige **Conservar**.
3. Pulsa **Siguiente** hasta terminar. No pide permisos de administrador.

## Mac (macOS 12 o posterior)

**[Descargar PokemonPrivateWorlds.dmg](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds.dmg)**

1. Abre el `.dmg` y arrastra la aplicación a **Aplicaciones**.
2. Ábrela. macOS la bloqueará porque no está firmada por Apple: entra en **Ajustes del Sistema → Privacidad y seguridad** y pulsa **Abrir igualmente**.

## Linux

**[Descargar PokemonPrivateWorlds-x86_64.AppImage](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds-x86_64.AppImage)**

Da permiso de ejecución al archivo (clic derecho → Propiedades → Permisos) y ábrelo con doble clic. Si no abre, instala `libfuse2`.

## Tu juego

El programa no incluye juegos. Necesitas el archivo `.gba` ya listo para jugar (la lista está en **ROM → Ver ROMs soportados**). Todos los jugadores de una sala necesitan exactamente la misma versión.

## Jugar

1. **Crear cuenta** (la primera vez). La conexión puede tardar un minuto si el servidor estaba dormido.
2. **ROM → Abrir ROM…** y elige tu archivo `.gba`.
3. **Salas:** crea una o haz doble clic en la de un amigo.
4. Haz clic en la imagen del juego para jugar.

| Tecla | Botón |
|---|---|
| Flechas | Moverse |
| `Z` | A |
| `X` | B |
| `Enter` | Start |
| `Retroceso` | Select |
| `A` / `S` | L / R |
| `T` | Abrir el chat (`Esc` vuelve al juego) |

Se pueden cambiar con el botón **Controles**.

También puedes usar toda la aplicación sin ratón: flechas para moverte, `Enter` para elegir y `Esc` para volver. Jugando, `Esc` salta a los botones y otra vez `Esc` vuelve al juego.

Guarda **desde el menú del juego** antes de cerrar.

## En la sala

- El chat puede ser **Global** (todos) o **Sala** (solo quienes están contigo).
- Quien creó la sala puede pulsar a un jugador de la lista para **silenciarlo** en el chat de sala o **expulsarlo**.
- **Sonido: sí / no** está arriba de la pantalla de juego.

## Intercambiar Pokémon

Funciona en Emerald, Unbound y Radical Red, y no hace falta ir al Centro Pokémon:

1. En la lista de la sala, pulsa a tu amigo y elige **Intercambiar**. Tu amigo pulsa **Aceptar**.
2. En cuanto los dos puedan caminar libremente (sin menús, diálogos ni combates), se abre solo el menú de intercambio.
3. Al salir de él vuelven al mapa y el cable se desconecta solo.

No cierres el programa ni pulses **Desconectar** mientras el juego está intercambiando o guardando.

Antes de conectar el cable se copia tu partida (se guardan las últimas 5 copias). Para restaurar una, cierra el programa, entra en la carpeta `saves` (en Windows, `%APPDATA%\Pokemon Private Worlds\saves`), aparta el archivo `.sav` y quítale a la copia el final `.cable.` y el número. **Habla antes con tu amigo:** si solo uno restaura su copia, el Pokémon intercambiado queda duplicado o perdido.

## Combatir

Funciona en Emerald, Unbound y Radical Red. Pulsa a tu amigo y elige **Combate**. Cuando los dos puedan caminar libremente empieza un combate individual, con los equipos curados. Al terminar, cada equipo queda como estaba y vuelven al mapa.

Unbound y Radical Red guardan la partida solos al terminar el combate, como el juego original.

## Preguntas frecuentes

- **«No se reconoce mi cuenta».** Las cuentas creadas antes del 27 de diciembre de 2026 se perdieron al cambiar de base de datos. Créala otra vez **con el mismo nombre** y recuperarás tu partida, que está guardada en tu equipo. Desde entonces se conservan.
- **Tarda en conectar.** El servidor gratuito se duerme si nadie lo usa; la primera conexión puede tardar un minuto.
- **Vengo de la 0.5.0 o la 0.5.1.** Actualiza antes de intercambiar o combatir. En la 0.5.0, al terminar un combate se vaciaba la mochila; para recuperar los objetos, restaura la copia de tu partida. En las dos, si cerrabas sin guardar después, aparecías en otro lugar.
- **Actualizar.** El menú avisa cuando hay una versión nueva. Pulsa **Actualizar ahora**: en Windows y en la AppImage de Linux se instala sola; en Mac se abre el `.dmg` para arrastrar la aplicación. No se pierden las partidas.
- **Desinstalar.** En Windows, desde *Configuración → Aplicaciones*; las partidas quedan en `%APPDATA%\Pokemon Private Worlds`.
