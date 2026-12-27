package api

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
	"errors"
	"net"
	"net/http"
	"slices"
	"strings"
	"sync"
	"time"

	"github.com/gorilla/websocket"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/accounts"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/link"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

type Server struct {
	Dir      *directory.Directory
	Chat     *chat.Chat
	Accounts *accounts.Service
	Links    *link.Registry
	// TrustProxy acepta conexiones de un proxy que termina TLS y lo declara en
	// X-Forwarded-Proto. Solo si el puerto no es alcanzable sin pasar por él.
	TrustProxy bool
	// ClientIPHeader es la cabecera en la que ese proxy escribe la IP del cliente.
	ClientIPHeader string
	// MinProtocol rechaza clientes más viejos; 0 admite a todos.
	MinProtocol int
	upgrader    websocket.Upgrader

	mu           sync.Mutex
	clients      map[*client]struct{}
	closed       bool // tras Close no se admiten más conexiones
	unsub        func()
	authMu       sync.Mutex
	authAttempts map[string]authAttemptWindow
}

type authAttemptWindow struct {
	started time.Time
	count   int
}

type client struct {
	conn          *websocket.Conn
	id            string
	name          string
	authenticated bool
	protocol      int
	authStateMu   sync.RWMutex
	remoteIP      string
	roomMu        sync.Mutex
	roomID        string
	send          chan []byte
	done          chan struct{}
	once          sync.Once
	server        *Server
}

func (c *client) isAuthenticated() bool {
	c.authStateMu.RLock()
	defer c.authStateMu.RUnlock()
	return c.authenticated
}

func (c *client) protocolVersion() int {
	c.authStateMu.RLock()
	defer c.authStateMu.RUnlock()
	return c.protocol
}

func (c *client) currentRoom() string {
	c.roomMu.Lock()
	defer c.roomMu.Unlock()
	return c.roomID
}

func (c *client) setRoom(roomID string) {
	c.roomMu.Lock()
	c.roomID = roomID
	c.roomMu.Unlock()
}

func (c *client) takeRoom() string {
	c.roomMu.Lock()
	defer c.roomMu.Unlock()
	roomID := c.roomID
	c.roomID = ""
	return roomID
}

func NewServer(dir *directory.Directory, ch *chat.Chat, store *persistence.Store) *Server {
	s := &Server{
		Dir:          dir,
		Chat:         ch,
		Accounts:     accounts.NewService(store),
		Links:        link.NewRegistry(),
		upgrader:     websocket.Upgrader{CheckOrigin: func(*http.Request) bool { return true }},
		clients:      make(map[*client]struct{}),
		authAttempts: make(map[string]authAttemptWindow),
	}
	s.unsub = ch.Subscribe(s.broadcastChat)
	return s
}

func (s *Server) Close() {
	if s.unsub != nil {
		s.unsub()
	}
	// http.Server.Shutdown no toca las conexiones WebSocket (secuestradas).
	s.mu.Lock()
	defer s.mu.Unlock()
	s.closed = true
	for c := range s.clients {
		_ = c.conn.Close()
	}
}

func (s *Server) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if r.TLS == nil && !isLoopbackPeer(r.RemoteAddr) && !s.forwardedOverTLS(r) {
		http.Error(w, "WSS requerido para conexiones externas", http.StatusUpgradeRequired)
		return
	}
	conn, err := s.upgrader.Upgrade(w, r, nil)
	if err != nil {
		return
	}
	b := make([]byte, 8)
	if _, err := rand.Read(b); err != nil {
		_ = conn.Close()
		return
	}
	c := &client{
		conn:     conn,
		id:       hex.EncodeToString(b),
		send:     make(chan []byte, 128),
		done:     make(chan struct{}),
		server:   s,
		remoteIP: s.clientIP(r),
	}
	s.mu.Lock()
	if s.closed {
		s.mu.Unlock()
		_ = conn.Close()
		return
	}
	s.clients[c] = struct{}{}
	s.mu.Unlock()

	go c.writePump()
	c.readPump()
}

func peerIP(remoteAddr string) string {
	ip, _, err := net.SplitHostPort(remoteAddr)
	if err == nil {
		return ip
	}
	return remoteAddr
}

func (s *Server) forwardedOverTLS(r *http.Request) bool {
	if !s.TrustProxy {
		return false
	}
	// El último valor es el que añadió nuestro proxy.
	values := strings.Split(strings.Join(r.Header.Values("X-Forwarded-Proto"), ","), ",")
	return strings.TrimSpace(values[len(values)-1]) == "https"
}

