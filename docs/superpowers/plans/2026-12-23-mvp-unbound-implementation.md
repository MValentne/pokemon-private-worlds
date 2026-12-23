# MVP Unbound — Plan de implementación

> **For agentic workers:** LEER también `docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md` y `docs/spec/Pokemon Private Worlds.md`. Usar `subagent-driven-development` o `executing-plans` para implementar tarea por tarea. Pasos con `- [ ]`.

**Goal:** Que dos jugadores en redes distintas se conecten a un servicio central, entren a una sala pública de Pokémon Unbound con el mismo SHA-256, chateen y se vean moverse en el mismo mapa, conservando partidas individuales.

**Architecture:** Cliente C++/Qt 6 con libmgba embebido; servidor Go con WebSocket + SQLite; adaptador de Unbound que traduce memoria del core a un `GameState` común. El servidor nunca conoce direcciones de memoria.

**Tech Stack:** C++17, Qt 6, libmgba (MPL-2.0), Go, WebSocket, SQLite, YAML, CMake, Go testing / Qt Test.

**Spec:** `docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md`

## Global Constraints

- Ningún archivo `.gba`, `.sav`, `.ips`, `.bps` ni asset protegido se commitea (.gitignore).
- El servidor no contiene direcciones de memoria de ningún juego.
- Toda sala exige coincidencia exacta de SHA-256 antes de iniciar la sesión.
- Salas públicas sin contraseña; identidad = nombre validado + sesión temporal; rate limiting de chat.
- Emulación local en cada cliente; partida y guardado individuales, con backup antes de sobrescribir.
- Windows 10/11, Linux y macOS x86-64 en la meta de distribución; el MVP valida primero Linux.
- Licencias de terceros y atribuciones en `NOTICE.md`; aviso de no afiliación en la UI.

## Review Focus

- **ROM distinta o corrupta:** si el SHA-256 no coincide con el manifiesto de la sala, el cliente bloquea el ingreso con un mensaje claro (Task 1, Task 3).
- **Direcciones de memoria de Unbound incorrectas:** el adaptador debe validar rangos y declarar `valid: false` en vez de enviar coordenadas absurdas (Task 4).
- **Guardado del jugador sobrescrito o corrupto:** antes de cargar o guardar, crear backup con timestamp y validar tamaño/checksum (Task 3, Task 6).
- **Desconexión a mitad de sesión:** el servidor limpia presencia y el cliente reconecta y reanuncia su estado (Task 2, Task 5).
- **Abuso del chat público:** nombre inválido, mensaje demasiado largo o ráfaga de mensajes deben ser rechazados sin desconectar a nadie más (Task 2).
- **Cambio de versión del paquete con jugadores conectados:** una sala existente mantiene su `package_version` fija; las actualizaciones crean un paquete nuevo (Task 1, Task 2).

---

### Task 1: Manifiesto de paquete y verificación SHA-256

**Files:**
- Create: `protocol/schemas/package_manifest.go` (o `server/packages/manifest.go`)
- Create: `protocol/schemas/unbound.yaml` (plantilla sin hashes inventados: campos `TODO` hasta Fase 0)
- Test: `server/packages/manifest_test.go`

**Interfaces:**
- Produces: `type Manifest struct { PackageID, PackageVersion, Platform string; ROM struct{ Filename, BaseSHA256, ResultSHA256 string }; Adapter struct{ ID, Version string }; Emulator struct{ Core, Version string }; Compatibility map[string]string }`, `func LoadManifest(data []byte) (Manifest, error)`, `func VerifySHA256(path, expected string) (bool, error)`, `func ApplyPatch(basePath, patchPath, outPath string) error`.

- [ ] **Step 1: Write the failing test**
  `TestLoadManifestRejectsMissingFields`, `TestVerifySHA256MatchesKnownContent`, `TestVerifySHA256RejectsDifferentContent`, `TestLoadManifestKeepsPackageVersionImmutable`, usando un archivo temporal con contenido conocido y su hash calculado en el test.
- [ ] **Step 2: Run test to verify it fails**
  Run: `go test ./server/packages/... -v` · Expected: FAIL (símbolos no definidos).
