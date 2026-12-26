package api_test

import (
	"testing"

	"github.com/gorilla/websocket"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
)

// roomWith crea la sala de Ash (dueño) y mete en ella a Ash y a Misty.
func roomWith(t *testing.T) (owner, guest *websocket.Conn, roomID, guestID string) {
	t.Helper()
	ts := newTestServer(t)
	owner, guest = dial(t, ts), dial(t, ts)
	auth(t, owner, "Ash")
	auth(t, guest, "Misty")
	send(t, owner, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Kanto", PackageID: "pokemon_unbound", PackageVersion: "1", ResultSHA256: validHash, MaxPlayers: 8,
	})
	roomID = decode[messages.RoomCreatedPayload](t, waitForType(t, owner, messages.ROOM_CREATED)).Room.ID
	join := messages.JoinRoomPayload{RoomID: roomID, ResultSHA256: validHash}
	send(t, owner, messages.JOIN_ROOM, join)
	waitForType(t, owner, messages.ROOM_JOINED)
	send(t, guest, messages.JOIN_ROOM, join)
	joined := decode[messages.RoomJoinedPayload](t, waitForType(t, guest, messages.ROOM_JOINED))
	if joined.OwnerName != "Ash" {
		t.Fatalf("owner_name = %q", joined.OwnerName)
	}
	guestID = decode[messages.PlayerEventPayload](t, waitForType(t, owner, messages.PLAYER_JOINED)).PlayerID
	return owner, guest, roomID, guestID
}

func chatText(t *testing.T, conn *websocket.Conn) messages.ChatMessagePayload {
	t.Helper()
	return decode[messages.ChatMessagePayload](t, waitForType(t, conn, messages.CHAT_MESSAGE))
}

func TestRoomChatStaysInTheRoom(t *testing.T) {
	ts := newTestServer(t)
	inside, outside := dial(t, ts), dial(t, ts)
	auth(t, inside, "Ash")
	auth(t, outside, "Gary")
	send(t, inside, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Kanto", PackageID: "p", PackageVersion: "1", ResultSHA256: validHash, MaxPlayers: 8,
	})
	roomID := decode[messages.RoomCreatedPayload](t, waitForType(t, inside, messages.ROOM_CREATED)).Room.ID
	send(t, inside, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: roomID, ResultSHA256: validHash})
	waitForType(t, inside, messages.ROOM_JOINED)

	send(t, inside, messages.CHAT_MESSAGE, messages.ChatMessagePayload{Text: "solo sala", Scope: messages.ScopeRoom})
	if got := chatText(t, inside); got.Text != "solo sala" || got.Scope != messages.ScopeRoom || got.Timestamp == 0 {
		t.Fatalf("mensaje de sala = %+v", got)
	}
	send(t, inside, messages.CHAT_MESSAGE, messages.ChatMessagePayload{Text: "a todos"})
	// El de fuera recibe solo el global, y el historial no guarda lo de la sala.
	if got := chatText(t, outside); got.Text != "a todos" {
		t.Fatalf("fuera de la sala llegó %q", got.Text)
	}
	send(t, outside, messages.CHAT_HISTORY, nil)
	history := decode[messages.ChatHistoryPayload](t, waitForType(t, outside, messages.CHAT_HISTORY))
	if len(history.Messages) != 1 || history.Messages[0].Text != "a todos" {
		t.Fatalf("historial = %+v", history.Messages)
	}
}

func TestOnlyTheOwnerModerates(t *testing.T) {
	owner, guest, _, _ := roomWith(t)
	send(t, guest, messages.MODERATE_PLAYER, messages.ModeratePlayerPayload{PlayerID: "x", Action: messages.ActionKick})
	if code := errorCode(t, guest); code != messages.ErrCodeNotRoomOwner {
		t.Fatalf("code = %q", code)
	}
	_ = owner
}

func TestMutedPlayersCannotUseTheRoomChat(t *testing.T) {
	owner, guest, _, guestID := roomWith(t)
	send(t, owner, messages.MODERATE_PLAYER, messages.ModeratePlayerPayload{PlayerID: guestID, Action: messages.ActionMute})
	got := decode[messages.PlayerModeratedPayload](t, waitForType(t, guest, messages.PLAYER_MODERATED))
	if got.Name != "Misty" || got.Action != messages.ActionMute {
		t.Fatalf("aviso = %+v", got)
	}
	send(t, guest, messages.CHAT_MESSAGE, messages.ChatMessagePayload{Text: "hola", Scope: messages.ScopeRoom})
	if code := errorCode(t, guest); code != messages.ErrCodeMuted {
		t.Fatalf("code = %q", code)
	}
	send(t, owner, messages.MODERATE_PLAYER, messages.ModeratePlayerPayload{PlayerID: guestID, Action: messages.ActionUnmute})
	waitForType(t, guest, messages.PLAYER_MODERATED)
	send(t, guest, messages.CHAT_MESSAGE, messages.ChatMessagePayload{Text: "ya puedo", Scope: messages.ScopeRoom})
	if got := chatText(t, guest); got.Text != "ya puedo" {
		t.Fatalf("texto = %q", got.Text)
	}
}

func TestKickedPlayersLeaveAndCannotReturn(t *testing.T) {
	owner, guest, roomID, guestID := roomWith(t)
	send(t, owner, messages.MODERATE_PLAYER, messages.ModeratePlayerPayload{PlayerID: guestID, Action: messages.ActionKick})
	kicked := decode[messages.RoomRefPayload](t, waitForType(t, guest, messages.ROOM_KICKED))
	if kicked.RoomID != roomID {
		t.Fatalf("room = %q", kicked.RoomID)
	}
	waitForType(t, owner, messages.PLAYER_LEFT)
	send(t, guest, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: roomID, ResultSHA256: validHash})
	if code := errorCode(t, guest); code != messages.ErrCodeBanned {
		t.Fatalf("code = %q", code)
	}
}

func TestClientsBelowTheMinimumProtocolAreRejected(t *testing.T) {
	ts := newTestServerWith(t, 2)
	old := dial(t, ts)
	send(t, old, messages.REGISTER, messages.RegisterPayload{
		PlayerName: "Ash", Password: "correct-horse-42", PasswordConfirmation: "correct-horse-42",
	})
	if code := errorCode(t, old); code != messages.ErrCodeClientOutdated {
		t.Fatalf("code = %q", code)
	}
	current := dial(t, ts)
	send(t, current, messages.REGISTER, messages.RegisterPayload{
		PlayerName: "Ash", Password: "correct-horse-42", PasswordConfirmation: "correct-horse-42", Protocol: 2,
	})
	waitForType(t, current, messages.AUTHENTICATED)
}