func (s *Server) clientIP(r *http.Request) string {
	if s.TrustProxy && s.ClientIPHeader != "" {
		if ip := net.ParseIP(r.Header.Get(s.ClientIPHeader)); ip != nil {
			return ip.String()
		}
	}
	return peerIP(r.RemoteAddr)
}

func isLoopbackPeer(remoteAddr string) bool {
	ip := net.ParseIP(peerIP(remoteAddr))
	return ip != nil && ip.IsLoopback()
}

func (s *Server) allowAuthAttempt(peer string) bool {
	const limit = 10
	const interval = time.Minute
	now := time.Now()
	s.authMu.Lock()
	defer s.authMu.Unlock()
	window := s.authAttempts[peer]
	if window.started.IsZero() || now.Sub(window.started) >= interval {
		window = authAttemptWindow{started: now}
	}
	if window.count >= limit {
		s.authAttempts[peer] = window
		return false
	}
	window.count++
	s.authAttempts[peer] = window
	return true
}

func (c *client) close() {
	c.once.Do(func() {
		close(c.done)
		_ = c.conn.Close()
	})
}

func (c *client) enqueue(env messages.Envelope) {
	b, err := json.Marshal(env)
	if err != nil {
		return
	}
	c.push(b)
}

// push espera sitio en la cola mientras el jugador siga conectado.
func (c *client) push(b []byte) {
	select {
	case c.send <- b:
	case <-c.done:
	}
}

func deadline() time.Time {
	return time.Now().Add(5 * time.Second)
}

func (c *client) writePump() {
	defer c.close()
	for {
		select {
		case b := <-c.send:
			if err := c.conn.SetWriteDeadline(deadline()); err != nil {
				return
			}
			if err := c.conn.WriteMessage(websocket.TextMessage, b); err != nil {
				return
			}
		case <-c.done:
			return
		}
	}
}

func (c *client) readPump() {
	defer c.server.disconnect(c)
	for {
		var env messages.Envelope
		if err := c.conn.ReadJSON(&env); err != nil {
			return
		}
		c.server.handle(c, env)
	}
}

func (s *Server) disconnect(c *client) {
	s.mu.Lock()
	delete(s.clients, c)
	s.mu.Unlock()
	c.close()
	if roomID := c.takeRoom(); roomID != "" {
		if err := s.Dir.Leave(roomID, c.id); err == nil {
			s.broadcastToRoom(roomID, messages.PLAYER_LEFT, messages.PlayerEventPayload{
				RoomID: roomID, PlayerID: c.id, Name: c.name,
			}, c.id)
		}
	}
	s.closeLink(c, messages.LinkPeerLeft, "")
}

// recipients copia la lista de destinatarios: nadie encola con s.mu tomado.
func (s *Server) recipients(wanted func(*client) bool) []*client {
	s.mu.Lock()
	defer s.mu.Unlock()
	var found []*client
	for c := range s.clients {
		if wanted(c) {
			found = append(found, c)
		}
	}
	return found
}

// deliver reparte un aviso sin que un jugador lento retrase a los demás.
func deliver(to []*client, msgType string, payload any) {
	raw, err := json.Marshal(payload)
	if err != nil {
		return
	}
	b, err := json.Marshal(messages.Envelope{Type: msgType, Payload: raw})
	if err != nil {
		return
	}
	var slow []*client
	for _, c := range to {
		select {
		case c.send <- b:
		default:
			slow = append(slow, c)
		}
	}
	// La posición se vuelve a enviar enseguida: a quien va atrasado se le omite.
	if msgType == messages.PLAYER_STATE_UPDATE {
		return
	}
	for _, c := range slow {
		c.push(b)
	}
}

func (s *Server) broadcastAll(msgType string, payload any) {
	deliver(s.recipients(func(*client) bool { return true }), msgType, payload)
}

func (s *Server) broadcastAuthenticated(msgType string, payload any) {
	deliver(s.recipients((*client).isAuthenticated), msgType, payload)
}

func (s *Server) broadcastToRoom(roomID, msgType string, payload any, exceptPlayerID string) {
	room, ok := s.Dir.Get(roomID)
	if !ok {
		return
	}
	allowed := make(map[string]bool, len(room.Players()))
	for _, p := range room.Players() {
		allowed[p.ID] = true
	}
	deliver(s.recipients(func(c *client) bool { return allowed[c.id] && c.id != exceptPlayerID }), msgType, payload)
}

func (s *Server) broadcastChat(m chat.Message) {
	if m.Scope == messages.ScopeRoom {
		s.broadcastToRoom(m.RoomID, messages.CHAT_MESSAGE, m.Payload(), "")
		return
	}
	s.broadcastAll(messages.CHAT_MESSAGE, m.Payload())
}

