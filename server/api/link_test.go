package api_test

import (
	"encoding/json"
	"net/http/httptest"
	"sync/atomic"
	"testing"
	"time"

	"github.com/gorilla/websocket"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/api"
)

type cablePlayer struct {
	conn     *websocket.Conn
	id, name string
}

type cableRoom struct {
	ts     *httptest.Server
	roomID string
	offset atomic.Int64 // adelanta el reloj de las invitaciones
}

func newCableRoom(t *testing.T) *cableRoom {
	t.Helper()
	r := &cableRoom{ts: newTestServer(t)}
	r.ts.Config.Handler.(*api.Server).Links.Now = func() time.Time {
		return time.Now().Add(time.Duration(r.offset.Load()))
	}
	return r
}

// enter registra o inicia sesión y mete al jugador en la sala (la crea el primero).
func (r *cableRoom) enter(t *testing.T, name string, protocol int, register bool) cablePlayer {
	t.Helper()
	conn := dial(t, r.ts)
	if register {
		send(t, conn, messages.REGISTER, messages.RegisterPayload{
			PlayerName: name, Password: "correct-horse-42", PasswordConfirmation: "correct-horse-42", Protocol: protocol,
		})
	} else {
		send(t, conn, messages.LOGIN, messages.LoginPayload{PlayerName: name, Password: "correct-horse-42", Protocol: protocol})
	}
	id := decode[messages.AuthenticatedPayload](t, waitForType(t, conn, messages.AUTHENTICATED)).PlayerID
	if r.roomID == "" {
		send(t, conn, messages.CREATE_ROOM, messages.CreateRoomPayload{
			Name: "Hoenn", PackageID: "p", PackageVersion: "1", ResultSHA256: validHash, MaxPlayers: 8,
		})
		r.roomID = decode[messages.RoomCreatedPayload](t, waitForType(t, conn, messages.ROOM_CREATED)).Room.ID
	}
	send(t, conn, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: r.roomID, ResultSHA256: validHash})
	waitForType(t, conn, messages.ROOM_JOINED)
	return cablePlayer{conn: conn, id: id, name: name}
}

func invite(t *testing.T, from, to cablePlayer) {
	t.Helper()
	send(t, from.conn, messages.LINK_INVITE, messages.LinkPlayerPayload{PlayerID: to.id})
}

func respond(t *testing.T, to, from cablePlayer, accept bool) {
	t.Helper()
	send(t, to.conn, messages.LINK_RESPOND, messages.LinkRespondPayload{PlayerID: from.id, Accept: accept})
}

func connectCable(t *testing.T, a, b cablePlayer) {
	t.Helper()
	invite(t, a, b)
	got := decode[messages.LinkInvitationPayload](t, waitForType(t, b.conn, messages.LINK_INVITATION))
	if got.PlayerID != a.id || got.Name != a.name {
		t.Fatalf("invitación = %+v", got)
	}
	respond(t, b, a, true)
	first := decode[messages.LinkOpenedPayload](t, waitForType(t, a.conn, messages.LINK_OPENED))
	second := decode[messages.LinkOpenedPayload](t, waitForType(t, b.conn, messages.LINK_OPENED))
	if first != (messages.LinkOpenedPayload{PeerID: b.id, PeerName: b.name, ID: 0}) ||
		second != (messages.LinkOpenedPayload{PeerID: a.id, PeerName: a.name, ID: 1}) {
		t.Fatalf("abierto = %+v / %+v", first, second)
	}
}

func closedReason(t *testing.T, p cablePlayer) string {
	t.Helper()
	return decode[messages.LinkClosedPayload](t, waitForType(t, p.conn, messages.LINK_CLOSED)).Reason
}

// expectNothingBefore comprueba que a p no le llega nada del cable antes de su
// propio mensaje de sala, enviado después de la acción de from.
func expectNoCableTraffic(t *testing.T, p cablePlayer) {
	t.Helper()
	send(t, p.conn, messages.CHAT_MESSAGE, messages.ChatMessagePayload{Text: "fin", Scope: messages.ScopeRoom})
	for {
		env := nextEnvelope(t, p.conn)
		switch env.Type {
		case messages.CHAT_MESSAGE:
			return
		case messages.LINK_DATA, messages.LINK_PING, messages.LINK_PONG, messages.LINK_OPENED:
			t.Fatalf("llegó %s", env.Type)
		}
	}
}

func TestCableRelaysOnlyToThePeer(t *testing.T) {
	r := newCableRoom(t)
	ash := r.enter(t, "Ash", 2, true)
	misty := r.enter(t, "Misty", 2, true)
	brock := r.enter(t, "Brock", 2, true)
	connectCable(t, ash, misty)

	body := json.RawMessage(`{"kind":2,"epoch":1,"cycle":7,"words":[1,2,3,4,5,6,7,8]}`)
	send(t, ash.conn, messages.LINK_DATA, body)
	if got := waitForType(t, misty.conn, messages.LINK_DATA); string(got.Payload) != string(body) {
		t.Fatalf("datos = %s", got.Payload)
	}
	for _, kind := range []string{messages.LINK_PING, messages.LINK_PONG} {
		send(t, misty.conn, kind, json.RawMessage(`{"sent_ms":5}`))
		waitForType(t, ash.conn, kind)
	}
	// El chat de Ash llega a Brock después de todo lo anterior.
	expectNoCableTraffic(t, brock)
}

