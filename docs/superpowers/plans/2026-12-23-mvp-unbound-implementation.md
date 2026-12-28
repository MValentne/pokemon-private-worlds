# MVP Unbound — Plan de implementación

> **Estado:** En curso · **Actualizado:** 2026-12-28 · **Punto de entrada para agentes:** `AGENTS.md`
> **Spec:** `docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md` · **Informe base:** `docs/spec/Pokemon Private Worlds.md`  
> **Ejecución:** `executing-plans` (inline) o `subagent-driven-development`. TDD en cada tarea: test rojo → implementación → test verde → commit. Marcar `- [x]` al completar.

**Goal:** Que dos jugadores en redes distintas se conecten a un servicio central, entren a una sala pública de Pokémon Unbound con el mismo SHA-256, chateen y se vean moverse en el mismo mapa, conservando partidas individuales.

**Architecture:** Cliente C++/Qt 6 con libmgba embebido; servidor Go con WebSocket + SQLite (Postgres en el servidor público); adaptador de Unbound que traduce memoria del core a un `GameState` común. El servidor nunca conoce direcciones de memoria.

**Tech Stack:** Go 1.24 (`gopkg.in/yaml.v3`, `modernc.org/sqlite`, `jackc/pgx`, `gorilla/websocket`), C++17, Qt 6, libmgba (MPL-2.0), CMake, `go test` / Qt Test.

## Estado actual

| Tarea | Estado | Issue | Depende de |
|---|---|---|---|
| Fase 0 — investigación (hashes, memoria, licencias, hosting) | **Completada** (empírica con ROM local del usuario; facing/movement del avatar pendiente de profundizar) | #1 | — |
| Task 1 — manifiesto y SHA-256 | **Completada** | #5 | — |
| Task 2 — servicio central, salas y chat | **Completada** | #3, #4 | Task 1 |
| Task 3 — cliente Qt 6 + libmgba | **Completada** | #2 | Task 1 |
| Task 4 — adaptador Unbound | **Completada** | #1, #6 | Tasks 1, 3 y Fase 0 |
| Task 5 — presencia y marcadores remotos | **Probada manualmente con dos clientes locales** (sprites por género; orientación y movimiento visual; moto, surf, pesca y personaje femenino probados el 2026-12-28) | #6 | Tasks 2, 4 |
| Task 6 — guardados, backups y despliegue | **Completada** (imagen construida y probada en local) | #2, #3 | Tasks 2, 3 |
| Task 7 — integración Qt de red, salas, chat y presencia | **Compilada; `ctest` 5/5; flujo local de dos clientes confirmado** | nueva | Tasks 2–5 |

**Qué existe hoy:** servidor Go con WebSocket, catálogo, salas con propietario persistente, nombres únicos por servidor, edición y eliminación autorizadas, chat; cliente Qt con cuentas protegidas por contraseña, listado/creación/entrada de salas, y gestión de salas propias en Configuración, chat global, verificación del SHA-256 resultante, emulación con teclado y presencia; `UnboundAdapter`, interpolación y avatar pixelado propio provisional. La interfaz acepta una ROM que coincida con el manifiesto; no parchea. El cliente usa por defecto el servidor de prueba en Render; la sala muestra la lista de jugadores. El guardado individual está comprobado en Emerald y Unbound y el servidor público conserva cuentas y salas. **Pendiente: la prueba entre dos personas desde redes distintas y probar los instaladores en equipos reales.**

## Revisión del plan original y siguientes iteraciones

Comparación del 2026-12-27 con los criterios de éxito del informe (§17). «Probado» significa usado de verdad, no solo cubierto por pruebas automáticas.

| Criterio del informe | Estado | Falta |
|---|---|---|
| 1. Descargar e instalar el cliente | Instaladores publicados para Windows, Linux y macOS (0.5.0) | Probarlos en equipos reales |
| 2. Conectar al servicio público | Cumplido (cliente local contra Render) | — |
| 3–5. Ver mundos, crear uno y unirse | Cumplido en local | Repetirlo con dos redes |
| 6. Misma versión del juego | Cumplido: se compara el SHA-256 | — |
| 7. Chat global | Cumplido en local | Repetirlo con dos redes |
| 8. Partida propia de cada jugador | Comprobado en Emerald y Unbound: guardar desde el menú, cerrar y reabrir | — |
| 9. Verse en el mismo mapa | Probado con dos clientes locales | Dos redes |
| 10. Servicio disponible sin jugadores | Parcial: Render gratis duerme y despierta en cerca de un minuto; los datos se conservan | Aceptado para no gastar ([ADR 003](../../architecture/003-hosting.md)) |

| Fuera del criterio (§13) | Estado |
|---|---|
| Reconexión automática (P1) | Hecha: reintenta, vuelve a autenticar y regresa a la sala |
| Chat por sala (P1) | Hecho, con silenciar y expulsar |
| Intercambios y combates (P2) | Hechos en Emerald y Unbound; sin probar entre dos jugadores reales |
| Varios juegos (P2) | Unbound y Emerald |
| Amigos, invitaciones, salas privadas, eventos (P3) | Sin hacer |

Diferencias con el plan original:
- Hay cuentas con contraseña; el informe no las exigía para el MVP (las salas siguen sin contraseña).
- El cliente no descarga parches ni dependencias (Fase 4): cada jugador aporta su ROM y su parche.
- El historial del chat no se guarda en la base: se pierde al reiniciar el servidor.

### Iteración A — cerrar estado de juego y presencia de Unbound

**Objetivo:** que el marcador remoto represente orientación y movimiento del avatar con evidencia reproducible y se mantenga alineado en el mapa.

- Reanudar la investigación con una partida propia que llegue al overworld; documentar direcciones y evidencia de `facingDirection`/`movementActionId` en `docs/reverse-engineering/unbound.md` solo después de verificarlas.
- Añadir fixtures y tests para quieto, cuatro direcciones, transición de mapa/warp y jugador en mapa distinto.
- Reemplazar el cuadro de color por un avatar de arte propio o con licencia compatible; mantener una representación legible cuando no exista un recurso apropiado.
- Validar manualmente ambas instancias en el mismo mapa, tras moverse y al cambiar de mapa.

**Criterio de cierre:** la orientación/estado enviados coinciden con el juego en una secuencia repetible, los clientes dibujan al otro jugador en el lugar correcto y lo ocultan al cambiar de mapa. Si no se dispone de una partida válida, el bloqueo y el archivo/dato necesario se registran sin inventar direcciones.

**Avance parcial (2026-12-23):** el adaptador conserva la última dirección de entrada para representar orientación provisional al quedar idle y el bloque plano se sustituyó por un avatar pixelado original con color por jugador. Esto mejora la representación, pero no verifica el facing del juego. La carpeta local `~/Games/Pokemon Private Worlds/saves/` está vacía; completar la comprobación empírica requiere una partida guardada propia que llegue al overworld.

### Iteración B — guardados individuales de verdad

**Objetivo:** conservar la partida normal de cada usuario entre cierres, con rutas separadas y recuperación segura.

- Inspeccionar la API de mGBA para cargar/extraer el save de cartucho SRAM/Flash y separarlo de los save states de emulación.
- Definir rutas locales por ROM y perfil/jugador; abrir el save con la API de cartucho de mGBA, distinta de save states.
- Crear backup del `.sav` previo antes de asociarlo al core y cerrar/unmapear el save de mGBA al salir o cambiar de ROM.
- Manejar errores de permisos, archivo vacío y cierre inesperado sin sustituir el archivo previo.
- Añadir tests con fixtures sintéticos y una prueba manual que confirme que dos clientes pueden guardar/reabrir avances diferentes.

**Criterio de cierre:** dos perfiles conservan saves independientes después de cerrar y reabrir; un error no reemplaza el último save válido y deja un mensaje accionable.

**Avance parcial (2026-12-24):** el cliente ahora asocia `mCoreLoadSaveFile` a un archivo bajo los datos locales de la aplicación, con perfil derivado del nombre local y hash del paquete; crea backup del save existente y descarga el core al cerrar/cambiar ROM para que mGBA cierre el VFile. Además se añadió `validateSaveFile` en `client/application/saves.{h,cpp}` para rechazar `.sav` vacíos, no regulares o mayores a 256 KB y evitar crear directorios vacíos en `EmulatorCore::loadROM`; `ctest` pasó **5/5** (`saves_test` incluido). Falta la prueba manual de persistencia con un save creado dentro del juego.

### Iteración C — flujo de paquete aportado por el usuario

