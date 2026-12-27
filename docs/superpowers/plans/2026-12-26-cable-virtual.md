# Cable virtual — Plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dos jugadores de la misma sala intercambian Pokémon en Emerald por un cable link reproducido a través del servidor.

**Architecture:** Una clase sin red ni emulador (`LinkPipe`) convierte las transferencias del juego en paquetes por cuadro y los entrega con retraso fijo a los dos lados. Un `GBASIODriver` la conecta con mGBA y el servidor solo empareja y reenvía.

**Tech Stack:** C++17, Qt 6.8, libmgba (commit d77f1f6), Go 1.24, WebSocket con JSON.

**Spec:** [docs/superpowers/specs/2026-12-26-cable-virtual-design.md](../specs/2026-12-26-cable-virtual-design.md)

## Global Constraints

- La aplicación no escribe en la memoria de la partida.
- D = ida más variación, en cuadros, + 2, entre 2 y 60. Corte a los 5 s sin datos. Invitación: 30 s.
- Solo jugadores de la misma sala; un cable por jugador. `ProtocolVersion` = 2.
- Copia del `.sav` antes de conectar; se conservan 5.
- `link: true` solo en el manifiesto de juegos probados (Emerald). **Combate** sigue deshabilitado.
- En el repositorio no entran ROM, partidas ni volcados.

## Review Focus

- Salir de la sala, ser expulsado o cerrar la app con el cable conectado: el cable se cierra en ambos y la app lo avisa (Tareas 3 y 5).
- Cargar otra ROM con el cable conectado: primero se cierra el cable (Tarea 5).
- Reconexión automática tras caída del servidor: el cable no se restablece solo (Tarea 3).
- Invitar a quien ya tiene cable, no tiene ROM abierta o usa un cliente antiguo: respuesta clara, sin estado a medias (Tareas 3 y 5).
- Latencia que sube por encima de D de forma sostenida: el juego va más lento, no se corta antes de 5 s (Tarea 2).

---

### Task 1: Prueba con dos procesos independientes (desechable, puerta de entrada)

**Files:** fuera del repositorio; solo se anota el resultado en la especificación.

**Interfaces — Produces:** la forma verificada de generar las transferencias del secundario y de representar el saludo, que la Tarea 2 implementa.

- [x] Dos procesos, un núcleo cada uno, con reloj propio a 59,73 cuadros/s, unidos por un socket con latencia y variación simuladas.
- [x] Completar un intercambio con 0, 100 y 200 ms de ida; verificar que los Pokémon cambian de partida y no hay errores de enlace.
- [x] Anotar el resultado. Si falla, detener el plan y revisar la especificación.

Hecha el 2026-12-26: intercambio completo con 0, 100, 200 y 500 ms, sin errores. La técnica está en la especificación, sección «Prueba con dos programas independientes».

### Task 2: `LinkPipe`

**Files:**
- Create: `client/link/link_pipe.h`, `client/link/link_pipe.cpp`
- Test: `tests/client/link_pipe_test.cpp`
- Modify: `client/CMakeLists.txt`

**Interfaces — Produces:**
```cpp
struct LinkPacket {
    enum class Kind : uint8_t { Hello, Start, Words };
    Kind kind; uint32_t epoch; uint32_t cycle; std::array<uint16_t, 8> words;
};
class LinkPipe {
public:
    LinkPipe(int localId, int delayFrames);
    // Palabra local de la transferencia en curso; nullopt = hay que esperar al otro.
    std::optional<std::array<uint16_t, 2>> transfer(uint16_t localWord);
    void receive(const LinkPacket& packet);
    std::vector<LinkPacket> takeOutgoing();
    bool handshaking() const;
    bool peerGreeting() const; // el secundario puede transferir aunque no haya enlace
    bool ready() const;        // false: el próximo cuadro espera al otro
    void close();              // el juego cerró el enlace
    void tickFrame();          // una vez por cuadro; un saludo caduca a los 30
};
```

- [x] Pruebas que fallen, con dos `LinkPipe` enfrentados en el mismo test: `BothSidesSeeTheSameWordsDelayed` (lo enviado en el ciclo n llega a los dos en n+D, ceros antes), `ChecksumMatchesDeliveredWords`, `WaitsWhenThePeerPacketIsMissing`, `ResumesAfterALatePacket`, `NewHandshakeEmptiesTheQueue`, `IgnoresPacketsFromAnOlderEpoch`.
- [x] Ejecutar `ctest --test-dir build -R link_pipe`; deben fallar.
- [x] Implementar según el resultado de la Tarea 1 y volver a ejecutar; todas pasan.
- [x] Commit `feat: cola de paquetes del cable virtual`.

### Task 3: Parejas y reenvío en el servidor

**Files:**
- Create: `server/link/link.go`, `server/link/link_test.go`, `server/api/link_test.go`
- Modify: `protocol/messages/messages.go`, `server/api/ws.go`, `client/networking/websocket_client.{h,cpp}`

**Interfaces — Produces:** mensajes `LINK_INVITE {player_id}`, `LINK_INVITATION {player_id,name}`, `LINK_RESPOND {player_id,accept}`, `LINK_OPENED {peer_id,peer_name,id}` (0 quien invita), `LINK_DATA {kind,epoch,cycle,words,sent_ms}`, `LINK_PING {sent_ms}`, `LINK_PONG {sent_ms}`, `LINK_CLOSE {}`, `LINK_CLOSED {reason}`; `link.Registry` con `Invite(from, to string) error`, `Accept(to, from string) error`, `Reject(to, from string) error`, `Peer(id string) (string, bool)`, `Close(id string) (peer string, ok bool)`.