func TestRejectedInvitation(t *testing.T) {
	r := newCableRoom(t)
	ash := r.enter(t, "Ash", 2, true)
	misty := r.enter(t, "Misty", 2, true)
	invite(t, ash, misty)
	waitForType(t, misty.conn, messages.LINK_INVITATION)
	respond(t, misty, ash, false)
	if reason := closedReason(t, ash); reason != messages.LinkRejected {
		t.Fatalf("motivo = %q", reason)
	}
	respond(t, misty, ash, true)
	if code := errorCode(t, misty.conn); code != messages.ErrCodeLinkExpired {
		t.Fatalf("code = %q", code)
	}
}

func TestExpiredInvitation(t *testing.T) {
	r := newCableRoom(t)
	ash := r.enter(t, "Ash", 2, true)
	misty := r.enter(t, "Misty", 2, true)
	invite(t, ash, misty)
	waitForType(t, misty.conn, messages.LINK_INVITATION)
	r.offset.Store(int64(31 * time.Second))
	respond(t, misty, ash, true)
	if code := errorCode(t, misty.conn); code != messages.ErrCodeLinkExpired {
		t.Fatalf("code = %q", code)
	}
}

func TestInvitationRequirements(t *testing.T) {
	r := newCableRoom(t)
	ash := r.enter(t, "Ash", 2, true)
	misty := r.enter(t, "Misty", 2, true)
	brock := r.enter(t, "Brock", 2, true)
	old := r.enter(t, "Gary", 1, true)

	invite(t, ash, cablePlayer{id: "no-existe"})
	if code := errorCode(t, ash.conn); code != messages.ErrCodeNotInRoom {
		t.Fatalf("fuera de la sala: %q", code)
	}
	invite(t, ash, old)
	if code := errorCode(t, ash.conn); code != messages.ErrCodeClientOutdated {
		t.Fatalf("invitado antiguo: %q", code)
	}
	invite(t, old, ash)
	if code := errorCode(t, old.conn); code != messages.ErrCodeClientOutdated {
		t.Fatalf("anfitrión antiguo: %q", code)
	}
	connectCable(t, ash, misty)
	invite(t, brock, ash)
	if code := errorCode(t, brock.conn); code != messages.ErrCodeLinkBusy {
		t.Fatalf("ocupado: %q", code)
	}
}

func TestLeavingClosesTheCable(t *testing.T) {
	cases := map[string]struct {
		act         func(t *testing.T, r *cableRoom, owner, guest cablePlayer)
		guestIsTold bool
	}{
		"botón desconectar": {func(t *testing.T, _ *cableRoom, _, guest cablePlayer) {
			send(t, guest.conn, messages.LINK_CLOSE, nil)
		}, true},
		"salir de la sala": {func(t *testing.T, _ *cableRoom, _, guest cablePlayer) {
			send(t, guest.conn, messages.LEAVE_ROOM, nil)
		}, true},
		"expulsión": {func(t *testing.T, _ *cableRoom, owner, guest cablePlayer) {
			send(t, owner.conn, messages.MODERATE_PLAYER, messages.ModeratePlayerPayload{PlayerID: guest.id, Action: messages.ActionKick})
		}, true},
		"sala borrada": {func(t *testing.T, r *cableRoom, owner, _ cablePlayer) {
			send(t, owner.conn, messages.DELETE_ROOM, messages.DeleteRoomPayload{RoomID: r.roomID})
		}, true},
		"desconexión": {func(t *testing.T, _ *cableRoom, _, guest cablePlayer) {
			_ = guest.conn.Close()
		}, false},
	}
	for name, c := range cases {
		t.Run(name, func(t *testing.T) {
			r := newCableRoom(t)
			ash := r.enter(t, "Ash", 2, true)
			misty := r.enter(t, "Misty", 2, true)
			connectCable(t, ash, misty)
			c.act(t, r, ash, misty)
			want := messages.LinkPeerLeft
			if name == "botón desconectar" {
				want = messages.LinkPeerClosed
			}
			if reason := closedReason(t, ash); reason != want {
				t.Fatalf("motivo del otro = %q", reason)
			}
			if c.guestIsTold {
				closedReason(t, misty)
			}
			send(t, ash.conn, messages.LINK_DATA, json.RawMessage(`{}`))
		})
	}
}

func TestReconnectingDoesNotRestoreTheCable(t *testing.T) {
	r := newCableRoom(t)
	ash := r.enter(t, "Ash", 2, true)
	misty := r.enter(t, "Misty", 2, true)
	connectCable(t, ash, misty)
	_ = misty.conn.Close()
	closedReason(t, ash)

	again := r.enter(t, "Misty", 2, false)
	send(t, ash.conn, messages.LINK_DATA, json.RawMessage(`{}`))
	// Se invita de nuevo: el mensaje siguiente de Ash, así que llega tras los datos.
	invite(t, ash, again)
	for {
		env := nextEnvelope(t, again.conn)
		if env.Type == messages.LINK_DATA || env.Type == messages.LINK_OPENED {
			t.Fatalf("llegó %s", env.Type)
		}
		if env.Type == messages.LINK_INVITATION {
			return
		}
	}
}