- [ ] **Step 3: Implementar `LoadManifest`, `VerifySHA256` y `ApplyPatch`**
  YAML con validación de campos obligatorios; `ApplyPatch` aplica el parche en un archivo temporal y solo tras verificar el hash de la ROM base. Los campos de hash reales se completan en Fase 0, nunca se inventan.
- [ ] **Step 4: Run test to verify it passes**
  Run: `go test ./server/packages/... -v` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add server/packages protocol/schemas && git commit -m "feat(packages): manifiesto versionado y verificación SHA-256"`

### Task 2: Servicio central — catálogo, salas y chat global

**Files:**
- Create: `server/main.go`, `server/api/ws.go`, `server/directory/rooms.go`, `server/chat/chat.go`, `server/persistence/sqlite.go`
- Create: `protocol/messages/messages.go`
- Test: `server/api/ws_test.go`, `server/chat/chat_test.go`, `server/directory/rooms_test.go`

**Interfaces:**
- Consumes: `Manifest` (Task 1).
- Produces: `type Envelope struct { Type string; Payload json.RawMessage }`; constantes `CONNECT`, `AUTH`, `GET_SERVERS`, `CREATE_ROOM`, `JOIN_ROOM`, `LEAVE_ROOM`, `PLAYER_STATE_UPDATE`, `PLAYER_JOINED`, `PLAYER_LEFT`, `CHAT_MESSAGE`, `CHAT_HISTORY`; `func NewRoom(name, packageID, packageVersion string, maxPlayers int) (*Room, error)`, `func (c *Chat) Post(user, text string) error`.

- [ ] **Step 1: Write the failing test**
  `TestCreateAndJoinPublicRoom`, `TestJoinRejectsWrongPackageHash`, `TestChatBroadcastsToAllClients`, `TestChatRateLimit`, `TestDisconnectRemovesPlayerFromRoom`.
- [ ] **Step 2: Run test to verify it fails**
  Run: `go test ./server/... -v` · Expected: FAIL.
- [ ] **Step 3: Implementar el servicio**
  Un proceso Go con hub WebSocket, catálogo en SQLite, salas en memoria + persistencia, chat global con historial reciente, validación de nombres, longitud máxima y rate limiting por sesión.
- [ ] **Step 4: Run test to verify it passes**
  Run: `go test ./server/... -v` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add server protocol/messages && git commit -m "feat(server): catálogo, salas públicas y chat global"`

### Task 3: Cliente Qt 6 + libmgba

**Files:**
- Create: `client/CMakeLists.txt`, `client/application/main.cpp`, `client/emulator/core.cpp`, `client/emulator/core.h`, `client/ui/MainWindow.ui`, `client/package-manager/verify.cpp`
- Test: `tests/client/emulator_test.cpp`

**Interfaces:**
- Consumes: `Manifest` (Task 1), `Envelope` (Task 2).
- Produces: `class EmulatorCore { bool loadROM(const std::string& path); uint32_t read8(uint32_t addr); void stepFrame(); void saveState(const std::string& path); }`; `class PackageVerifier { bool matches(const std::string& path, const std::string& expectedSHA256); }`.

- [ ] **Step 1: Write the failing test**
  `TestLoadROMRejectsMissingFile`, `TestVerifyHashRejectsMismatch`, `TestSaveStateWritesBackupBeforeOverwrite` (usar una ROM de prueba propia/homebrew, nunca comercial).
- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake -S client -B build && cmake --build build && ctest --test-dir build` · Expected: FAIL.
- [ ] **Step 3: Implementar integración libmgba y ventana Qt**
  Enlazar `mCore` (busRead8/16/32, loadROM, saveState), ventana con menú de servidores/chat/configuración según §4.1, y verificación SHA-256 local antes de cargar.
- [ ] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add client tests && git commit -m "feat(client): Qt 6 con libmgba y verificación local de ROM"`

### Task 4: Adaptador de memoria de Pokémon Unbound

**Files:**
- Create: `adapters/gba/pokemon-unbound/unbound_adapter.h`, `adapters/gba/pokemon-unbound/unbound_adapter.cpp`, `docs/reverse-engineering/unbound.md`
- Test: `tests/adapters/unbound_adapter_test.cpp`

