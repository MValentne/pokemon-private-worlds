package chat_test

import (
	"errors"
	"strings"
	"testing"

	"github.com/MValentne/pokemon-private-worlds/server/chat"
)

func TestChatPostDeliversToSubscribersAndKeepsHistory(t *testing.T) {
	c := chat.NewChat()
	var got []chat.Message
	unsub := c.Subscribe(func(m chat.Message) { got = append(got, m) })
	defer unsub()

	if err := c.Post("Ash", "hola mundo"); err != nil {
		t.Fatal(err)
	}
	if len(got) != 1 || got[0].User != "Ash" || got[0].Text != "hola mundo" || got[0].Timestamp == 0 {
		t.Fatalf("unexpected delivery: %+v", got)
	}
	history := c.History()
	if len(history) != 1 || history[0].Text != "hola mundo" {
		t.Fatalf("unexpected history: %+v", history)
	}
}

func TestChatRejectsInvalidNameAndTooLongMessage(t *testing.T) {
	c := chat.NewChat()
	calls := 0
	c.Subscribe(func(chat.Message) { calls++ })

	if err := c.Post("", "hola"); err == nil {
		t.Fatal("expected error for empty user")
	}
	if err := c.Post("Ash!", "hola"); err == nil {
		t.Fatal("expected error for invalid name")
	}
	if err := c.Post("Ash", "   "); err == nil {
		t.Fatal("expected error for empty message")
	}
	if err := c.Post("Ash", strings.Repeat("x", 501)); err == nil {
		t.Fatal("expected error for too long message")
	}
	if calls != 0 {
		t.Fatalf("invalid messages must not be broadcast, got %d", calls)
	}
}

func TestChatRateLimitRejectsBurstWithoutDisconnectingOthers(t *testing.T) {
	c := chat.NewChat()
	calls := 0
	c.Subscribe(func(chat.Message) { calls++ })

	var err error
	for i := 0; i < chat.RateLimit; i++ {
		if err = c.Post("Ash", "mensaje"); err != nil {
			t.Fatalf("message %d should be accepted: %v", i+1, err)
		}
	}
	if err = c.Post("Ash", "mensaje"); !errors.Is(err, chat.ErrRateLimited) {
		t.Fatalf("expected ErrRateLimited, got %v", err)
	}
	if err = c.Post("Misty", "hola"); err != nil {
		t.Fatalf("another user should not be affected: %v", err)
	}
	if calls != chat.RateLimit+1 {
		t.Fatalf("expected %d broadcasts, got %d", chat.RateLimit+1, calls)
	}
}
