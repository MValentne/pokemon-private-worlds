package messages

import "encoding/json"

// Tipos de mensaje del protocolo WebSocket (spec §10.1).
const (
	CONNECT             = "CONNECT"
	REGISTER            = "REGISTER"
	LOGIN               = "LOGIN"
	AUTHENTICATED       = "AUTHENTICATED"
	GET_SERVERS         = "GET_SERVERS"
	SERVER_LIST         = "SERVER_LIST"
	CREATE_ROOM         = "CREATE_ROOM"
	ROOM_CREATED        = "ROOM_CREATED"
	EDIT_ROOM           = "EDIT_ROOM"
	ROOM_UPDATED        = "ROOM_UPDATED"
	DELETE_ROOM         = "DELETE_ROOM"
	ROOM_DELETED        = "ROOM_DELETED"
	ROOM_LIST_CHANGED   = "ROOM_LIST_CHANGED"
	JOIN_ROOM           = "JOIN_ROOM"
	ROOM_JOINED         = "ROOM_JOINED"
	LEAVE_ROOM          = "LEAVE_ROOM"
	PLAYER_STATE_UPDATE = "PLAYER_STATE_UPDATE"
	PLAYER_JOINED       = "PLAYER_JOINED"
	PLAYER_LEFT         = "PLAYER_LEFT"
	CHAT_MESSAGE        = "CHAT_MESSAGE"
	CHAT_HISTORY        = "CHAT_HISTORY"
	MODERATE_PLAYER     = "MODERATE_PLAYER"
	PLAYER_MODERATED    = "PLAYER_MODERATED"
	ROOM_KICKED         = "ROOM_KICKED"
	ERROR               = "ERROR"
)

// Códigos de error devueltos en ErrorPayload.
const (
	ErrCodeInvalidMessage     = "invalid_message"
	ErrCodeInvalidName        = "invalid_name"
	ErrCodeNotAuthenticated   = "not_authenticated"
	ErrCodeAccountExists      = "account_exists"
	ErrCodeInvalidCredentials = "invalid_credentials"
	ErrCodeInvalidPassword    = "invalid_password"
	ErrCodePasswordMismatch   = "password_mismatch"
	ErrCodeAuthRateLimited    = "auth_rate_limited"
	ErrCodeNotRoomOwner       = "not_room_owner"
	ErrCodeMuted              = "muted"
	ErrCodeBanned             = "banned_from_room"
	ErrCodeClientOutdated     = "client_outdated"
	ErrCodeRoomNotFound       = "room_not_found"
	ErrCodeRoomNotReady       = "room_not_ready"
	ErrCodeRoomFull           = "room_full"
	ErrCodeRoomCapacity       = "room_capacity_too_small"
	ErrCodeRoomNameTaken      = "room_name_taken"
	ErrCodeWrongPackageHash   = "wrong_package_hash"
	ErrCodeMessageTooLong     = "message_too_long"
	ErrCodeRateLimited        = "rate_limited"
	ErrCodeInternal           = "internal_error"
)

// Envelope es la envoltura común de todos los mensajes.
type Envelope struct {
	Type    string          `json:"type"`
	Payload json.RawMessage `json:"payload,omitempty"`
}

type AuthenticatedPayload struct {
	PlayerID   string `json:"player_id"`
	PlayerName string `json:"player_name"`
}

type RegisterPayload struct {
	PlayerName           string `json:"player_name"`
	Password             string `json:"password"`
	PasswordConfirmation string `json:"password_confirmation"`
	Protocol             int    `json:"protocol,omitempty"`
}

type LoginPayload struct {
	PlayerName string `json:"player_name"`
	Password   string `json:"password"`
	Protocol   int    `json:"protocol,omitempty"`
}

type CreateRoomPayload struct {
	Name           string `json:"name"`
	PackageID      string `json:"package_id"`
	PackageVersion string `json:"package_version"`
	ResultSHA256   string `json:"result_sha256"`
	MaxPlayers     int    `json:"max_players"`
}

type JoinRoomPayload struct {
	RoomID       string `json:"room_id"`
	ResultSHA256 string `json:"result_sha256"`
}

type EditRoomPayload struct {
	RoomID     string `json:"room_id"`
	Name       string `json:"name"`
	MaxPlayers int    `json:"max_players"`
}

type DeleteRoomPayload struct {
	RoomID string `json:"room_id"`
}

type LeaveRoomPayload struct {
	RoomID string `json:"room_id"`
}

type RoomInfo struct {
	ID             string `json:"id"`
	Name           string `json:"name"`
	PackageID      string `json:"package_id"`
	PackageVersion string `json:"package_version"`
	ResultSHA256   string `json:"result_sha256"`
	Players        int    `json:"players"`
	MaxPlayers     int    `json:"max_players"`
	OwnerName      string `json:"owner_name,omitempty"`
}

type ServerListPayload struct {
	Rooms []RoomInfo `json:"rooms"`
}

type RoomCreatedPayload struct {
	Room RoomInfo `json:"room"`
}

type RoomUpdatedPayload struct {
	Room RoomInfo `json:"room"`
}

type RoomJoinedPayload struct {
	RoomID    string `json:"room_id"`
	OwnerName string `json:"owner_name,omitempty"`
	// Players son los que ya estaban; no incluye a quien entra.
	Players []PlayerRef `json:"players,omitempty"`
}

type PlayerRef struct {
	PlayerID string `json:"player_id"`
	Name     string `json:"name"`
}

type PlayerEventPayload struct {
	RoomID   string `json:"room_id"`
	PlayerID string `json:"player_id"`
	Name     string `json:"name"`
}

type ChatMessagePayload struct {
	User   string `json:"user"`
	Text   string `json:"text"`
	RoomID string `json:"room_id,omitempty"`
	// Scope "room" limita el mensaje a la sala; vacío es el chat global.
	Scope     string `json:"scope,omitempty"`
	Timestamp int64  `json:"timestamp_ms"`
}

type ChatHistoryPayload struct {
	Messages []ChatMessagePayload `json:"messages"`
}

type ErrorPayload struct {
	Code    string `json:"code"`
	Message string `json:"message"`
}

// ProtocolVersion sube cuando un cambio deja sin poder jugar a los clientes viejos.
const ProtocolVersion = 1

const (
	ScopeRoom    = "room"
	ActionKick   = "kick"
	ActionMute   = "mute"
	ActionUnmute = "unmute"
)

type ModeratePlayerPayload struct {
	PlayerID string `json:"player_id"`
	Action   string `json:"action"`
}

type PlayerModeratedPayload struct {
	PlayerID string `json:"player_id"`
	Name     string `json:"name"`
	Action   string `json:"action"`
}

type RoomRefPayload struct {
	RoomID string `json:"room_id"`
}