**Objetivo:** llevar al usuario desde sus archivos locales hasta una ROM resultante verificada, sin alojar archivos de juego en el repo.

- Crear un flujo de UI que seleccione ROM base y parche local, soporte el formato UPS del parche local de Unbound (sin quitar el soporte IPS ya existente) y verifique hashes base y resultante antes de habilitar la emulación/sala. Validar el algoritmo UPS con fixtures sintéticos y reglas de hash del formato.
- Mostrar errores claros para formato, hash base, parche y salida; escribir la salida de forma atómica y no alterar el original.
- Aclarar qué metadatos y recursos pueden publicarse en un catálogo externo. No automatizar descargas hasta tener una fuente autorizada y límites de licencia documentados en `NOTICE.md`.
- Probar con fixtures sintéticos; la prueba con el juego real usa solo archivos que aporte el usuario.

**Avance parcial (2026-12-24):** `server/packages/manifest.go` (`ApplyPatch`) ahora detecta y aplica parches **UPS1** además de IPS, validando CRC32 de entrada, salida y parche, tamaños exactos, límites de asignación y escritura atómica; `go test ./server/packages/... -v` pasó **12/12** con Go 1.24.13. Pendiente integrar el flujo guiado en la UI Qt.

**Cerrada (2026-12-25):** `client/package-manager/patch.{h,cpp}` (`applyUPSPatch`) y el botón **Preparar ROM…** verifican el SHA-256 de la base, el CRC32 del parche/entrada/salida y el SHA-256 del resultado; escriben de forma atómica en los datos locales de la app, nunca sobre los originales, y cargan la ROM. `ctest` **7/7 PASS**. Probado manejando la UI real (plataforma `offscreen`) con la ROM base y el parche locales: el resultado coincide con `result_sha256`, el juego arranca y una base equivocada se rechaza. No se publica catálogo ni se automatizan descargas.

**Criterio de cierre:** el usuario puede preparar y verificar el paquete localmente, y un hash incorrecto nunca habilita cargar o entrar.

**Retirada (2026-12-27):** por decisión del dueño, el proyecto ya no prepara ROMs. Se quitaron **Preparar ROM…** y la aplicación de parches; la verificación SHA-256 se mantiene.

### Iteración D — beta remota y hosting

**Objetivo:** probar el criterio central del MVP desde dos redes.

- Construir la imagen del Dockerfile en un entorno con daemon y verificar persistencia de SQLite, apagado limpio y configuración por variables.
- Decidir hosting según ADR 003; configurar endpoint TLS/WSS y documentar despliegue, datos persistentes y recuperación.
- Ejecutar prueba de aceptación desde dos redes: catálogo, sala, hash, chat, movimiento, desconexión/reconexión y guardados independientes.
- Registrar resultados y corregir fallos de red antes de declarar el MVP listo.

**Avance parcial (2026-12-25):** imagen construida (12 MB) con Docker 26.1.5; cuenta y sala sobreviven a reiniciar y recrear el contenedor. Con `-p` el servidor rechaza todo WebSocket (`426`), así que la guía usa `--network host` y escucha en loopback. **Pendiente:** hosting y TLS, apagado limpio ante `SIGTERM`, configuración por variables, límite de autenticación por cliente detrás del proxy y la prueba desde dos redes.

**Estado (2026-12-27):** hechos el hosting con TLS (Render + Neon), el apagado limpio ante `SIGTERM` y el modo proxy con IP por jugador. **Falta:** la prueba de aceptación desde dos redes y comprobar en Render que jugadores con IP distinta tengan límites separados.

**Criterio de cierre:** clientes fuera de la LAN comparten catálogo y sala por WSS y completan el flujo anterior; la imagen se construye y los datos sobreviven reinicio.

### Iteración E — distribución de escritorio

**Objetivo:** acercarse al objetivo original multiplataforma después de estabilizar la beta Linux.

- Añadir builds reproducibles de Windows 10/11 y macOS junto al build Linux, incluyendo Qt, libmgba, recursos y licencias.
- Probar selección de archivos, controles, audio, guardados, certificados TLS y actualización en cada sistema.
- Publicar artefactos y una guía de instalación/versionado; ARM64 queda fuera salvo que se priorice aparte.

**Estado (2026-12-27):** paquetes para Windows, Linux y macOS publicados hasta la v0.5.2 desde GitHub Actions, con [guía de instalación](../../INSTALAR.md). **Falta:** probarlos en equipos reales.

**Criterio de cierre:** cada plataforma objetivo instala/arranca el cliente y completa una sesión de prueba con el mismo protocolo y hash.

### Iteración F — modos y animación de avatares remotos

**Objetivo:** que los jugadores remotos reflejen caminar/correr y estados de bicicleta/surf usando la ROM local idéntica de cada cliente.

- Extender `PLAYER_STATE_UPDATE` con `avatar_mode` opcional; el servidor lo reenvía sin interpretar el juego.
- Precargar variantes de ambos géneros desde la tabla local de Unbound; reconocer bicicleta/surf comparando el OBJ en OAM contra esas variantes.
- Representar correr mientras B y una dirección estén pulsados; mejorar el ciclo de pasos con evidencia del juego y no con direcciones inventadas.
- Probar walking/running/bike/surf en dos clientes con una partida local, y comprobar cambios de género, dirección, mapa y transiciones.

**Avance parcial (2026-12-24):** protocolo y atlas admiten `walk`, `run`, bicicleta Mach/Acro, surf y otros gráficos de campo; carrera usa un bob provisional y bicicleta/surf se detectan por similitud de píxeles. `cmake --build build` pasó y el test opcional `TestLoadAndClassifyModesFromLocalUnboundROM` pasó contra la ROM local aportada, cubriendo 56 combinaciones género/modo/dirección, detección de bici/surf y rechazo de falso positivo caminando. Falta una prueba de OAM con partida en overworld y verificar los ciclos animados en ejecución; no se requiere avanzar una partida para validar la carga/decodificación local.

**Avance (2026-12-25):** ciclos de pasos originales para caminar, correr, bicicleta y pesca, montura de surf, desplazamiento continuo entre casillas y cámara local suavizada. Verificado con dos emuladores sin interfaz para caminar y correr; bicicleta, surf y pesca solo dibujando remotos con la ROM local. **Falta:** prueba manual de bicicleta y surf en partida (velocidad y aspecto).

### Fuera de estas iteraciones del MVP

Chat por sala, lista de amigos, invitaciones, salas privadas, intercambios, combates y nuevos ROM hacks aparecen en el informe como P1–P3 o fases posteriores. Las cuentas con contraseña se incorporan al alcance por solicitud del dueño el 2026-12-24; el cierre de guardados, paquete, beta remota y distribución mantiene criterios propios.

**Orden propuesto:** A → B → C → D → E. A puede avanzar en paralelo con el diseño de rutas de B, pero B depende de confirmar la API de save SRAM; D depende del criterio de aceptación de red y del ciclo de guardado; E comienza después de estabilizar el cliente y sus rutas/recursos.

## Preparación del entorno

- Servidor: Go ≥ 1.24. Si no está instalado en el sistema, usar un toolchain portátil persistente (p. ej. `~/.local/opt/ppw-deps/go`, nunca `/tmp`) y anteponer su `bin` al `PATH`; no commitear binarios. Versiones y rutas de la máquina de desarrollo en `docs/testing/manual-smoke-test.md`.
- Cliente: CMake ≥ 3.16, compilador C++17, Qt 6 (`Core`, `Gui`, `Widgets`, `Network`, `WebSockets`, `Test`) y libmgba compilada como biblioteca; primera validación en Linux x86-64. Sin `sudo`, Qt 6 y libmgba pueden instalarse en un prefijo portátil (aqtinstall + `cmake -DLIBMGBA_ONLY=ON -DBUILD_STATIC=ON`), y los headers OpenGL de desarrollo pueden extraerse de `.deb` a un sysroot local; pasar `-DCMAKE_PREFIX_PATH`, `-DOPENGL_*` y `-DMGBA_ROOT` a CMake.
- El repo raíz contiene `go.mod` (`module github.com/MValentne/pokemon-private-worlds`). Comandos Go se ejecutan desde la raíz.
- Ningún test usa ROMs comerciales ni parches: usar fixtures de bytes y ROMs homebrew propias.

## Cómo retomar

1. Leer `AGENTS.md` y la tabla de **Estado actual**.
2. Elegir la primera tarea con dependencias satisfechas y estado `Pendiente`.
3. Ejecutar sus pasos en orden, con TDD; registrar cada `Ruling:` (desviación del plan) en **Registro de avances**.
4. Al terminar, actualizar la tabla de estado, tachar los pasos y añadir una línea fechada en **Registro de avances** dentro del mismo commit.

