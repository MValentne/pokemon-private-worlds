package api

import (
	"testing"
	"time"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

const roomHash = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

// roomWithStuckPlayer mete en una sala a un jugador que no lee nada y a otro sano.
func roomWithStuckPlayer(t *testing.T) (s *Server, roomID string, stuck, healthy *client) {
	t.Helper()
	store, err := persistence.Open(":memory:")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = store.Close() })
	dir := directory.NewDirectory(store)
	s = NewServer(dir, chat.NewChat(), store)
	room, err := dir.CreateOwnedRoom("Kanto", "p", "1", roomHash, 8, "Ash")
	if err != nil {
		t.Fatal(err)
	}
	add := func(id string, queue int) *client {
		c := &client{id: id, authenticated: true, send: make(chan []byte, queue), done: make(chan struct{})}
		if _, err := dir.Join(room.ID, id, id, roomHash); err != nil {
			t.Fatal(err)
		}
		s.clients[c] = struct{}{}
		return c
	}
	return s, room.ID, add("stuck", 0), add("healthy", 8)
}

func within(t *testing.T, what string, done <-chan struct{}) {
	t.Helper()
	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatalf("se quedó bloqueado: %s", what)
	}
}

func run(f func()) <-chan struct{} {
	done := make(chan struct{})
	go func() { f(); close(done) }()
	return done
}

func TestASlowPlayerDoesNotHoldTheServerLock(t *testing.T) {
	sends := map[string]func(s *Server, roomID string){
		"a todos":          func(s *Server, _ string) { s.broadcastAll(messages.CHAT_MESSAGE, "hola") },
		"a los con sesión": func(s *Server, _ string) { s.broadcastAuthenticated(messages.ROOM_LIST_CHANGED, nil) },
		"a la sala": func(s *Server, roomID string) {
			s.broadcastToRoom(roomID, messages.PLAYER_JOINED, "x", "")
		},
	}
	for name, send := range sends {
		t.Run(name, func(t *testing.T) {
			s, roomID, stuck, healthy := roomWithStuckPlayer(t)
			sending := run(func() { send(s, roomID) })
			// El sano recibe aunque el lento siga sin leer.
			select {
			case <-healthy.send:
			case <-time.After(time.Second):
				t.Fatal("el jugador sano no recibió")
			}
			within(t, "tomar el candado", run(func() { s.clientByID("healthy") }))
			// El aviso no se pierde: llega cuando el lento vuelve a leer.
			select {
			case <-stuck.send:
			case <-time.After(time.Second):
				t.Fatal("el aviso para el lento se perdió")
			}
			within(t, "terminar el envío", sending)
		})
	}
}

// La posición se repite varias veces por segundo: no vale la pena esperar.
func TestPositionUpdatesAreDroppedForASlowPlayer(t *testing.T) {
	s, roomID, _, healthy := roomWithStuckPlayer(t)
	within(t, "enviar la posición", run(func() {
		s.broadcastToRoom(roomID, messages.PLAYER_STATE_UPDATE, "x", "")
	}))
	if len(healthy.send) != 1 {
		t.Fatalf("el jugador sano tiene %d avisos", len(healthy.send))
	}
}
