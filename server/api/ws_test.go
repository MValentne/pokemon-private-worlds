package api_test

import (
	"encoding/json"
	"net"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	"github.com/gorilla/websocket"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/api"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

const (
	validHash   = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
	invalidHash = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"
)

func newTestServer(t *testing.T) *httptest.Server {
	t.Helper()
	return newTestServerWith(t, 0)
}

func newTestServerWith(t *testing.T, minProtocol int) *httptest.Server {
	t.Helper()
	store, err := persistence.Open(":memory:")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = store.Close() })
	dir := directory.NewDirectory(store)
	srv := api.NewServer(dir, chat.NewChat(), store)
	srv.MinProtocol = minProtocol
	ts := httptest.NewServer(srv)
	t.Cleanup(ts.Close)
	return ts
}

func dial(t *testing.T, ts *httptest.Server) *websocket.Conn {
	t.Helper()
	conn, _, err := websocket.DefaultDialer.Dial("ws"+strings.TrimPrefix(ts.URL, "http")+"/ws", nil)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = conn.Close() })
	return conn
}

func send(t *testing.T, conn *websocket.Conn, msgType string, payload any) {
	t.Helper()
	var raw json.RawMessage
	if payload != nil {
		var err error
		raw, err = json.Marshal(payload)
		if err != nil {
			t.Fatal(err)
		}
	}
	if err := conn.WriteJSON(messages.Envelope{Type: msgType, Payload: raw}); err != nil {
		t.Fatal(err)
	}
}

func nextEnvelope(t *testing.T, conn *websocket.Conn) messages.Envelope {
	t.Helper()
	// Holgado a propósito: cada registro calcula PBKDF2 y con -race tarda ~3 s.
	if err := conn.SetReadDeadline(time.Now().Add(15 * time.Second)); err != nil {
		t.Fatal(err)
	}
	var env messages.Envelope
	if err := conn.ReadJSON(&env); err != nil {
		t.Fatalf("reading envelope: %v", err)
	}
	return env
}

func waitForType(t *testing.T, conn *websocket.Conn, msgType string) messages.Envelope {
	t.Helper()
	for i := 0; i < 10; i++ {
		env := nextEnvelope(t, conn)
		if env.Type == msgType {
			return env
		}
	}
	t.Fatalf("did not receive %s", msgType)
	return messages.Envelope{}
}

func decode[T any](t *testing.T, env messages.Envelope) T {
	t.Helper()
	var p T
	if err := json.Unmarshal(env.Payload, &p); err != nil {
		t.Fatalf("decoding %s payload: %v", env.Type, err)
	}
	return p
}

func errorCode(t *testing.T, conn *websocket.Conn) string {
	t.Helper()
	env := waitForType(t, conn, messages.ERROR)
	return decode[messages.ErrorPayload](t, env).Code
}

func auth(t *testing.T, conn *websocket.Conn, name string) {
	t.Helper()
	send(t, conn, messages.REGISTER, messages.RegisterPayload{
		PlayerName: name, Password: "correct-horse-42", PasswordConfirmation: "correct-horse-42",
	})
	got := decode[messages.AuthenticatedPayload](t, waitForType(t, conn, messages.AUTHENTICATED))
	if got.PlayerName != name || got.PlayerID == "" {
		t.Fatalf("unexpected authenticated account: %+v", got)
	}
}

func TestLoginAndRegistrationRequireValidCredentials(t *testing.T) {
	ts := newTestServer(t)
	registration := dial(t, ts)
	send(t, registration, messages.REGISTER, messages.RegisterPayload{
		PlayerName: "Pikachu", Password: "correct-horse-42", PasswordConfirmation: "different-horse-42",
	})
	if code := errorCode(t, registration); code != messages.ErrCodePasswordMismatch {
		t.Fatalf("registration mismatch code = %q, want %q", code, messages.ErrCodePasswordMismatch)
	}
	send(t, registration, messages.REGISTER, messages.RegisterPayload{
		PlayerName: "Pikachu", Password: "correct-horse-42", PasswordConfirmation: "correct-horse-42",
	})
	registered := decode[messages.AuthenticatedPayload](t, waitForType(t, registration, messages.AUTHENTICATED))
	if registered.PlayerName != "Pikachu" || registered.PlayerID == "" {
		t.Fatalf("unexpected registration response: %+v", registered)
	}

	login := dial(t, ts)
	send(t, login, messages.LOGIN, messages.LoginPayload{PlayerName: "Pikachu", Password: "wrong-password-42"})
	if code := errorCode(t, login); code != messages.ErrCodeInvalidCredentials {
		t.Fatalf("wrong password code = %q, want %q", code, messages.ErrCodeInvalidCredentials)
	}
	send(t, login, messages.GET_SERVERS, nil)
	if code := errorCode(t, login); code != messages.ErrCodeNotAuthenticated {
		t.Fatalf("wrong-password connection got code %q, want %q", code, messages.ErrCodeNotAuthenticated)
	}

	send(t, login, messages.LOGIN, messages.LoginPayload{PlayerName: "Pikachu", Password: "correct-horse-42"})
	loggedIn := decode[messages.AuthenticatedPayload](t, waitForType(t, login, messages.AUTHENTICATED))
	if loggedIn.PlayerName != "Pikachu" || loggedIn.PlayerID == "" {
		t.Fatalf("unexpected login response: %+v", loggedIn)
	}
}