func sendError(c *client, code, message string) {
	c.enqueue(messages.Envelope{
		Type:    messages.ERROR,
		Payload: mustJSON(messages.ErrorPayload{Code: code, Message: message}),
	})
}

func mustJSON(v any) json.RawMessage {
	b, err := json.Marshal(v)
	if err != nil {
		return json.RawMessage("{}")
	}
	return b
}

func errorCodeFor(err error) string {
	switch {
	case errors.Is(err, directory.ErrBanned):
		return messages.ErrCodeBanned
	case errors.Is(err, messages.ErrInvalidName):
		return messages.ErrCodeInvalidName
	case errors.Is(err, directory.ErrRoomNotFound):
		return messages.ErrCodeRoomNotFound
	case errors.Is(err, directory.ErrRoomNotReady):
		return messages.ErrCodeRoomNotReady
	case errors.Is(err, directory.ErrRoomFull):
		return messages.ErrCodeRoomFull
	case errors.Is(err, directory.ErrNotRoomOwner):
		return messages.ErrCodeNotRoomOwner
	case errors.Is(err, directory.ErrRoomCapacity):
		return messages.ErrCodeRoomCapacity
	case errors.Is(err, directory.ErrRoomNameTaken):
		return messages.ErrCodeRoomNameTaken
	case errors.Is(err, directory.ErrWrongPackageHash):
		return messages.ErrCodeWrongPackageHash
	case errors.Is(err, link.ErrBusy):
		return messages.ErrCodeLinkBusy
	case errors.Is(err, link.ErrNoInvite):
		return messages.ErrCodeLinkExpired
	case errors.Is(err, link.ErrSelf):
		return messages.ErrCodeInvalidMessage
	case errors.Is(err, chat.ErrMessageTooLong):
		return messages.ErrCodeMessageTooLong
	case errors.Is(err, chat.ErrRateLimited):
		return messages.ErrCodeRateLimited
	case errors.Is(err, persistence.ErrAccountExists):
		return messages.ErrCodeAccountExists
	case errors.Is(err, accounts.ErrPasswordMismatch):
		return messages.ErrCodePasswordMismatch
	default:
		return messages.ErrCodeInternal
	}
}

func otherPlayers(room *directory.Room, selfID string) []messages.PlayerRef {
	var others []messages.PlayerRef
	for _, p := range room.Players() {
		if p.ID != selfID {
			others = append(others, messages.PlayerRef{PlayerID: p.ID, Name: p.Name})
		}
	}
	slices.SortFunc(others, func(a, b messages.PlayerRef) int { return strings.Compare(a.Name, b.Name) })
	return others
}

func (s *Server) rejectOutdated(c *client, protocol int) bool {
	if protocol >= s.MinProtocol {
		return false
	}
	sendError(c, messages.ErrCodeClientOutdated, "tu versión es antigua: descarga la última")
	return true
}

func (s *Server) clientInRoom(roomID, playerID string) *client {
	s.mu.Lock()
	defer s.mu.Unlock()
	for c := range s.clients {
		if c.id == playerID && c.currentRoom() == roomID {
			return c
		}
	}
	return nil
}

// moderate deja al dueño silenciar o expulsar a alguien de su sala.
func (s *Server) moderate(c *client, env messages.Envelope) {
	var p messages.ModeratePlayerPayload
	if err := json.Unmarshal(env.Payload, &p); err != nil {
		sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
		return
	}
	room, ok := s.Dir.Get(c.currentRoom())
	if !c.authenticated || !ok || !strings.EqualFold(room.OwnerName, c.name) {
		sendError(c, messages.ErrCodeNotRoomOwner, "solo el dueño de la sala puede moderar")
		return
	}
	target := s.clientInRoom(room.ID, p.PlayerID)
	if target == nil || target == c || strings.EqualFold(target.name, c.name) {
		sendError(c, messages.ErrCodeInvalidMessage, "ese jugador no está en tu sala")
		return
	}
	notice := messages.PlayerModeratedPayload{PlayerID: target.id, Name: target.name, Action: p.Action}
	switch p.Action {
	case messages.ActionMute, messages.ActionUnmute:
		room.SetMuted(target.name, p.Action == messages.ActionMute)
		s.broadcastToRoom(room.ID, messages.PLAYER_MODERATED, notice, "")
	case messages.ActionKick:
		room.Ban(target.name)
		s.broadcastToRoom(room.ID, messages.PLAYER_MODERATED, notice, target.id)
		target.takeRoom()
		s.closeLink(target, messages.LinkPeerLeft, messages.LinkPeerLeft)
		_ = s.Dir.Leave(room.ID, target.id)
		target.enqueue(messages.Envelope{Type: messages.ROOM_KICKED, Payload: mustJSON(messages.RoomRefPayload{RoomID: room.ID})})
		s.broadcastToRoom(room.ID, messages.PLAYER_LEFT, messages.PlayerEventPayload{
			RoomID: room.ID, PlayerID: target.id, Name: target.name,
		}, "")
	default:
		sendError(c, messages.ErrCodeInvalidMessage, "acción desconocida")
	}
}