## Global Constraints

- Ningún archivo `.gba`, `.sav`, `.ips`, `.bps`, `.xdelta` ni asset protegido se commitea (ver `.gitignore`).
- El servidor no contiene direcciones de memoria de ningún juego.
- Toda sala exige coincidencia exacta de SHA-256 antes de iniciar la sesión; una sala fija su `package_version`, las actualizaciones crean un paquete nuevo.
- Salas públicas sin contraseña; cuentas persistentes con nombre y contraseña; rate limiting de autenticación y chat.
- La pestaña Configuración lista las salas de la cuenta creadora; permite renombrar, ajustar cupo y eliminar. El servidor comprueba propiedad; el cupo no puede bajar del número actual de jugadores y no se permiten nombres duplicados en el mismo servidor.
- Emulación local en cada cliente; partida y guardado individuales, con backup antes de sobrescribir.
- Windows 10/11, Linux y macOS x86-64 en la meta de distribución; el MVP valida primero Linux.
- Licencias de terceros y atribuciones en `NOTICE.md`; aviso de no afiliación en la UI.

## Review Focus

- **ROM distinta o corrupta:** si el SHA-256 no coincide con el manifiesto de la sala, el cliente bloquea el ingreso con un mensaje claro (Task 1, Task 3).
- **Direcciones de memoria de Unbound incorrectas:** el adaptador valida rangos y declara `valid: false` en vez de enviar coordenadas absurdas (Task 4).
- **Guardado sobrescrito o corrupto:** antes de cargar o guardar, crear backup con timestamp y validar tamaño/checksum (Task 3, Task 6).
- **Desconexión a mitad de sesión:** el servidor limpia presencia y el cliente reconecta y reanuncia su estado (Task 2, Task 5).
- **Abuso del chat público:** nombre inválido, mensaje demasiado largo o ráfaga de mensajes se rechazan sin desconectar a nadie más (Task 2).
- **Cambio de versión del paquete con jugadores conectados:** la sala mantiene su `package_version` fija; el cambio crea un paquete nuevo (Task 1, Task 2).

---

### Task 1: Manifiesto de paquete y verificación SHA-256

**Files:**
- Create: `go.mod` (si no existe), `server/packages/manifest.go`, `packages/manifests/unbound.yaml` (plantilla con `PENDIENTE` hasta Fase 0)
- Test: `server/packages/manifest_test.go`

**Interfaces:**
- Produces: `type Manifest struct { PackageID, PackageVersion, Platform string; ROM struct{ Filename, BaseSHA256, ResultSHA256 string }; Adapter struct{ ID, Version string }; Emulator struct{ Core, Version string }; Compatibility map[string]string }`, `func LoadManifest(data []byte) (Manifest, error)`, `func VerifySHA256(path, expected string) (bool, error)`, `func ApplyPatch(basePath, patchPath, outPath string) error`.

**Criterio de done:** los 4 tests pasan con `go test ./server/packages/... -v`, el manifiesto rechaza campos faltantes y `ApplyPatch` solo escribe la salida tras validar el hash de la ROM base.

- [x] **Step 1: Write the failing test**
  `TestLoadManifestRejectsMissingFields`, `TestVerifySHA256MatchesKnownContent`, `TestVerifySHA256RejectsDifferentContent`, `TestLoadManifestKeepsPackageVersionImmutable`, con archivo temporal de contenido conocido y su hash calculado en el test. Criterio: archivo de test creado y `go test` falla por símbolos no definidos.
- [x] **Step 2: Run test to verify it fails**
  Run: `go test ./server/packages/... -v` · Expected: FAIL (símbolos no definidos).
- [x] **Step 3: Implementar `LoadManifest`, `VerifySHA256` y `ApplyPatch`**
  YAML con validación de campos obligatorios; `ApplyPatch` aplica el parche en archivo temporal y solo tras verificar `BaseSHA256`. Criterio: `go build ./...` sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `go test ./server/packages/... -v` · Expected: PASS (4/4).
- [x] **Step 5: Commit**
  `git add go.mod go.sum server/packages packages/manifests && git commit -m "feat(packages): manifiesto versionado y verificación SHA-256"`

### Task 2: Servicio central — catálogo, salas y chat global

**Files:**
- Create: `server/cmd/server/main.go`, `server/api/ws.go`, `server/directory/rooms.go`, `server/chat/chat.go`, `server/persistence/sqlite.go`, `protocol/messages/messages.go`
- Test: `server/api/ws_test.go`, `server/chat/chat_test.go`, `server/directory/rooms_test.go`

**Interfaces:**
- Consumes: `Manifest` (Task 1).
- Produces: `type Envelope struct { Type string; Payload json.RawMessage }`; constantes `CONNECT`, `AUTH`, `GET_SERVERS`, `CREATE_ROOM`, `JOIN_ROOM`, `LEAVE_ROOM`, `PLAYER_STATE_UPDATE`, `PLAYER_JOINED`, `PLAYER_LEFT`, `CHAT_MESSAGE`, `CHAT_HISTORY`; `func NewRoom(name, packageID, packageVersion string, maxPlayers int) (*Room, error)`, `func (c *Chat) Post(user, text string) error`.

**Criterio de done:** los 5 tests pasan con `go test ./server/... -v` y un cliente WebSocket real puede crear/entrar/salir de una sala y recibir mensajes del chat.

- [x] **Step 1: Write the failing test**
  `TestCreateAndJoinPublicRoom`, `TestJoinRejectsWrongPackageHash`, `TestChatBroadcastsToAllClients`, `TestChatRateLimit`, `TestDisconnectRemovesPlayerFromRoom`. Criterio: archivos de test creados y `go test` falla.
- [x] **Step 2: Run test to verify it fails**
  Run: `go test ./server/... -v` · Expected: FAIL.
- [x] **Step 3: Implementar el servicio**
  Un proceso Go con hub WebSocket, catálogo en SQLite, salas en memoria + persistencia, chat global con historial reciente, validación de nombres, longitud máxima y rate limiting por sesión. Criterio: `go build ./server/...` sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `go test ./server/... -v` · Expected: PASS (5/5).
- [x] **Step 5: Commit**
  `git add server protocol/messages && git commit -m "feat(server): catálogo, salas públicas y chat global"`

### Task 3: Cliente Qt 6 + libmgba

**Files:**
- Create: `client/CMakeLists.txt`, `client/application/main.cpp`, `client/emulator/core.cpp`, `client/emulator/core.h`, `client/ui/MainWindow.ui`, `client/package-manager/verify.cpp`
- Test: `tests/client/emulator_test.cpp` (registrado con `enable_testing()` / `add_test`)

**Interfaces:**
- Consumes: `Manifest` (Task 1), `Envelope` (Task 2).
- Produces: `class EmulatorCore { bool loadROM(const std::string& path); uint32_t read8(uint32_t addr); void stepFrame(); void saveState(const std::string& path); }`; `class PackageVerifier { bool matches(const std::string& path, const std::string& expectedSHA256); }`.

**Criterio de done:** `ctest` pasa los 3 tests y la ventana Qt carga una ROM de prueba homebrew sin error.

- [x] **Step 1: Write the failing test**
  `TestLoadROMRejectsMissingFile`, `TestVerifyHashRejectsMismatch`, `TestSaveStateWritesBackupBeforeOverwrite` (ROM de prueba propia/homebrew, nunca comercial). Criterio: test compila o falla por símbolos faltantes.
- [x] **Step 2: Run test to verify it fails**
  Run: `cmake -S client -B build && cmake --build build && ctest --test-dir build` · Expected: FAIL.