func TestCreateAndJoinPublicRoom(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")

	send(t, a, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Unbound Público", PackageID: "unbound", PackageVersion: "2.x",
		ResultSHA256: validHash, MaxPlayers: 8,
	})
	created := decode[messages.RoomCreatedPayload](t, waitForType(t, a, messages.ROOM_CREATED))
	if created.Room.ID == "" || created.Room.ResultSHA256 != validHash {
		t.Fatalf("unexpected created room: %+v", created)
	}

	send(t, a, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: validHash})
	waitForType(t, a, messages.ROOM_JOINED)

	send(t, b, messages.GET_SERVERS, nil)
	list := decode[messages.ServerListPayload](t, waitForType(t, b, messages.SERVER_LIST))
	if len(list.Rooms) != 1 || list.Rooms[0].Players != 1 {
		t.Fatalf("unexpected catalog: %+v", list.Rooms)
	}

	send(t, b, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: validHash})
	waitForType(t, b, messages.ROOM_JOINED)
	waitForType(t, a, messages.PLAYER_JOINED)

	send(t, b, messages.LEAVE_ROOM, messages.LeaveRoomPayload{RoomID: created.Room.ID})
	waitForType(t, a, messages.PLAYER_LEFT)
	send(t, a, messages.GET_SERVERS, nil)
	list = decode[messages.ServerListPayload](t, waitForType(t, a, messages.SERVER_LIST))
	if len(list.Rooms) != 1 || list.Rooms[0].Players != 1 {
		t.Fatalf("expected 1 player after leave, got %+v", list.Rooms)
	}
}

func TestPlayerStateCarriesTheAuthenticatedName(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")

	send(t, a, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Unbound", PackageID: "unbound", PackageVersion: "2.x",
		ResultSHA256: validHash, MaxPlayers: 8,
	})
	created := decode[messages.RoomCreatedPayload](t, waitForType(t, a, messages.ROOM_CREATED))
	for _, conn := range []*websocket.Conn{a, b} {
		send(t, conn, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: validHash})
		waitForType(t, conn, messages.ROOM_JOINED)
	}

	// El nombre lo pone el servidor: un cliente no puede hacerse pasar por otro.
	send(t, b, messages.PLAYER_STATE_UPDATE, map[string]any{"x": 7, "player_name": "Ash"})
	got := decode[map[string]any](t, waitForType(t, a, messages.PLAYER_STATE_UPDATE))
	if got["player_name"] != "Misty" || got["x"] != float64(7) {
		t.Fatalf("estado reenviado = %v", got)
	}
}

func TestJoinRejectsWrongPackageHash(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")

	send(t, a, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Unbound", PackageID: "unbound", PackageVersion: "2.x",
		ResultSHA256: validHash, MaxPlayers: 8,
	})
	created := decode[messages.RoomCreatedPayload](t, waitForType(t, a, messages.ROOM_CREATED))
	send(t, a, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: validHash})
	waitForType(t, a, messages.ROOM_JOINED)

	send(t, b, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: invalidHash})
	if code := errorCode(t, b); code != messages.ErrCodeWrongPackageHash {
		t.Fatalf("expected %s, got %s", messages.ErrCodeWrongPackageHash, code)
	}

	send(t, b, messages.GET_SERVERS, nil)
	list := decode[messages.ServerListPayload](t, waitForType(t, b, messages.SERVER_LIST))
	if len(list.Rooms) != 1 || list.Rooms[0].Players != 1 {
		t.Fatalf("rejected join must not add player, got %+v", list.Rooms)
	}
}

func TestChatBroadcastsToAllClients(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")

	send(t, a, messages.CHAT_MESSAGE, messages.ChatMessagePayload{User: "Ash", Text: "hola a todos"})
	for _, conn := range []*websocket.Conn{a, b} {
		msg := decode[messages.ChatMessagePayload](t, waitForType(t, conn, messages.CHAT_MESSAGE))
		if msg.User != "Ash" || msg.Text != "hola a todos" {
			t.Fatalf("unexpected chat message: %+v", msg)
		}
	}

	send(t, b, messages.CHAT_HISTORY, nil)
	history := decode[messages.ChatHistoryPayload](t, waitForType(t, b, messages.CHAT_HISTORY))
	if len(history.Messages) != 1 || history.Messages[0].Text != "hola a todos" {
		t.Fatalf("unexpected history: %+v", history.Messages)
	}
}

