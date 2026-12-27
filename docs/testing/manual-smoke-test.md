# Prueba manual del MVP

Esta guía levanta el servidor local y abre dos clientes en la misma computadora para revisar conexión, salas, chat y presencia. No requiere desplegar nada en Internet.

## Requisitos

- Linux x86-64 con pantalla gráfica.
- Go 1.24.
- Qt 6.8 con `Core`, `Gui`, `Widgets`, `Network`, `WebSockets`, `Multimedia` y `Test`.
- libmgba construida como biblioteca.
- Copias propias de la ROM base (SHA-256 `3d0c79f1627022e18765766f6cb5ea067f6b5bf7dca115552189ad65a5c3a8ac`) y del parche `.ups` de Unbound, o la ROM ya parcheada con SHA-256 `7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7`.

En la máquina de desarrollo actual (Debian 13 x86-64) las dependencias están así:

| Dependencia | Versión | Ubicación |
|---|---|---|
| g++ / CMake | 14.2 / 3.31 | paquetes del sistema |
| Go | 1.24.13 | `~/.local/opt/ppw-deps/go` (enlaces `go` y `gofmt` en `~/.local/bin`) |
| Qt | 6.8.0 (`Core`, `Gui`, `Widgets`, `Network`, `WebSockets`, `Multimedia`, `Test`) | `~/.local/opt/ppw-deps/qt` |
| libmgba | estática, commit `d77f1f6` | `~/.local/opt/ppw-deps/mgba` |
| Headers OpenGL | — | `~/.local/opt/ppw-deps/sysroot` |
| Docker | 26.1.5 (`docker.io`) | paquete del sistema; solo para la imagen de despliegue |

Las dependencias Go (incluido SQLite, vía `modernc.org/sqlite`) se descargan solas según `go.mod`. No instales herramientas bajo `/tmp`: en este equipo vive en memoria y se borra al reiniciar.

Para comprobar el servidor: `go test ./...` y `go test -race ./...` (la segunda tarda unos minutos por el cifrado de contraseñas).

En otro entorno, instala esas versiones y ajusta las rutas de los comandos.

## 1. Iniciar el servidor

En una terminal, desde la raíz del repositorio:

```bash
mkdir -p /tmp/ppw-manual
go run ./server/cmd/server -addr 127.0.0.1:8080 -db /tmp/ppw-manual/catalog.sqlite
```

Debe aparecer `servidor escuchando en 127.0.0.1:8080`. Mantén esa terminal abierta.

## 2. Compilar el cliente

Desde la raíz del repositorio:

```bash
D="$HOME/.local/opt/ppw-deps"
L=/usr/lib/x86_64-linux-gnu
cmake -S client -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$D/qt/6.8.0/gcc_64" -DMGBA_ROOT="$D/mgba" \
  -DOpenGL_GL_PREFERENCE=LEGACY \
  -DOPENGL_INCLUDE_DIR="$D/sysroot/usr/include" \
  -DOPENGL_gl_LIBRARY=$L/libGL.so.1 \
  -DOPENGL_opengl_LIBRARY=$L/libOpenGL.so.0 \
  -DOPENGL_glx_LIBRARY=$L/libGLX.so.0
cmake --build build -j4
ctest --test-dir build
```

## 3. Probar con dos clientes

Abre dos terminales gráficas en la raíz del repo y en cada una ejecuta:

```bash
PPW_SERVER_URL=ws://127.0.0.1:8080/ws ./build/ppw_client
```

Sin esa variable el cliente usa el servidor de Render (`wss://ppw-server-kexs.onrender.com/ws`).

En las dos ventanas (la app abre en **Cuenta**; al iniciar sesión pasa al **Menú principal** y desde cada pantalla se vuelve con **← Menú**):

1. Para cada ventana, pulsa **Crear cuenta**, escribe un nombre distinto y la misma contraseña en ambos campos. La contraseña debe tener entre 8 y 128 caracteres.
2. En una cuenta ya registrada, prueba una contraseña incorrecta: debe aparecer el error, la ventana debe quedar sin sesión y el botón volver a **Iniciar sesión**. Luego inicia sesión con la contraseña correcta; solo después debe aparecer **Desconectar** y habilitarse las salas.
3. En **Menú → ROM**, pulsa **Preparar ROM…** y elige tu ROM base y luego el parche `.ups`. La UI debe confirmar el hash y arrancar el juego sin modificar los originales; una base distinta debe rechazarse. Si ya tienes la ROM parcheada, **Abrir ROM…** hace la misma verificación.
4. Si ya existe una cuenta, inicia sesión con nombre y contraseña. Al cargar la ROM se vuelve al menú con un aviso.
   Dentro de una sala, la lista junto al juego muestra a todos; el chat avisa quién entra y sale, y al pulsar un jugador aparecen **Intercambiar** y **Combate**.