func (s *Server) handle(c *client, env messages.Envelope) {
	switch env.Type {
	case messages.REGISTER:
		if c.authenticated {
			sendError(c, messages.ErrCodeInvalidMessage, "ya inició sesión")
			return
		}
		if !s.allowAuthAttempt(c.remoteIP) {
			sendError(c, messages.ErrCodeAuthRateLimited, "demasiados intentos; espera un minuto")
			return
		}
		var p messages.RegisterPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		if s.rejectOutdated(c, p.Protocol) {
			return
		}
		name, err := s.Accounts.Register(p.PlayerName, p.Password, p.PasswordConfirmation)
		if err != nil {
			if errors.Is(err, messages.ErrInvalidName) {
				sendError(c, messages.ErrCodeInvalidName, err.Error())
			} else if errors.Is(err, messages.ErrInvalidPassword) {
				sendError(c, messages.ErrCodeInvalidPassword, err.Error())
			} else {
				sendError(c, errorCodeFor(err), "no se pudo crear la cuenta")
			}
			return
		}
		s.authenticate(c, name, p.Protocol)

	case messages.LOGIN:
		if c.authenticated {
			sendError(c, messages.ErrCodeInvalidMessage, "ya inició sesión")
			return
		}
		if !s.allowAuthAttempt(c.remoteIP) {
			sendError(c, messages.ErrCodeAuthRateLimited, "demasiados intentos; espera un minuto")
			return
		}
		var p messages.LoginPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		if s.rejectOutdated(c, p.Protocol) {
			return
		}
		name, err := s.Accounts.Login(p.PlayerName, p.Password)
		if err != nil {
			sendError(c, messages.ErrCodeInvalidCredentials, "nombre o contraseña incorrectos")
			return
		}
		s.authenticate(c, name, p.Protocol)

	case messages.GET_SERVERS:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		c.enqueue(messages.Envelope{
			Type:    messages.SERVER_LIST,
			Payload: mustJSON(messages.ServerListPayload{Rooms: s.Dir.List()}),
		})

	case messages.CREATE_ROOM:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		var p messages.CreateRoomPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		room, err := s.Dir.CreateOwnedRoom(p.Name, p.PackageID, p.PackageVersion, p.ResultSHA256, p.MaxPlayers, c.name)
		if err != nil {
			sendError(c, errorCodeFor(err), err.Error())
			return
		}
		c.enqueue(messages.Envelope{
			Type:    messages.ROOM_CREATED,
			Payload: mustJSON(messages.RoomCreatedPayload{Room: room.Info()}),
		})
		s.broadcastAuthenticated(messages.ROOM_LIST_CHANGED, nil)

	case messages.EDIT_ROOM:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		var p messages.EditRoomPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		room, err := s.Dir.UpdateRoom(p.RoomID, c.name, p.Name, p.MaxPlayers)
		if err != nil {
			sendError(c, errorCodeFor(err), err.Error())
			return
		}
		s.broadcastAuthenticated(messages.ROOM_UPDATED, messages.RoomUpdatedPayload{Room: room.Info()})

	case messages.DELETE_ROOM:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		var p messages.DeleteRoomPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		if err := s.Dir.DeleteRoom(p.RoomID, c.name); err != nil {
			sendError(c, errorCodeFor(err), err.Error())
			return
		}
		var inside []*client
		s.mu.Lock()
		for connected := range s.clients {
			if connected.currentRoom() == p.RoomID {
				connected.setRoom("")
				inside = append(inside, connected)
			}
		}
		s.mu.Unlock()
		for _, member := range inside {
			s.closeLink(member, messages.LinkPeerLeft, messages.LinkPeerLeft)
		}
		s.broadcastAuthenticated(messages.ROOM_DELETED, messages.DeleteRoomPayload{RoomID: p.RoomID})

	case messages.JOIN_ROOM:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		var p messages.JoinRoomPayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		if prev := c.takeRoom(); prev != "" {
			s.closeLink(c, messages.LinkPeerLeft, messages.LinkPeerLeft)
			_ = s.Dir.Leave(prev, c.id)
			s.broadcastToRoom(prev, messages.PLAYER_LEFT, messages.PlayerEventPayload{
				RoomID: prev, PlayerID: c.id, Name: c.name,
			}, "")
		}
		room, err := s.Dir.Join(p.RoomID, c.id, c.name, p.ResultSHA256)
		if err != nil {
			sendError(c, errorCodeFor(err), err.Error())
			return
		}
		c.setRoom(p.RoomID)
		c.enqueue(messages.Envelope{
			Type:    messages.ROOM_JOINED,
			Payload: mustJSON(messages.RoomJoinedPayload{RoomID: p.RoomID, OwnerName: room.OwnerName, Players: otherPlayers(room, c.id)}),
		})
		s.broadcastToRoom(p.RoomID, messages.PLAYER_JOINED, messages.PlayerEventPayload{
			RoomID: p.RoomID, PlayerID: c.id, Name: c.name,
		}, c.id)

	case messages.LEAVE_ROOM:
		roomID := c.takeRoom()
		if roomID == "" {
			sendError(c, messages.ErrCodeRoomNotFound, "no está en ninguna sala")
			return
		}
		s.closeLink(c, messages.LinkPeerLeft, messages.LinkPeerLeft)
		if err := s.Dir.Leave(roomID, c.id); err != nil {
			sendError(c, errorCodeFor(err), err.Error())
			return
		}
		s.broadcastToRoom(roomID, messages.PLAYER_LEFT, messages.PlayerEventPayload{
			RoomID: roomID, PlayerID: c.id, Name: c.name,
		}, "")

	case messages.PLAYER_STATE_UPDATE:
		if roomID := c.currentRoom(); roomID != "" {
			// El contenido es opaco salvo el nombre, que se toma de la sesión para
			// que nadie pueda mostrarse con el de otro.
			var state map[string]json.RawMessage
			if json.Unmarshal(env.Payload, &state) != nil || state == nil {
				return
			}
			state["player_name"] = mustJSON(c.name)
			s.broadcastToRoom(roomID, messages.PLAYER_STATE_UPDATE, state, c.id)
		}

	case messages.CHAT_MESSAGE:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		var p messages.ChatMessagePayload
		if err := json.Unmarshal(env.Payload, &p); err != nil {
			sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
			return
		}
		var err error
		if p.Scope == messages.ScopeRoom {
			room, ok := s.Dir.Get(c.currentRoom())
			if !ok {
				sendError(c, messages.ErrCodeRoomNotFound, "no está en ninguna sala")
				return
			}
			if room.IsMuted(c.name) {
				sendError(c, messages.ErrCodeMuted, "el dueño de la sala te silenció")
				return
			}
			err = s.Chat.PostScoped(c.name, p.Text, room.ID)
		} else {
			err = s.Chat.PostInRoom(c.name, p.Text, c.currentRoom())
		}
		if err != nil {
			sendError(c, errorCodeFor(err), err.Error())
		}

	case messages.MODERATE_PLAYER:
		s.moderate(c, env)

	case messages.CHAT_HISTORY:
		if !c.authenticated {
			sendError(c, messages.ErrCodeNotAuthenticated, "inicia sesión primero")
			return
		}
		items := make([]messages.ChatMessagePayload, 0)
		for _, m := range s.Chat.History() {
			items = append(items, m.Payload())
		}
		c.enqueue(messages.Envelope{
			Type:    messages.CHAT_HISTORY,
			Payload: mustJSON(messages.ChatHistoryPayload{Messages: items}),
		})

	case messages.LINK_INVITE:
		s.linkInvite(c, env)

	case messages.LINK_RESPOND:
		s.linkRespond(c, env)

	case messages.LINK_DATA, messages.LINK_PING, messages.LINK_PONG:
		s.relayLink(c, env)

	case messages.LINK_CLOSE:
		s.closeLink(c, messages.LinkPeerClosed, messages.LinkClosedSelf)

	default:
		sendError(c, messages.ErrCodeInvalidMessage, "tipo de mensaje desconocido")
	}
}

func (s *Server) authenticate(c *client, name string, protocol int) {
	c.authStateMu.Lock()
	c.protocol = protocol
	c.name = name
	c.authenticated = true
	c.authStateMu.Unlock()
	c.enqueue(messages.Envelope{
		Type:    messages.AUTHENTICATED,
		Payload: mustJSON(messages.AuthenticatedPayload{PlayerID: c.id, PlayerName: c.name}),
	})
}
