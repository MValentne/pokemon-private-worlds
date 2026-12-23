package directory_test

import (
	"strings"
	"testing"

	"github.com/MValentne/pokemon-private-worlds/server/directory"
)

const testSHA256 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

func TestNewRoomRejectsInvalidInput(t *testing.T) {
	if _, err := directory.NewRoom("  ", "unbound", "2.x", 8); err == nil {
		t.Fatal("expected error for empty name")
	}
	if _, err := directory.NewRoom("Unbound", "unbound", "2.x", 0); err == nil {
		t.Fatal("expected error for zero capacity")
	}
	if _, err := directory.NewRoom("Unbound", "unbound", "2.x", 33); err == nil {
		t.Fatal("expected error for capacity above limit")
	}
}

func TestRoomJoinRequiresMatchingPackageHash(t *testing.T) {
	room, err := directory.NewRoom("Mundo Unbound", "unbound", "2.x", 4)
	if err != nil {
		t.Fatal(err)
	}
	if err := room.SetResultSHA256(testSHA256); err != nil {
		t.Fatal(err)
	}
	if err := room.Join("p1", "Ash", strings.ToUpper(testSHA256)); err != nil {
		t.Fatalf("uppercase matching hash should be accepted: %v", err)
	}
	other := "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"
	if err := room.Join("p2", "Misty", other); err != directory.ErrWrongPackageHash {
		t.Fatalf("expected ErrWrongPackageHash, got %v", err)
	}
	if got := len(room.Players()); got != 1 {
		t.Fatalf("expected 1 player, got %d", got)
	}
}

func TestRoomRejectsJoinWithoutConfiguredHashAndFullCapacity(t *testing.T) {
	room, err := directory.NewRoom("Sin hash", "unbound", "2.x", 1)
	if err != nil {
		t.Fatal(err)
	}
	if err := room.Join("p1", "Ash", testSHA256); err != directory.ErrRoomNotReady {
		t.Fatalf("expected ErrRoomNotReady, got %v", err)
	}
	if err := room.SetResultSHA256(testSHA256); err != nil {
		t.Fatal(err)
	}
	if err := room.Join("p1", "Ash", testSHA256); err != nil {
		t.Fatal(err)
	}
	if err := room.Join("p2", "Misty", testSHA256); err != directory.ErrRoomFull {
		t.Fatalf("expected ErrRoomFull, got %v", err)
	}
	if err := room.SetResultSHA256("short"); err == nil {
		t.Fatal("expected error for invalid hash")
	}
}

func TestDirectoryCreateListJoinAndLeave(t *testing.T) {
	dir := directory.NewDirectory(nil)
	room, err := dir.CreateRoom("Mundo Unbound", "unbound", "2.x", testSHA256, 8)
	if err != nil {
		t.Fatal(err)
	}
	if got := dir.List(); len(got) != 1 || got[0].ID != room.ID || got[0].Players != 0 {
		t.Fatalf("unexpected catalog: %+v", got)
	}
	if _, err := dir.Join(room.ID, "p1", "Ash", testSHA256); err != nil {
		t.Fatal(err)
	}
	if got := dir.List(); len(got) != 1 || got[0].Players != 1 {
		t.Fatalf("expected 1 player in catalog, got %+v", got)
	}
	if err := dir.Leave(room.ID, "p1"); err != nil {
		t.Fatal(err)
	}
	if got := dir.List(); got[0].Players != 0 {
		t.Fatalf("expected 0 players after leave, got %+v", got)
	}
}