5. En la primera, abre **Menú → Salas** y pulsa **Crear mundo**. La ventana entra a la sala y pasa a **Juego**.
6. En la segunda, abre **Menú → Salas**. Si la lista no la muestra, pulsa **Actualizar**; después haz doble clic en ella.
7. En **Mis salas**, confirma que la primera cuenta ve su sala propia y la segunda no. **Editar sala** y **Eliminar sala** deben estar disponibles solo para el propietario.
8. Cambia el nombre y el cupo desde **Mis salas**. Actualiza la lista en la segunda y confirma los cambios. El servidor no debe permitir bajar el cupo por debajo de los jugadores presentes.
9. Crea una sala temporal, selecciónala y elimínala como su creador. Debe desaparecer de ambas listas y notificar a quienes estén dentro.
10. Intenta crear o renombrar una sala con el mismo nombre que otra, cambiando solo mayúsculas/minúsculas. El servidor debe rechazarlo con un mensaje claro.
11. Escribe un mensaje en **Chat** (o en el chat al costado del juego); debe verse desde ambas ventanas.
12. Haz clic sobre la imagen del juego para darle foco (el borde se pone coral). En el chat, **Enter** envía y **Esc** cancela; ambos devuelven el teclado al juego. Controles: flechas, `Z` = A, `X` = B, `Enter` = Start, `Backspace` = Select, `A` = L y `S` = R.
13. Continúa ambas partidas hasta el mismo mapa. Cada ventana debe mostrar el avatar del otro jugador; en mapas distintos no debe dibujarlo.
14. Usa la opción de guardar dentro del juego, cierra el cliente y vuelve a abrir la misma ROM con la misma cuenta. El avance debe reaparecer. Cada cuenta debe conservar su propia partida.
15. Con ambos en el mismo mapa, camina (manteniendo B) y corre (sin B) en las cuatro direcciones: en la otra ventana el avatar debe mover las piernas, desplazarse de forma continua y quedarse quieto al detenerte.
16. Si tu partida tiene bicicleta, Surf o caña, repite con cada una: debe verse el vehículo o la montura correspondiente y avanzar al mismo ritmo, sin saltos ni retrasos.
17. Cada personaje debe llevar su nombre de usuario sobre la cabeza, también el propio, y el nombre debe seguirlo al moverse. Durante un combate el propio no se muestra.
    Con el otro jugador quieto en pantalla, camina y corre: el otro no debe desplazarse respecto del mapa.
18. Cierra una ventana. El otro jugador debe desaparecer; si se interrumpe la conexión, la ventana debe reintentar y volver a entrar a la sala.

## Sonido, sala y moderación

- Se oye la música y los efectos sin cortes; **Sonido: no** los apaga.
- Con el chat en **Sala**, el mensaje no llega a quien está fuera.
- El dueño silencia a otro (deja de poder escribir en la sala), le quita el silencio y lo expulsa (sale de la sala y no puede volver).

## Alcance de la prueba

La UI prepara (UPS) o abre la ROM resultante y la verifica. Los dos clientes locales prueban el flujo funcional, pero no sustituyen la validación desde dos redes distintas.

## Desde dos redes

Cada equipo ejecuta `./build/ppw_client` sin `PPW_SERVER_URL`, así usa el servidor de Render. Crear dos cuentas, cargar la misma ROM, crear y entrar a una sala, y repetir los pasos de chat, movimiento, reconexión y guardado. Si la primera conexión tarda, el servidor estaba dormido. Si aparece "demasiados intentos" sin haber fallado ninguno, anotarlo: el límite debe ser por jugador.

## Varios juegos

1. En una ventana carga Unbound y crea una sala; en otra carga Emerald y crea la suya.
2. En **Salas**, cada una debe mostrar su juego. La del otro juego no deja entrar y el botón dice qué ROM necesita.
3. Carga la ROM que pide: la ventana sale de su sala anterior y ahora puede entrar.

## Cable virtual (Emerald)

1. Con dos clientes en la misma sala y la ROM Emerald, pulsar al otro jugador → **Intercambiar** → **Aceptar**. Debe aparecer «Cable conectado» en los dos.
2. Subir al Centro Pokémon con ambos personajes, hacer un intercambio completo y comprobar que los Pokémon cambiaron de partida.
3. Pulsar **Desconectar**: el otro cliente debe avisarlo.
4. Repetir y cerrar una ventana a mitad: la otra debe avisar y ofrecer **Reiniciar juego**.
5. Comprobar que en la carpeta de partidas hay copias `.sav.cable.*`, como máximo 5.

## Desde cualquier lugar (Emerald)

0. Hacerlo en Emerald y en Unbound. Anotar el contenido de la mochila: tras el combate debe ser el mismo.
1. Con los dos caminando por el mapa, **Intercambiar** y **Aceptar**: debe abrirse el menú de intercambio en ambos. Cancelar y comprobar que vuelven al mismo sitio y pueden caminar y abrir el menú.
2. Repetir completando un intercambio, guardar, cerrar y reabrir. Repetir cerrando **sin** guardar: el personaje debe reaparecer donde estaba.
3. **Combate:** debe empezar solo y, al terminar, el equipo queda como antes.
4. Invitar mientras el otro está en un menú o un combate: no empieza hasta que pueda caminar.

