package accounts_test

import (
	"errors"
	"testing"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/accounts"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

func newTestService(t *testing.T) *accounts.Service {
	t.Helper()
	store, err := persistence.Open(":memory:")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = store.Close() })
	return accounts.NewService(store)
}

func TestRegisterAndLoginSuccess(t *testing.T) {
	svc := newTestService(t)
	username, err := svc.Register("  Ash  ", "correct-horse-42", "correct-horse-42")
	if err != nil {
		t.Fatalf("Register: %v", err)
	}
	if username != "Ash" {
		t.Fatalf("username = %q, want %q", username, "Ash")
	}

	got, err := svc.Login("ash", "correct-horse-42")
	if err != nil {
		t.Fatalf("Login: %v", err)
	}
	if got != "Ash" {
		t.Fatalf("Login username = %q, want %q", got, "Ash")
	}
}

func TestRegisterRejectsDuplicateCaseInsensitiveAndBadInput(t *testing.T) {
	svc := newTestService(t)
	if _, err := svc.Register("Ash", "correct-horse-42", "different-pass"); !errors.Is(err, accounts.ErrPasswordMismatch) {
		t.Fatalf("expected ErrPasswordMismatch, got %v", err)
	}
	if _, err := svc.Register("Ash", "short", "short"); !errors.Is(err, messages.ErrInvalidPassword) {
		t.Fatalf("expected ErrInvalidPassword, got %v", err)
	}
	if _, err := svc.Register("Ash", "correct-horse-42", "correct-horse-42"); err != nil {
		t.Fatalf("Register: %v", err)
	}
	if _, err := svc.Register("ASH", "another-valid-99", "another-valid-99"); !errors.Is(err, persistence.ErrAccountExists) {
		t.Fatalf("expected ErrAccountExists, got %v", err)
	}
}

func TestLoginRejectsWrongPasswordOrUnknownAccount(t *testing.T) {
	svc := newTestService(t)
	if _, err := svc.Register("Misty", "correct-horse-42", "correct-horse-42"); err != nil {
		t.Fatalf("Register: %v", err)
	}
	if _, err := svc.Login("Misty", "wrong-password-1"); !errors.Is(err, accounts.ErrInvalidCredentials) {
		t.Fatalf("expected ErrInvalidCredentials for wrong password, got %v", err)
	}
	if _, err := svc.Login("Brock", "correct-horse-42"); !errors.Is(err, accounts.ErrInvalidCredentials) {
		t.Fatalf("expected ErrInvalidCredentials for unknown account, got %v", err)
	}
}