**Interfaces:**
- Consumes: `EmulatorCore::read8` y `Manifest::ROM.ResultSHA256` (Tasks 1, 3).
- Produces: `struct GameState { uint32_t map_id; uint16_t x; uint16_t y; std::string direction; std::string movement; bool valid; }`, `class IGameAdapter { virtual GameState readGameState() = 0; virtual bool isCompatible(const std::string& romSHA256) = 0; }`, `class UnboundAdapter : public IGameAdapter`.

- [ ] **Step 1: Completar Fase 0 y escribir el test**
  Documentar en `docs/reverse-engineering/unbound.md` el SHA-256 y las direcciones obtenidas por análisis dinámico con mGBA Debugger. Escribir `TestAdapterReadsKnownStateFromFixture`, `TestAdapterMarksInvalidWhenOutOfRange`, `TestAdapterRejectsUnknownROMHash` con fixtures reducidas de memoria (no ROMs).
- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R unbound` · Expected: FAIL.
- [ ] **Step 3: Implementar `UnboundAdapter`**
  Lectura de mapa, coordenadas, dirección y movimiento desde las direcciones documentadas; validación de rangos y de hash antes de declarar `valid = true`.
- [ ] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build -R unbound` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add adapters tests/adapters docs/reverse-engineering && git commit -m "feat(adapters): adaptador de memoria para Unbound"`

### Task 5: Presencia y renderizado de jugadores remotos

**Files:**
- Create: `client/networking/session.cpp`, `client/rendering/remote_players.cpp`, `protocol/messages/state.cpp`
- Test: `tests/client/presence_test.cpp`

**Interfaces:**
- Consumes: `GameState` (Task 4), `Envelope` (Task 2).
- Produces: `struct PlayerState { std::string player_id; GameState state; uint64_t timestamp_ms; }`, `void onPlayerStateUpdate(const PlayerState&)`, capa de sprites dibujada sobre el frame de mGBA solo para jugadores en el mismo `map_id`.

- [ ] **Step 1: Write the failing test**
  `TestRemotePlayerRenderedOnlyOnSameMap`, `TestStalePlayerRemovedAfterTimeout`, `TestLocalStateBroadcastThrottled`.
- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R presence` · Expected: FAIL.
- [ ] **Step 3: Implementar envío throttled y capa de render**
  Enviar `PLAYER_STATE_UPDATE` a ~10 Hz solo si el estado cambió; interpolar y dibujar sprites remotos; limpiar presence por timeout.
- [ ] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build -R presence` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add client/networking client/rendering tests/client && git commit -m "feat(client): presencia y sprites remotos"`

### Task 6: Guardados individuales, empaquetado y despliegue

**Files:**
- Create: `client/application/saves.cpp`, `infrastructure/docker/Dockerfile`, `infrastructure/deployment/README.md`
- Test: `tests/client/saves_test.cpp`

**Interfaces:**
- Consumes: `EmulatorCore` (Task 3).
- Produces: `bool backupSave(const std::string& savePath)` con copia `<savePath>.bak.<timestamp>`; imagen Docker reproducible del servicio Go.

- [ ] **Step 1: Write the failing test**
  `TestBackupCreatesTimestampedCopy`, `TestBackupRefusesEmptyOrMissingSave`.
- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build && ctest --test-dir build -R saves` · Expected: FAIL.
- [ ] **Step 3: Implementar backups, Dockerfile y guía de despliegue**
  Backup obligatorio antes de escribir el guardado; Dockerfile multi-stage para el servidor; guía para Oracle Cloud y alternativa Cloudflare.
- [ ] **Step 4: Run test to verify it passes**
  Run: `cmake --build build && ctest --test-dir build && go test ./...` · Expected: PASS.
- [ ] **Step 5: Commit**
  `git add client/application infrastructure tests/client && git commit -m "feat: backups de guardado y despliegue reproducible"`

## Self-review

- Cobertura del spec: cubre P0 del §13 (cliente, mGBA, servicio, catálogo, salas, paquetes/SHA-256, chat, guardados, posición, presencia, sincronización). Chat por sala, intercambios, combates y multi-hack quedan explícitamente para Fase 6/7.
- Consistentes los tipos `GameState`, `Manifest`, `Envelope` y `PlayerState` entre tareas.
- Review Focus cubierto: hash mismatch, direcciones inválidas, corrupción de guardado, desconexión, abuso de chat y versionado de paquetes.