- [x] **Step 3: Implementar integración libmgba y ventana Qt**
  Enlazar `mCore` (`busRead8/16/32`, `loadROM`, `saveState`), ventana con menú de servidores/chat/configuración según §4.1, verificación SHA-256 local antes de cargar. Criterio: build completo sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build` · Expected: PASS (3/3).
- [x] **Step 5: Commit**
  `git add client tests/client && git commit -m "feat(client): Qt 6 con libmgba y verificación local de ROM"`

### Task 4: Adaptador de memoria de Pokémon Unbound

**Files:**
- Modify: `docs/reverse-engineering/unbound.md` (completar hashes y direcciones verificadas)
- Create: `adapters/gba/pokemon-unbound/unbound_adapter.h`, `adapters/gba/pokemon-unbound/unbound_adapter.cpp`
- Test: `tests/adapters/unbound_adapter_test.cpp`

**Interfaces:**
- Consumes: `EmulatorCore::read8` y `Manifest::ROM.ResultSHA256` (Tasks 1, 3).
- Produces: `struct GameState { uint32_t map_id; uint16_t x; uint16_t y; std::string direction; std::string movement; bool valid; }`, `class IGameAdapter { virtual GameState readGameState() = 0; virtual bool isCompatible(const std::string& romSHA256) = 0; }`, `class UnboundAdapter : public IGameAdapter`.

**Criterio de done:** ficha con evidencia empírica completa y los 3 tests del adaptador en verde con fixtures de memoria (sin ROMs en el repo).

- [x] **Step 1: Completar Fase 0 y escribir el test**
  Documentar SHA-256 y direcciones obtenidas con mGBA Debugger en `docs/reverse-engineering/unbound.md`. Escribir `TestAdapterReadsKnownStateFromFixture`, `TestAdapterMarksInvalidWhenOutOfRange`, `TestAdapterRejectsUnknownROMHash`. Criterio: ficha sin `PENDIENTE` en las tablas y tests creados.
- [x] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R unbound` · Expected: FAIL.
- [x] **Step 3: Implementar `UnboundAdapter`**
  Lectura de mapa, coordenadas, dirección y movimiento desde las direcciones documentadas; validación de rangos y de hash antes de declarar `valid = true`. Criterio: build sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build -R unbound` · Expected: PASS (3/3).
- [x] **Step 5: Commit**
  `git add adapters tests/adapters docs/reverse-engineering && git commit -m "feat(adapters): adaptador de memoria para Unbound"`

### Task 5: Presencia y renderizado de jugadores remotos

**Files:**
- Create: `client/networking/session.cpp`, `client/rendering/remote_players.cpp`, `protocol/messages/state.cpp`
- Test: `tests/client/presence_test.cpp`

**Interfaces:**
- Consumes: `GameState` (Task 4), `Envelope` (Task 2).
- Produces: `struct PlayerState { std::string player_id; GameState state; uint64_t timestamp_ms; }`, `void onPlayerStateUpdate(const PlayerState&)`, capa de sprites dibujada sobre el frame de mGBA solo para jugadores en el mismo `map_id`.

**Criterio de done:** los 3 tests pasan y dos clientes en el mismo mapa se ven; en mapas distintos no se dibujan.

- [x] **Step 1: Write the failing test**
  `TestRemotePlayerRenderedOnlyOnSameMap`, `TestStalePlayerRemovedAfterTimeout`, `TestLocalStateBroadcastThrottled`. Criterio: tests creados y `ctest` falla.
- [x] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R presence` · Expected: FAIL.
- [x] **Step 3: Implementar envío throttled y capa de render**
  Enviar `PLAYER_STATE_UPDATE` a ~10 Hz solo si el estado cambió; interpolar y dibujar sprites remotos; limpiar presencia por timeout. Criterio: build sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build -R presence` · Expected: PASS (3/3).
- [x] **Step 5: Commit**
  `git add client/networking client/rendering protocol/messages/state.cpp tests/client && git commit -m "feat(client): presencia y sprites remotos"`

### Task 6: Guardados individuales, empaquetado y despliegue

**Files:**
- Create: `client/application/saves.cpp`, `infrastructure/docker/Dockerfile`, `infrastructure/deployment/README.md`
- Test: `tests/client/saves_test.cpp`

**Interfaces:**
- Consumes: `EmulatorCore` (Task 3).
- Produces: `bool backupSave(const std::string& savePath)` con copia `<savePath>.bak.<timestamp>`; imagen Docker reproducible del servicio Go.

**Criterio de done:** los 2 tests de backup pasan, `go test ./...` pasa y `docker build` produce la imagen del servidor.

- [x] **Step 1: Write the failing test**
  `TestBackupCreatesTimestampedCopy`, `TestBackupRefusesEmptyOrMissingSave`. Criterio: tests creados y `ctest` falla.
- [x] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R saves` · Expected: FAIL.
- [x] **Step 3: Implementar backups, Dockerfile y guía de despliegue**
  Backup obligatorio antes de escribir el guardado; Dockerfile multi-stage para el servidor; guía para Oracle Cloud y alternativa Cloudflare. Criterio: build y Dockerfile sin errores.