Motivos de `LINK_CLOSED`: `rejected`, `closed` (quien lo pidió), `peer_closed`, `left`. Errores: `not_in_room`, `link_busy`, `link_expired`, `client_outdated`. En el cliente: `inviteToLink`, `respondToLink`, `sendLinkData`, `sendLinkPing`, `sendLinkPong`, `closeLink`.

- [x] Pruebas que fallen: invitación y aceptación; rechazo; invitación caducada a los 30 s; `LINK_DATA` llega solo al compañero; fuera de la sala → `not_in_room`; con cable ya abierto → `link_busy`; protocolo < 2 → `client_outdated`; salir, expulsar o desconectar → `LINK_CLOSED` al otro; tras reconectar no queda cable.
- [x] `go test ./...`; deben fallar.
- [x] Implementar. El reenvío no toma `s.mu` mientras encola.
- [x] `go test ./...` en verde y commit `feat: emparejar y reenviar el cable virtual`.

### Task 4: Driver del cable en el emulador

**Files:**
- Create: `client/emulator/link_cable.h`, `client/emulator/link_cable.cpp`
- Modify: `client/emulator/core.{h,cpp}`, `client/CMakeLists.txt`
- Test: `tests/client/link_cable_test.cpp`

**Interfaces — Consumes:** `LinkPipe`. **Produces:** `bool EmulatorCore::connectCable(LinkPipe* pipe)`, `void EmulatorCore::disconnectCable()`, `bool EmulatorCore::waitingForPeer() const`; con cable, `stepFrame()` no avanza mientras espera y el núcleo usa `IDLE_LOOP_IGNORE`.

- [x] Pruebas que fallen con la ROM sintética de `emulator_test.cpp`: conectar sin ROM devuelve false; desconectar restaura la optimización previa; un núcleo que espera no avanza cuadros.
- [x] Implementar con la técnica verificada en la Tarea 1; `ctest` completo en verde.
- [x] Prueba local con la ROM del usuario (no entra en CI): el intercambio de la Tarea 1 usando estas clases.
- [x] Commit `feat: cable virtual en el emulador`.

### Task 5: Interfaz y copias de seguridad

**Files:**
- Create: `client/application/save_backup.h`
- Modify: `client/application/main_window.h`, `client/games/catalog.*`
- Test: `tests/client/ui_test.cpp`, `tests/client/saves_test.cpp`, `tests/client/catalog_test.cpp`

**Interfaces — Consumes:** mensajes de la Tarea 3 y métodos de la Tarea 4. **Produces:** `QString backupSave(const QString& savePath, int keep = 5)`.

- [x] Pruebas que fallen: **Intercambiar** habilitado solo con ROM abierta y juego `link: true`; aviso de invitación con Aceptar/Rechazar; barra «Cable conectado con %1» con **Desconectar**; `LINK_CLOSED` la quita y ofrece reiniciar el juego; cargar otra ROM o cerrar pide confirmación y cierra el cable; `backupSave` conserva 5 copias; D se calcula como ida/16,7 + 2 entre 2 y 60.
- [x] Implementar; `ctest` en verde.
- [x] Actualizar `docs/architecture/002`, `README.md`, `docs/INSTALAR.md` (cómo intercambiar y cómo restaurar una copia) y la guía de prueba manual.
- [x] Commit `feat: intercambios por cable virtual en la aplicación`.

Hechas las tareas 4 y 5 el 2026-12-26. Cambios respecto a lo previsto: la copia es `backupBeforeCable` en `saves.h` (no hay `save_backup.h`); la interfaz del cable está en `client/application/cable_session.h`; el driver, en `client/emulator/link_cable.{h,cpp}`; `LinkPipe::ready()` exige también el paquete del ciclo que el cuadro pueda empezar, y `stepFrame()` devuelve `false` si no avanzó. Sin prueba automática: el botón **Reiniciar juego** tras un corte con el juego usando el cable.

### Task 6: Entre dos redes reales

- [x] Antes de publicar: `broadcastAll`, `broadcastAuthenticated` y `broadcastToRoom` encolan con `s.mu` tomado; un cliente lento (más probable con el tráfico del cable) puede frenar el servidor hasta 5 s. Encolar fuera del candado.
- [ ] El usuario y un amigo completan un intercambio desde redes distintas; anotar latencia y D.
- [x] Publicar versión y redesplegar el servidor, con aprobación (borra cuentas y salas). v0.3.0, 2026-12-27.

## Combate (2026-12-27)

Usa el mismo cable: en Emerald se elige en el mostrador del Centro Pokémon. **Combate** conecta igual que **Intercambiar**; quien invita manda `activity` junto al retraso y la barra indica a dónde ir. Sin cambios en el servidor.

Prueba desechable con `LinkCable` y `LinkPipe`, dos procesos, un Pokémon por lado y el combate arrancado directamente (`CB2_InitBattle` con `BATTLE_TYPE_LINK | BATTLE_TYPE_TRAINER`): combate completo con 0, 100, 200 y 500 ms de ida (±0, 30, 60 y 100), un ganador y un perdedor, sin errores de enlace.

- [ ] Un combate real entre dos redes, entrando por el Coliseo.

## Desde cualquier lugar (2026-12-27)

[Diseño](../specs/2026-12-27-combate-directo-design.md). Implementado en `client/link/direct_start.h` e integrado en `cable_session.h`; `direct: true` en el catálogo de Emerald.

- [x] Ida y vuelta sobre la ROM con la clase de la aplicación: intercambiar, cancelar y combatir.
- [ ] Prueba real entre dos redes con partidas de los usuarios.
- [x] Publicar, con aprobación (no requiere redesplegar el servidor). v0.5.0, 2026-12-27.

