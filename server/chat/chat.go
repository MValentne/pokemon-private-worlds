package chat

import (
	"errors"
	"fmt"
	"strings"
	"sync"
	"time"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
)

const (
	MaxMessageLength = 500
	RateLimit        = 5
	RateWindow       = 2 * time.Second
	maxHistory       = 50
)

var (
	ErrRateLimited    = errors.New("chat rate limit exceeded")
	ErrMessageTooLong = errors.New("chat message too long")
	ErrEmptyMessage   = errors.New("chat message is empty")
)

type Message struct {
	User      string
	Text      string
	RoomID    string
	Scope     string
	Timestamp int64
}

func (m Message) Payload() messages.ChatMessagePayload {
	return messages.ChatMessagePayload{
		User: m.User, Text: m.Text, RoomID: m.RoomID, Scope: m.Scope, Timestamp: m.Timestamp,
	}
}

type Chat struct {
	mu          sync.Mutex
	history     []Message
	hits        map[string][]time.Time
	subscribers map[int]func(Message)
	nextSubID   int
}

func NewChat() *Chat {
	return &Chat{
		hits:        make(map[string][]time.Time),
		subscribers: make(map[int]func(Message)),
	}
}

func (c *Chat) Subscribe(fn func(Message)) func() {
	c.mu.Lock()
	id := c.nextSubID
	c.nextSubID++
	c.subscribers[id] = fn
	c.mu.Unlock()
	return func() {
		c.mu.Lock()
		delete(c.subscribers, id)
		c.mu.Unlock()
	}
}

// Post valida nombre, longitud y frecuencia antes de guardar y difundir el mensaje.
func (c *Chat) Post(user, text string) error {
	return c.PostInRoom(user, text, "")
}

func (c *Chat) PostInRoom(user, text, roomID string) error {
	return c.post(user, text, roomID, "")
}

// PostScoped publica solo para una sala: no entra en el historial global.
func (c *Chat) PostScoped(user, text, roomID string) error {
	return c.post(user, text, roomID, messages.ScopeRoom)
}

func (c *Chat) post(user, text, roomID, scope string) error {
	if err := messages.ValidatePlayerName(user); err != nil {
		return err
	}
	text = strings.TrimSpace(text)
	if text == "" {
		return ErrEmptyMessage
	}
	if len([]rune(text)) > MaxMessageLength {
		return ErrMessageTooLong
	}
	user = strings.TrimSpace(user)

	now := time.Now()
	c.mu.Lock()
	recent := c.hits[user][:0]
	for _, t := range c.hits[user] {
		if now.Sub(t) < RateWindow {
			recent = append(recent, t)
		}
	}
	if len(recent) >= RateLimit {
		c.hits[user] = recent
		c.mu.Unlock()
		return fmt.Errorf("%w: máximo %d mensajes cada %s", ErrRateLimited, RateLimit, RateWindow)
	}
	c.hits[user] = append(recent, now)

	msg := Message{User: user, Text: text, RoomID: roomID, Scope: scope, Timestamp: now.UnixMilli()}
	if scope == "" {
		c.history = append(c.history, msg)
		if len(c.history) > maxHistory {
			c.history = append([]Message(nil), c.history[len(c.history)-maxHistory:]...)
		}
	}
	subs := make([]func(Message), 0, len(c.subscribers))
	for _, fn := range c.subscribers {
		subs = append(subs, fn)
	}
	c.mu.Unlock()

	for _, fn := range subs {
		fn(msg)
	}
	return nil
}

func (c *Chat) History() []Message {
	c.mu.Lock()
	defer c.mu.Unlock()
	return append([]Message(nil), c.history...)
}
