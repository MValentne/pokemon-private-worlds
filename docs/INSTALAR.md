# Instalar y jugar

Los tres paquetes están en el [último release](https://github.com/MValentne/pokemon-private-worlds/releases/latest). No hace falta cuenta de GitHub.

## Windows 10 u 11

**[⬇ Descargar PokemonPrivateWorlds-Setup.exe](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds-Setup.exe)**

1. Abre el archivo descargado.
2. Windows puede mostrar **«Windows protegió su PC»**, porque el instalador no está firmado. Pulsa **Más información** y después **Ejecutar de todas formas**. Si el navegador avisa al descargar, elige **Conservar**.
3. Pulsa **Siguiente** hasta terminar. No pide permisos de administrador.

## Mac

**[⬇ Descargar PokemonPrivateWorlds.dmg](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds.dmg)**

1. Abre el `.dmg` y arrastra la aplicación a **Aplicaciones**.
2. Ábrela. macOS la bloqueará porque no está firmada por Apple: entra en **Ajustes del Sistema → Privacidad y seguridad** y pulsa **Abrir igualmente**.

## Linux

**[⬇ Descargar PokemonPrivateWorlds-x86_64.AppImage](https://github.com/MValentne/pokemon-private-worlds/releases/latest/download/PokemonPrivateWorlds-x86_64.AppImage)**

Da permiso de ejecución al archivo (clic derecho → Propiedades → Permisos) y ábrelo con doble clic. Si no abre, instala `libfuse2`.

## Preparar tu juego

El programa **no incluye juegos**. Necesitas tus propios archivos:

- **Pokémon Unbound:** la ROM base (`.gba`) y el parche (`.ups`).
- **Pokémon Emerald:** la ROM original (USA, Europe).

Todos los jugadores de una sala necesitan exactamente la misma versión.

## Jugar

1. **Crear cuenta** (la primera vez). La conexión puede tardar un minuto si el servidor estaba dormido.
2. **ROM → Preparar ROM…** y elige la ROM base y luego el parche. Si ya tienes la ROM lista, usa **Abrir ROM…**.
3. **Salas:** crea un mundo o haz doble clic en el de un amigo.
4. Haz clic en la imagen del juego para jugar.

| Tecla | Botón |
|---|---|
| Flechas | Moverse |
| `Z` | A |
| `X` | B |
| `Enter` | Start |
| `Retroceso` | Select |
| `A` / `S` | L / R |

Guarda **desde el menú del juego** antes de cerrar.

## En la sala

- El chat puede ser **Global** (todos) o **Sala** (solo quienes están contigo).
- Quien creó la sala puede pulsar a un jugador de la lista para **silenciarlo** en el chat de sala o **expulsarlo**.
- **Sonido: sí / no** está arriba de la pantalla de juego.

## Intercambiar Pokémon

En **Emerald** y en **Unbound** (este desde la versión 0.5.1). No hace falta ir al Centro Pokémon:

1. En la lista de la sala, pulsa a tu amigo y elige **Intercambiar**. Tu amigo pulsa **Aceptar**.
2. En cuanto los dos puedan caminar libremente (sin menús, diálogos ni combates), se abre solo el menú de intercambio.
3. Al salir de él vuelven al mapa y el cable se desconecta solo.

Con las versiones 0.3.0 y 0.4.0 hay que subir los dos al Centro Pokémon e intercambiar como en la consola.

**Con las versiones 0.5.0 y 0.5.1, guarda desde el menú del juego al terminar un intercambio o un combate, antes de cerrar.** Si no, al reabrir apareces en otro lugar. Está corregido en la 0.5.2.

No cierres el programa ni pulses **Desconectar** mientras el juego está intercambiando o guardando.

Antes de conectar el cable se copia tu partida (se guardan las últimas 5 copias). Para restaurar una, cierra el programa, entra en la carpeta `saves` (en Windows, `%APPDATA%\Pokemon Private Worlds\saves`), aparta el archivo `.sav` y quítale a la copia el final `.cable.` y el número. **Habla antes con tu amigo:** si solo uno restaura su copia, el Pokémon intercambiado queda duplicado o perdido.

## Combatir

**No combatas con la versión 0.5.0: al terminar vacía la mochila.** Actualiza antes a la última versión. Si ya te pasó y no quieres perder los objetos, restaura la copia de la partida como se explica arriba.

En **Emerald** y **Unbound**. Igual que intercambiar: pulsa a tu amigo y elige **Combate**. Cuando los dos puedan caminar libremente empieza el combate individual, con los equipos curados; al terminar, el equipo queda como estaba antes y vuelven al mapa. En la 0.4.0 hay que entrar al Coliseo desde el Centro Pokémon. **Unbound guarda la partida solo al terminar el combate**, como hacía el juego original.

## Preguntas frecuentes

- **«No se reconoce mi cuenta».** Las cuentas creadas antes del 27 de diciembre de 2026 se perdieron al cambiar de base de datos. Créala otra vez **con el mismo nombre** y recuperarás tu partida, que está guardada en tu equipo. Desde entonces se conservan.
- **Tarda en conectar.** El servidor gratuito se duerme si nadie lo usa; la primera conexión puede tardar un minuto.
- **Actualizar.** El menú avisa cuando hay una versión nueva. Descárgala e instala encima; no se pierden las partidas.
- **Desinstalar.** En Windows, desde *Configuración → Aplicaciones*; las partidas quedan en `%APPDATA%\Pokemon Private Worlds`.