func TestChatRateLimit(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")

	for i := 0; i < chat.RateLimit; i++ {
		send(t, a, messages.CHAT_MESSAGE, messages.ChatMessagePayload{User: "Ash", Text: "spam"})
	}
	for i := 0; i < chat.RateLimit; i++ {
		decode[messages.ChatMessagePayload](t, waitForType(t, b, messages.CHAT_MESSAGE))
	}

	send(t, a, messages.CHAT_MESSAGE, messages.ChatMessagePayload{User: "Ash", Text: "spam"})
	if code := errorCode(t, a); code != messages.ErrCodeRateLimited {
		t.Fatalf("expected %s, got %s", messages.ErrCodeRateLimited, code)
	}
	// La conexión sigue viva y otros usuarios no fueron desconectados.
	send(t, a, messages.GET_SERVERS, nil)
	waitForType(t, a, messages.SERVER_LIST)
	send(t, b, messages.CHAT_MESSAGE, messages.ChatMessagePayload{User: "Misty", Text: "hola"})
	decode[messages.ChatMessagePayload](t, waitForType(t, a, messages.CHAT_MESSAGE))
}

func TestDisconnectRemovesPlayerFromRoom(t *testing.T) {
	ts := newTestServer(t)
	a := dial(t, ts)
	b := dial(t, ts)
	c := dial(t, ts)
	auth(t, a, "Ash")
	auth(t, b, "Misty")
	auth(t, c, "Brock")

	send(t, a, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Unbound", PackageID: "unbound", PackageVersion: "2.x",
		ResultSHA256: validHash, MaxPlayers: 8,
	})
	created := decode[messages.RoomCreatedPayload](t, waitForType(t, a, messages.ROOM_CREATED))
	for _, conn := range []*websocket.Conn{a, b} {
		send(t, conn, messages.JOIN_ROOM, messages.JoinRoomPayload{RoomID: created.Room.ID, ResultSHA256: validHash})
		waitForType(t, conn, messages.ROOM_JOINED)
	}
	waitForType(t, a, messages.PLAYER_JOINED)

	_ = a.Close()
	waitForType(t, b, messages.PLAYER_LEFT)

	deadline := time.Now().Add(2 * time.Second)
	for {
		send(t, c, messages.GET_SERVERS, nil)
		list := decode[messages.ServerListPayload](t, waitForType(t, c, messages.SERVER_LIST))
		if len(list.Rooms) == 1 && list.Rooms[0].Players == 1 {
			break
		}
		if time.Now().After(deadline) {
			t.Fatalf("room did not release disconnected player: %+v", list.Rooms)
		}
		time.Sleep(20 * time.Millisecond)
	}
}

// Una conexión que entra mientras el servidor se apaga no puede quedar abierta.
func TestConnectionsArrivingAfterCloseAreDropped(t *testing.T) {
	store, err := persistence.Open(":memory:")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = store.Close() })
	srv := api.NewServer(directory.NewDirectory(store), chat.NewChat(), store)
	ts := httptest.NewServer(srv)
	t.Cleanup(ts.Close)
	srv.Close()

	conn := dial(t, ts)
	_ = conn.SetReadDeadline(time.Now().Add(5 * time.Second))
	_, _, err = conn.ReadMessage()
	if timeout, ok := err.(net.Error); err == nil || (ok && timeout.Timeout()) {
		t.Fatalf("la conexión sigue abierta: %v", err)
	}
}

func TestRoomJoinedListsThePlayersAlreadyInside(t *testing.T) {
	ts := newTestServer(t)
	first, second := dial(t, ts), dial(t, ts)
	auth(t, first, "Ash")
	auth(t, second, "Misty")
	send(t, first, messages.CREATE_ROOM, messages.CreateRoomPayload{
		Name: "Kanto", PackageID: "pokemon_unbound", PackageVersion: "1", ResultSHA256: validHash, MaxPlayers: 8,
	})
	roomID := decode[messages.RoomCreatedPayload](t, waitForType(t, first, messages.ROOM_CREATED)).Room.ID
	join := messages.JoinRoomPayload{RoomID: roomID, ResultSHA256: validHash}

	send(t, first, messages.JOIN_ROOM, join)
	alone := decode[messages.RoomJoinedPayload](t, waitForType(t, first, messages.ROOM_JOINED))
	if len(alone.Players) != 0 {
		t.Fatalf("sala vacía: players = %+v", alone.Players)
	}
	send(t, second, messages.JOIN_ROOM, join)
	got := decode[messages.RoomJoinedPayload](t, waitForType(t, second, messages.ROOM_JOINED))
	if len(got.Players) != 1 || got.Players[0].Name != "Ash" || got.Players[0].PlayerID == "" {
		t.Fatalf("players = %+v, want solo Ash", got.Players)
	}
}