- [x] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build && go test ./...` · Expected: PASS (todos).
- [x] **Step 5: Commit**
  `git add client/application infrastructure tests/client && git commit -m "feat: backups de guardado y despliegue reproducible"`

### Task 7: Integración Qt de red, salas, chat y presencia

**Files:**
- Create: `client/networking/websocket_client.{h,cpp}`
- Modify: `client/application/main.cpp`, `client/CMakeLists.txt`, `client/rendering/remote_players.{h,cpp}`
- Test: ampliar `tests/client/presence_test.cpp`

**Criterio de done:** el cliente se conecta al endpoint `/ws`, autentica el nombre, lista y crea/entra a salas con el SHA-256 exacto, conversa por chat y actualiza presencia/render; dos clientes conectados se ven y los clientes presentes reciben estado aunque el jugador permanezca quieto.

- [x] Implementar el transporte Qt WebSockets y cablearlo a la ventana, el adaptador Unbound y la capa de render.
- [x] Añadir controles de teclado GBA (flechas, Z/X, Enter/Backspace, A/S) al área de juego.
- [x] Mantener heartbeat de presencia limitado a 10 Hz, reiniciar el envío al entrar jugadores y quitar presencia con `PLAYER_LEFT`.
- [x] Reintentar la conexión tras una desconexión y volver a autenticar/reingresar a la sala actual.
- [x] Añadir botón para refrescar salas y actualizar al volver a la pestaña de servidores.
- [x] Validar manualmente dos clientes locales: misma sala, chat y movimiento de marcadores.
- [x] Actualizar roadmap y limitaciones comprobables en README y este plan.
- [x] Documentar el smoke test local de dos clientes en `docs/testing/manual-smoke-test.md`.
- [x] Compilar y correr `ctest` con el toolchain Qt 6/libmgba documentado (5/5).
- [x] Validar dos clientes locales y el ciclo de salas/chat con un servidor accesible.

**Ruling:** el cliente abre una ROM resultante ya preparada por el usuario y verifica el hash del manifiesto. El flujo de parcheo local desde la ROM base no se añade porque el repo no incluye el parche del juego y la UI no dispone de una fuente autorizada para obtenerlo.

## Self-review

- Cobertura del spec: están los componentes de cliente, mGBA, servicio, catálogo, salas, SHA-256, chat global y presencia. El criterio integral P0 aún no está cerrado: falta la prueba desde dos redes. Chat por sala, intercambios, combates y multi-hack quedaban fuera del MVP y se hicieron después.
- Tipos consistentes entre tareas: `Manifest`, `Envelope`, `GameState`, `PlayerState`.
- Review Focus cubierto: hash mismatch, direcciones inválidas, corrupción de guardado, desconexión, abuso de chat y versionado de paquetes.

## Registro de avances

| Fecha | Avance / Ruling |
|---|---|
| 2026-12-23 | Plan puesto al día: estado, dependencias, prerrequisitos, rutas concretas y criterios de done. Ruling: `protocol/schemas/package_manifest.go (o server/packages/manifest.go)` → `server/packages/manifest.go`; manifiesto en `packages/manifests/unbound.yaml`; entrypoint del servidor en `server/cmd/server/main.go`; raíz con `go.mod` (coherente con §16 del informe). Coste si es incorrecto: reubicar archivos antes de que haya consumidores, sin impacto en interfaces. |
| 2026-12-23 | Task 1 completada: `server/packages/manifest.go` + 6 tests en verde (`go test ./server/packages/... -v`), plantilla `packages/manifests/unbound.yaml` con `PENDIENTE` que bloquea el ingreso. Ruling: `ApplyPatch` recibe `expectedBaseSHA256 string` como 4º parámetro para poder verificar el hash de la ROM base antes de parchear (el plan omitía ese dato y la spec §5.3 lo exige); aplica IPS y rechaza otros formatos explícitamente. Coste si es incorrecto: añadir soporte BPS más adelante con un nuevo test, sin cambiar la firma. |
| 2026-12-23 | Task 2 completada: `protocol/messages` + `server/{api,directory,chat,persistence,cmd/server}` con 19 tests en verde (`go test ./server/... -v`, `go test -race` limpio, `go build ./...` OK), incluidos los 5 tests WebSocket reales. Ruling: `NewRoom(name, packageID, packageVersion, maxPlayers)` conserva la firma del plan y se añade `SetResultSHA256` + `result_sha256` en `CREATE_ROOM`/`JOIN_ROOM` para exigir coincidencia exacta antes de entrar (spec §5.2 y Global Constraints); `Chat.Post`/`PostInRoom` limita a 5 mensajes cada 2 s y 500 caracteres (spec §7.3); catálogo SQLite con `modernc.org/sqlite` sin CGO. Coste si es incorrecto: ajustar los payloads del cliente en Task 3, antes de que exista consumidor. |
| 2026-12-23 | Task 3 completada: `client/{CMakeLists.txt,application/main.cpp,emulator/core,package-manager/verify,ui/MainWindow.ui}` + `tests/client/emulator_test.cpp`, 3/3 tests Qt Test en verde (`ctest --test-dir build --output-on-failure`) y `ppw_client` arranca en `QT_QPA_PLATFORM=offscreen`. Ruling: toolchain portátil sin sudo (Qt 6.8.0 vía aqtinstall, libmgba estática vía CMake, sysroot OpenGL local) documentado en Preparación del entorno; `saveState` crea `<estado>.bak.<timestamp_ms>` antes de sobrescribir y escribe atómicamente (spec §7.4); `EmulatorCore::~EmulatorCore()` **no** llama a `free(core_)` porque `core_->deinit()` ya libera el `mCore` (verificado en `_GBACoreDeinit`, evita doble free). Coste si es incorrecto: ajustar los flags de CMake en el entorno de cada agente o el backup de guardados en Task 6. |
| 2026-12-23 | Task 6 completada: `client/application/saves.{h,cpp}` (`backupSave`, reutilizada por `EmulatorCore::saveState`), `infrastructure/docker/Dockerfile`, `infrastructure/deployment/README.md` y `tests/client/saves_test.cpp` (2 tests); `ctest --test-dir build` 2/2 y `go test ./...` en verde. Ruling: `backupSave` rechaza archivos inexistentes o vacíos y se usa también desde `saveState` para tener una sola fuente de backups; el Dockerfile multi-stage no se construyó con `docker build` en este entorno (sin daemon Docker), por lo que su verificación es estática y queda pendiente ejecutarla en el servidor de despliegue. Coste si es incorrecto: ajustar el Dockerfile o el volumen `/data` antes del primer despliegue. |
| 2026-12-23 | Fase 0 y Task 4 completadas: ficha `docs/reverse-engineering/unbound.md` sin `PENDIENTE` en tablas, hashes reales en `packages/manifests/unbound.yaml` (`LoadManifest` verificado) y `UnboundAdapter` con 3 tests (`unbound_adapter_test`) + `TestLoadROMResetsCoreBeforeReadingMemory`; `ctest --test-dir build` 4/4 y `go test ./...` en verde. Evidencia empírica con la ROM local del usuario: `gSaveBlock1Ptr` @ `0x03005008` → `0x0202552C`, `gSaveBlock2Ptr` @ `0x0300500C` → `0x02024588` (`playerName` verificado), `SaveBlock1.pos` en +0 y `location` en +4 (`mapGroup=31, mapNum=5, warpId=0xFF`), `gMain.heldKeys` @ `0x03003118`. Ruling: `IMemoryReader` extrae `EmulatorCore::read8` para que el adaptador se pruebe con fixtures sin cargar una ROM; `direction`/`movement` se derivan de `gMain.heldKeys` (dirección de entrada verificada) porque la secuencia reproducida no alcanzó el overworld interactivo y no se inventaron direcciones de `ObjectEvent`; `EmulatorCore::loadROM` llama ahora a `core_->reset(core_)` tras `mCoreLoadFile` (sin reset, `stepFrame` hacía SIGSEGV en `ARMRunLoop`, detectado por TDD). Coste si es incorrecto: al disponer de un `.sav` o partida iniciada, sustituir la derivación de `direction`/`movement` por `ObjectEvent::facingDirection`/`movementActionId` y actualizar la ficha, sin cambiar `GameState`. |
| 2026-12-23 | Task 5 parcial: `adapters/gba/pokemon-unbound/unbound_adapter.h` (`GameState`, `IGameAdapter`), `client/networking/session.{h,cpp}`, `client/rendering/remote_players.{h,cpp}` y `tests/client/presence_test.cpp` (3 tests); `ctest --test-dir build` 3/3 en verde. Ruling: la serialización JSON de `PLAYER_STATE_UPDATE` vive en `Session::serializeStateUpdate` (no en `protocol/messages/state.cpp`), porque el servidor Go reenvía el payload sin interpretarlo; se define `GameState`/`IGameAdapter` sin direcciones ni hashes inventados, y el dibujo real de sprites sobre el framebuffer de mGBA queda pendiente de integrar el callback de video. **Fase 0:** se rechazó buscar/descargar una ROM de Unbound por internet (copyright; el proyecto no distribuye ROMs ni parches). Para completar Task 4 hace falta que el usuario aporte su propia ROM volcada legalmente y los datos del mGBA Debugger. Coste si es incorrecto: ajustar el esquema JSON del cliente antes de conectar dos instancias reales. |
| 2026-12-23 | Task 5 completada a nivel de componentes: `client/rendering/sprite_overlay.{h,cpp}` integra sprites al framebuffer mGBA; la cámara se deriva del tile local porque no se verificaron registros de cámara. La validación visual con dos clientes quedó como seguimiento explícito en Task 7. |
| 2026-12-23 | Task 7 y smoke test: se instaló Qt WebSockets 6.8 en el prefijo portable; el cliente compiló y `ctest` pasó 5/5. `go test ./...` pasa. El servidor local quedó iniciado en `127.0.0.1:8080` y `ppw_client` está abierto; `/healthz` respondió `ok`. Ruling: para comprobar presencia visual y movimiento falta seleccionar la ROM resultante propia con hash exacto y ejecutar una segunda instancia; no se incluyen ROMs ni parches protegidos en el repo. |
| 2026-12-23 | Fix de pantalla negra: al empezar la prueba manual se observó que el frame de juego se veía negro porque `mColor` de mGBA se interpretaba como `QImage::Format_ARGB32`, tomando el byte X como alfa. La UI ahora usa `Format_RGBX8888`, que conserva los canales RGB y descarta X. Build completo y `ctest` 5/5; se abrieron dos instancias nuevas. Falta confirmar el frame con la ROM resultante del usuario. |
| 2026-12-23 | El usuario confirmó que dos clientes se conectan al mismo mundo, ejecutan el juego y ven moverse el marcador remoto. Se añadió `Actualizar salas` y una actualización automática al volver a la pestaña de servidores. Build completo y `ctest` 5/5. La prueba desde redes distintas y el sprite real del avatar siguen pendientes. |
| 2026-12-23 | Revisión del plan original: se confirmó el prototipo local con dos clientes, pero no se declara cerrado el MVP. Se incorporó una secuencia de iteraciones para validar el estado real de Unbound, completar SRAM individual, flujo de paquetes local, beta remota con TLS y distribución multiplataforma. Se identificó que `saveState` de mGBA no demuestra por sí solo persistencia del save SRAM del juego. |
| 2026-12-23 | Iteración A: el adaptador conserva la última dirección de entrada y el overlay dibuja un avatar pixelado original con orientación visual provisional. El usuario confirmó manualmente que el facing se comporta adecuadamente. Se deja pendiente solo la investigación más profunda de `ObjectEvent`; no se afirman offsets nuevos. |
| 2026-12-24 | Iteración B parcial: el cliente asocia un `.sav` local por perfil y ROM con `mCoreLoadSaveFile`, respalda el archivo existente antes de cargarlo y descarga el core al cerrar/cambiar ROM para liberar el archivo de mGBA. La interfaz requiere nombre antes de abrir la ROM. Build completo; falta prueba manual real de guardar, cerrar y reabrir. |
| 2026-12-24 | Iteración de cuentas: registro con nombre + contraseña confirmada e inicio de sesión; almacenamiento persistente con PBKDF2-HMAC-SHA256 y salt aleatorio; salas/chat requieren autenticación y WSS se exige fuera de loopback. El usuario autorizó limpiar la base local para iniciar con el esquema de cuentas. |
| 2026-12-24 | El nombre inicial de sala en el cliente ahora se forma como `Sala de {nombre de usuario}` al autenticar la cuenta. |
| 2026-12-24 | Corrección de ubicación y duplicados: Configuración lista las salas propias y habilita editar/eliminar solo al propietario. Servidor rechaza crear o renombrar una sala con un nombre ya usado, sin distinguir mayúsculas; los duplicados legados se renombran con sufijos sin borrar salas y el listado se refresca tras cambios. |
| 2026-12-24 | Fix Dockerfile (`infrastructure/docker/Dockerfile`): `COPY protocol server ./` aplanaba ambos directorios en `/src` e impedía `go build ./server/cmd/server`; se separó en `COPY protocol ./protocol` y `COPY server ./server`. Flags `-addr` y `-db` confirmados contra `server/cmd/server/main.go`. |
| 2026-12-24 | Iteración C parcial: `ApplyPatch` en `server/packages/manifest.go` ahora soporta **UPS1** además de IPS (validación de CRC32 de parche/entrada/salida, verificación de tamaños, protección contra enteros variables corruptos y escritura atómica). Se añadieron 6 tests sintéticos en `server/packages/manifest_test.go`. Verificación: `go test ./server/packages/... -v` **12/12 PASS** con Go 1.24.13. |
| 2026-12-24 | Cobertura de tests Go para cuentas y salas: creados `server/accounts/service_test.go` (registro/login, duplicados sin distinguir mayúsculas, confirmación/longitud de contraseña y credenciales inválidas) y ampliado `server/directory/rooms_test.go` (nombres duplicados, propietario, cupo mínimo, eliminación y renombrado de duplicados legados). Verificación: `go test ./... -v` **31/31 PASS** con Go 1.24.13 (`/tmp/opencode/tools/go/bin/go`). |
| 2026-12-24 | Iteración B parcial (validación `.sav`): añadido `SaveFileStatus` y `validateSaveFile` en `client/application/saves.{h,cpp}`, conectado en `EmulatorCore::loadROM` (evita `create_directories("")` y bloquea `.sav` vacíos, no regulares o >256 KB). Ampliado `tests/client/saves_test.cpp` con `TestValidateSaveFileStates`. Verificación: `ctest` **5/5 PASS** con Qt 6.8.0 y libmgba estática en `~/.local/opt/ppw-deps`. |
| 2026-12-24 | Iteración A parcial (sprite en tiempo de ejecución sin assets en repo): añadido `GbaSpriteExtractor` en `client/rendering/sprite_extractor.{h,cpp}` para capturar el OBJ centrado del jugador local desde DISPCNT (`0x04000000`), OAM (`0x07000000`), OBJ VRAM (`0x06010000`) y paleta (`0x05000200`) usando `IMemoryReader`, manteniendo el avatar pixelado original como fallback. Integrado en `SpriteOverlay::draw`, `EmulatorCore::renderFrame` (solo extrae si hay jugadores remotos visibles) y `client/CMakeLists.txt`. Ampliado `tests/client/sprite_overlay_test.cpp` y corregida una aserción obsoleta de `TestRemoteSpritesDrawnOnlyOnSameMap` (que asumía el cuadrado plano previo a `3bd877a`). Verificación: build Release limpio, `ctest` **5/5 PASS** (0.07s) y `ppw_client` lanzado en `DISPLAY=:0.0`; falta prueba visual con dos clientes en el overworld. |
| 2026-12-24 | Fix clonación de sprite remoto (género/dirección): `UnboundAdapter` ahora lee `SaveBlock2.playerGender` (`*gSaveBlock2Ptr + 0x08`, `0 = male`, `1 = female`, layout FireRed/pokeemerald) en `GameState.gender`; `Session::serializeStateUpdate` y `main.cpp` envían/reciben `gender` en `PLAYER_STATE_UPDATE`. Añadido `SpriteAtlas` en `sprite_extractor.{h,cpp}` y `SpriteOverlay::drawWithAtlas` para cachear capturas por `(gender, direction)`, espejando solo `left <-> right` dentro del mismo género y usando el avatar direccional de fallback si falta el género/dirección del jugador remoto (evita clonar el sprite local sobre otro género). Tests ampliados en `unbound_adapter_test`, `presence_test` y `sprite_overlay_test`; `ctest` **5/5 PASS** (0.28s). Nota: precargar ambos géneros desde la tabla de gráficos de la ROM queda como siguiente paso. |
| 2026-12-24 | Fix atlas envenenado en cambio de género: en una partida nueva de Unbound `SaveBlock2.playerGender` arranca en `0` (`male`) y durante la creación de personaje se capturaban frames de vista previa bajo `male:*` antes de confirmar `female`, causando que el cliente femenino dibujara una mujer para el jugador masculino. `SpriteAtlas::store` ahora limpia capturas previas al cambiar `activeGender_`. Añadido `TestSpriteAtlasClearsPoisonedGenderOnSwitch`; `ctest` **5/5 PASS** (0.06s). Confirmado manualmente por el usuario: ambos clientes (hombre y mujer) ahora son simétricos y reflejan correctamente la dirección (usando fallback al ser distinto género). |
| 2026-12-24 | Precarga de sprites de ambos géneros desde ROM local: localizadas empíricamente en Unbound 2.1.1+ `gObjectEventGraphicsInfoPointers` @ `0x088110E0` (`male=[0]`, `female=[7]`, `32×32`, `palTag=0x1100`) y `gObjectEventSpritePalettes` @ `0x08EB9E9C` (`tag 0x1100` → `0x08EF66C8`). Añadido `GbaSpriteExtractor::loadPairFromROM` + `decode4bppFrame` + `SpriteAtlas::storePreloaded` y conectado en `EmulatorCore::loadROM` (sin assets del juego en el repo). Añadido `TestLoadPairFromSyntheticROM`; `ctest` **5/5 PASS** (0.07s). Pendiente prueba visual real con dos clientes (hombre y mujer) en el overworld. |
| 2026-12-24 | Iteración F parcial: `avatar_mode` viaja en `PLAYER_STATE_UPDATE`; el cliente precarga variantes locales para ambos géneros, deriva `run` por defecto al moverse (sin B) y `walk` al mantener B, y clasifica bicicleta/surf por comparación del sprite OAM. La primera prueba con ROM real encontró un falso positivo entre caminar y transporte; se añadió margen mínimo de 4 puntos porcentuales contra caminar. Test de ROM local: 56 combinaciones válidas, bici/surf detectadas y caminar sin falsos positivos. Correr usa bob provisional; queda el ciclo de pasos original y la prueba de OAM durante overworld. |
| 2026-12-24 | Validación y fix de autenticación: confirmado que el backend ya rechazaba contraseñas incorrectas y que `GET_SERVERS` seguía protegido; el cliente confundía WebSocket abierto con sesión autenticada y dejaba el socket abierto tras `ERROR`. Ahora la UI muestra `Cancelar` mientras autentica, solo `AUTHENTICATED` habilita sesión/`Desconectar`, y un error de registro/login cierra el socket y cancela reintentos. Añadidos tests Go de registro/login válido/incorrecto y Qt de rechazo sin reconexión/login aceptado; `go test ./server/...` PASS, `ctest` 6/6 PASS.
| 2026-12-25 | Iteración C cerrada: flujo **Preparar ROM…** en el cliente (ROM base + `.ups` propios → ROM verificada). Ruling: el cliente solo aplica **UPS1** (formato del paquete Unbound); IPS sigue disponible en Go y se portará cuando un paquete lo requiera. Nota: `applyIPS` en Go no interpreta registros RLE (tamaño 0); resolverlo antes de publicar un paquete IPS. Los hashes siguen fijados en `main.cpp`, como antes; leer el manifiesto en el cliente queda pendiente para cuando haya más de un paquete. `go test` no se corrió (no se tocó Go y el toolchain de `/tmp/opencode` ya no existe). |
| 2026-12-25 | Entorno revisado: el Go portátil anterior estaba en `/tmp/opencode` y se perdió; reinstalado Go 1.24.13 (checksum oficial verificado) en `~/.local/opt/ppw-deps/go`. `go vet`, `go test ./...` y `go test -race -count=5 ./...` en verde, build estático (`CGO_ENABLED=0`) y `/healthz` OK. Fix en `server/api/ws_test.go`: con `-race` el registro (PBKDF2) tardaba ~2,7 s contra un límite de lectura de 3 s y fallaba de forma intermitente; el límite pasa a 15 s. Docker sigue sin instalarse, así que la imagen continúa sin construir. |
| 2026-12-25 | Iteración D parcial: primer `docker build` real y prueba del contenedor (registro, sala, reinicio, recreación con el mismo volumen). Ruling: se corrige la guía de despliegue a `--network host` + `-addr 127.0.0.1:8080` en vez de relajar la exigencia de TLS/loopback del servidor. Quedan anotadas las limitaciones de apagado, variables y límite de autenticación compartido. |
| 2026-12-25 | Iteración F: animación de remotos. Cuadros y duraciones salen de las tablas `anims` de la ROM; `GbaSpriteExtractor::readLocalPose` compara byte a byte el OBJ del jugador y reemplaza la heurística de similitud (`detectAvatarMode`). Ruling: se corrige el mapeo de entradas (2 = surf, 3 = MO, 4 = pesca; no hay bici acrobática ni regadera). Ruling: la interpolación fija de 100 ms pasa a segmentos con la duración real del paso, y el cliente avanza el emulador antes de leer el estado. El estado se envía cada 50 ms (antes 100). Corregido además que los remotos quedaban estampados en el framebuffer de mGBA (estelas). Guardado dentro del juego comprobado: el `.sav` conserva la partida y al reabrir aparece **Continue** (los `.sav` locales vacíos son partidas nunca guardadas). `ctest` **7/7 PASS**, también el test con ROM local. |
| 2026-12-25 | Iteración D: el servidor atiende `SIGTERM`/`SIGINT` (cierra WebSockets, HTTP y SQLite; salida 0, probado con el binario estático; la imagen Docker no se reconstruyó). `applyIPS` interpreta registros RLE, con lo que queda resuelta la nota de la Iteración C. `gofmt` sin diferencias; `go test ./...` y `-race -count=3` en verde. |
| 2026-12-26 | Nombres sobre la cabeza. El servidor añade `player_name` (de la sesión) al reenviar `PLAYER_STATE_UPDATE`; el cliente dibuja las etiquetas con `QPainter` sobre la imagen escalada (`rendering/name_labels`), para todos los jugadores del mapa y el propio. Ruling: el nombre lo pone el servidor y no el cliente, para que no se pueda suplantar. Corregida además una carrera del apagado: una conexión que llegaba durante `Close` quedaba abierta (lo detectó `TestRunStopsCleanlyWhenContextIsCancelled`). `ctest` **7/7 PASS**, `go test -race -count=3 ./server/...` PASS; captura con dos emuladores sin interfaz. |
| 2026-12-26 | Cámara y nombres. Ruling: la cámara deja de interpolarse por tiempo y sigue el scroll de fondo del juego (`rendering/camera`); antes el remoto quieto se corría unos píxeles al caminar. Comprobado con dos emuladores: 494 frames caminando y corriendo en cuatro direcciones, una sola posición del remoto sobre el mapa. Etiquetas más chicas y translúcidas, por encima del cuadro del sprite; se quita el marcador de tres píxeles. Mockups del cliente en `docs/design/mockups/` (inspirados en PokeMMO y Pokémon Showdown), pendientes de aprobación. `ctest` **7/7 PASS**. |
| 2026-12-26 | Interfaz repartida en pantallas (Cuenta, Menú, ROM, Salas, Mis salas, Chat, Juego) con los mismos controles Qt. Ruling: se descartan los mockups HTML (`docs/design/mockups`, eliminados): el usuario quiere conservar el aspecto simple y solo redistribuir lo existente. La ventana pasa a `application/main_window.h`; `tests/client/ui_test.cpp` cubre la navegación. `ctest` **8/8 PASS**; capturas de todas las pantallas sin servidor real. |
| 2026-12-26 | Dos rondas de mejoras de interfaz, con los mismos controles Qt. Formularios en columna con etiquetas y Enter para entrar; campos bloqueados con sesión; el menú y Salas explican qué falta; botón Entrar y aviso de lista vacía (la selección se conserva al actualizar). En Juego: borde azul cuando el teclado está en el juego, Enter/Esc en el chat devuelven el control, ayuda de teclas visible y sin aviso legal. Verificado con dos ventanas reales sin pantalla contra un servidor temporal y la ROM local: movimiento, presencia con nombre, chat, cambio de pantalla y proporción 3:2. `ctest` **8/8 PASS**. |
| 2026-12-26 | Identidad visual del cliente: panel a la izquierda y paisaje pixel art (CC0) a la derecha, emblema propio, tipografía Pixelify Sans (OFL) en títulos y paleta tomada del fondo (`client/ui/theme.qss`, `client/ui/scene.h`). El siguiente paso útil va resaltado en el menú; diálogos en español; cada pantalla enfoca su control principal. Ruling: reemplaza la decisión anterior de aspecto Qt sin estilo, a pedido del usuario; se conservan pantallas y funciones. Juego usa fondo liso para no repintar el paisaje en cada cuadro. Verificado con dos ventanas sin pantalla, servidor temporal y ROM local: 20 comprobaciones; actualizar y dibujar un cuadro tarda ~3 ms. `ctest` **8/8 PASS**. |
| 2026-12-26 | Varios juegos de 3.ª gen: catálogo en `client/games/catalog.json`, adaptador común `Gen3Adapter` y Pokémon Emerald 1.0 añadido. Las salas muestran su juego y solo admiten la ROM de igual hash; cambiar de ROM saca de la sala. Corregidas dos caídas al destruir una ventana conectada (aviso de desconexión sobre la interfaz liberada y reintento sobre un temporizador destruido). Ruling: el alcance deja de ser solo Unbound, a pedido del usuario. Verificado con `ctest` **9/9 PASS**, ASan en `ui_test` y dos ventanas sin pantalla por juego contra un servidor temporal. Pendiente en Emerald: correr, bicis, surf, pesca y personaje femenino jugando. |
| 2026-12-26 | Iteración D: modo proxy (`PPW_TRUST_PROXY`, `PPW_CLIENT_IP_HEADER`) con 4 tests y `render.yaml`. Ruling: la beta de prueba usa Render gratis (pierde cuentas y salas al dormirse), a pedido del usuario; el alojamiento permanente sigue sin decidir (ADR 003). Falta desplegar, verificar la cabecera de IP en Render y probar desde dos redes. |
| 2026-12-26 | Iteración D: servicio desplegado en Render (plan Free, Blueprint desde `render.yaml`, sincronización y despliegue manuales). Comprobados `/healthz`, `wss://`, límite de autenticación y rechazo de `CF-Connecting-IP` falsa. El usuario confirmó que el cliente Qt conecta por `wss://`. Falta: límite separado por jugador y la prueba desde dos redes. |
| 2026-12-26 | Interfaz, a pedido del usuario: el cliente usa el servidor de Render por defecto (sin campo; `PPW_SERVER_URL` para pruebas), cargar la ROM vuelve al menú con aviso, lista de jugadores junto al juego (`ROOM_JOINED` envía `players`) y avisos de entrada/salida en el chat. Ruling: intercambio y combate quedan como opciones deshabilitadas; hacerlos funcionar requiere un plan aparte. `ctest` 9/9 y `go test ./...` en verde. Redesplegado en Render (commit `2395353`); falta probar con dos clientes. |
| 2026-12-26 | Iteración E (Windows): instalador Inno Setup generado por `.github/workflows/windows.yml`, release `v0.1.0` publicado. En CI pasan `ctest` 9/9 y la instalación silenciosa con apertura de la ventana. Ruling: compilación con MinGW de Qt y manifiesto UTF-8 para rutas con tildes; el instalador usa el emblema propio, no `assets/icon.png`. Falta probar en una PC real; macOS y el paquete Linux siguen pendientes. |
| 2026-12-26 | A pedido del usuario (alojamiento permanente aplazado): sonido (Qt Multimedia, emulación a 59,73 cuadros/s), hora en el chat, chat de sala, silenciar y expulsar por el dueño, aviso de versión nueva, protocolo en el inicio de sesión y paquetes Linux (AppImage) y macOS (.dmg universal) en `release.yml`. Intercambios y combates quedan como propuesta en `docs/superpowers/specs/2026-12-26-intercambios-y-combates.md`. |
| 2026-12-26 | Cable virtual para intercambios ([plan](2026-12-26-cable-virtual.md)): prueba con dos procesos independientes superada (Emerald, 0–500 ms de ida) y `LinkPipe` (`client/link/`) con sus pruebas. Todavía no está conectado al emulador ni a la red. `ctest` **10/10 PASS**. |
| 2026-12-26 | Cable virtual, servidor: invitar, aceptar o rechazar, reenviar datos solo al compañero y cerrar al salir de la sala (`server/link`, `server/api/link.go`), y los envíos en el cliente. `ProtocolVersion` 2; los clientes antiguos siguen entrando pero no pueden usar el cable. Sin interfaz y sin desplegar. `go test ./...` y `-race -count=2 ./server/...` en verde, `ctest` **10/10 PASS**. |
| 2026-12-26 | Cable virtual en la aplicación: driver (`client/emulator/link_cable`) e interfaz (`client/application/cable_session.h`): invitar y aceptar, barra sobre el juego, retraso según la latencia, corte a los 5 s y copia de la partida. **Intercambiar** habilitado solo en Emerald. Intercambio completo con las clases del repositorio y dos procesos a 0, 100, 200 y 500 ms de ida; dos ventanas contra un servidor local conectan y desconectan el cable. `ctest` **11/11 PASS**. Falta: Centro Pokémon, dos redes, publicar y redesplegar. |
| 2026-12-26 | Servidor: los avisos a varios jugadores ya no se entregan con el candado general; quien va atrasado no retrasa a los demás y sus actualizaciones de posición se omiten. `go test ./...` y `-race -count=2 ./server/...` en verde. |
| 2026-12-27 | Publicada la [v0.3.0](https://github.com/MValentne/pokemon-private-worlds/releases/tag/v0.3.0) con intercambios en Emerald (tres sistemas compilados y probados en CI) y redesplegado el servidor de Render en `cd89cc6`. `/healthz` responde y un `LINK_INVITE` sin sala devuelve `not_in_room`. Pendiente: intercambio real entre dos redes pasando por el Centro Pokémon. |
| 2026-12-27 | Los desplegables y el menú de jugador usan el tema: antes quedaban con letra clara sobre fondo claro. `ctest` 11/11 PASS. |
| 2026-12-27 | **Combate** habilitado en Emerald sobre el mismo cable virtual. Combate completo entre dos procesos a 0, 100, 200 y 500 ms de ida; `ctest` 11/11 PASS. Sin publicar; falta entrar por el Coliseo y probarlo entre dos redes. |
| 2026-12-27 | Publicada la [v0.4.0](https://github.com/MValentne/pokemon-private-worlds/releases/tag/v0.4.0) con combates en Emerald (tres sistemas compilados y probados en CI). El servidor no cambia. |
| 2026-12-27 | Intercambio y combate **desde cualquier lugar** en Emerald (`client/link/direct_start.h`): empiezan solos cuando los dos caminan libres y devuelven al mapa. Comprobado sobre la ROM con la clase de la aplicación a 0, 100 y 500 ms; `ctest` 12/12 PASS. Sin publicar; falta probarlo entre dos redes con partidas reales. |
| 2026-12-27 | Publicada la [v0.5.0](https://github.com/MValentne/pokemon-private-worlds/releases/tag/v0.5.0) con intercambio y combate desde cualquier lugar (tres sistemas compilados y probados en CI). El servidor no cambia. |
| 2026-12-27 | El servidor puede guardar cuentas y salas en Postgres (`DATABASE_URL`), con SQLite como antes si no está. Proyecto gratuito `pokemon-private-worlds` en Neon (aws-us-west-2); las sentencias se probaron allí sobre tablas temporales. `go test ./...` en verde. Sin desplegar: falta poner `DATABASE_URL` en Render y redesplegar. |
| 2026-12-27 | Desplegado `fdc15e8` en Render con `DATABASE_URL` apuntando a Neon. Comprobado: `/healthz` responde `ok` y el servidor creó las tablas `accounts` y `rooms` en Neon. Las cuentas anteriores (disco temporal) se perdieron. Falta ver en el cliente que una cuenta sobreviva a un reinicio. |
| 2026-12-27 | Comprobado por el usuario: la cuenta creada en el servidor público sigue funcionando tras una noche con el servicio dormido. El alojamiento gratuito (Render + Neon) queda resuelto; falta la prueba de intercambio y combate entre dos jugadores reales. |
| 2026-12-27 | El cliente deja de imprimir los mensajes de depuración de mGBA (solo errores y avisos). `ctest` 12/12 PASS. Documentación al día con Render + Neon y revisión contra el informe. |
| 2026-12-27 | Guardado comprobado en Emerald con la ventana de la aplicación sin pantalla (arnés temporal, carpeta aislada, partida nueva): guardar desde el menú, cerrar la ventana y reabrir continúa la partida; los primeros 128 KiB quedan iguales y se crea la copia `.bak`. No cubre el diálogo «Abrir ROM» ni Unbound. |
| 2026-12-27 | Guardado comprobado en Unbound 2.1.1+ con el mismo arnés que en Emerald (carpeta aislada, partida nueva): guardar desde el menú, cerrar y reabrir ofrece «Continue» y vuelve al mismo sitio; los primeros 128 KiB quedan iguales. Partidas reales sin cambios. |
| 2026-12-27 | Intercambio y combate desde cualquier lugar en Unbound, comprobados con dos emuladores (partida nueva, Pokémon de prueba): combate completo, intercambio, guardado, reapertura y recuperación si el otro no llega. **Corregido un fallo de la 0.5.0: el combate directo vaciaba la mochila en Emerald.** `ctest` 12/12 PASS. Sale en la 0.5.1; falta probar entre dos jugadores reales. |
| 2026-12-27 | Combates de Unbound con equipos avanzados, entre dos emuladores: dos de seis contra seis hasta el final, objetos, cambios de forma, megaevolución y movimientos Z, sin desincronizarse. **Corregido un fallo de la 0.5.0 y la 0.5.1: al reabrir la partida tras un intercambio o un combate sin guardar antes, el jugador aparecía en otro mapa.** Comprobado en Emerald y Unbound, con intercambio y combate. `ctest` 12/12 PASS. Sale en la 0.5.2. |
| 2026-12-27 | Documentación puesta al día y revisión de los issues de GitHub contra el código. `go test ./...` en verde y `ctest` 12/12 PASS. |
| 2026-12-27 | Retirada la preparación de ROMs (botón, parcheo UPS/IPS en cliente y servidor, `base_sha256`). El cliente solo abre la ROM lista y verifica su SHA-256. |
| 2026-12-27 | Versión 0.6.0: sin preparación de ROMs. |
| 2026-12-27 | Emerald: probados correr, bicis, surf, pesca y personaje femenino. Corregidos el remoto a pie con la rueda levantada y la montura de surf de la jugadora. Mac: se fija macOS 12 como mínimo en la compilación (falta comprobarlo en CI). `ctest` 11/11 PASS. |
| 2026-12-27 | Versión 0.6.1. |
| 2026-12-27 | Los demás jugadores y sus nombres ya no se dibujan sobre textos, menús, mochila ni combates (probado en Emerald; texto y menú en Unbound). Se quita la ayuda emergente sobre la pantalla del juego. `ctest` 11/11 PASS. |
| 2026-12-27 | Versión 0.6.2. |
| 2026-12-27 | Repaso de textos y estilo: Lato en lugar de Pixelify Sans, menú en lista, nombres con contorno y mensajes sin jerga; README y guía más cortos. `ctest` 11/11 PASS. |
| 2026-12-27 | Versión 0.6.3. |
| 2026-12-28 | Chat: Enter envía sin cerrar, tecla para abrirlo y nombres a color. Controles configurables, sin el texto de teclas. La columna lateral del juego tiene ancho fijo. Quien camina detrás del jugador local queda detrás. Corregido el nombre del rival en combate (asiento del cable), comprobado en Emerald y Unbound. Actualización desde la aplicación (sin probar con un release real). `ctest` 11/11 PASS. |
| 2026-12-28 | Versión 0.7.0. |
| 2026-12-28 | Toda la aplicación se maneja con el teclado (flechas, Enter y Esc). Recorrido automático en `ui_test`. |
| 2026-12-28 | Versión 0.7.1. |
| 2026-12-28 | Unbound comprobado función por función contra lo que ya andaba en Emerald, con dos ventanas sin pantalla: moto, surf, pesca, movimiento de campo, personaje femenino, ocultación en texto, menú, mochila y combate, intercambio y combate desde la lista de jugadores. **Corregidos dos fallos solo de Unbound:** el que pescaba se veía de costado y la moto avanzaba a tirones. La pantalla ROM ya no enumera los juegos: botón **Ver ROMs soportados**, que sale del catálogo. Documentación al día. `ctest` 11/11 PASS. |
| 2026-12-28 | Versión 0.7.2. |
| 2026-12-28 | **Radical Red 4.1** añadido con lo mismo que Unbound y Emerald: presencia en todos los modos, chico, chica y los 12 personajes extra (campo `look`), guardado, intercambio y combate. Se corrige desde el cliente un fallo del juego que dejaba al secundario colgado al terminar un combate por cable. Probado con dos emuladores y con dos ventanas contra un servidor local; faltan equipos de seis y dos redes. `ctest` 11/11 PASS. |
| 2026-12-28 | Versión 0.8.0. |
