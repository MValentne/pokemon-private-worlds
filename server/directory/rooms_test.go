package directory_test

import (
	"errors"
	"path/filepath"
	"strings"
	"testing"

	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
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

func TestDirectoryRejectsDuplicateRoomNamesCaseInsensitive(t *testing.T) {
	dir := directory.NewDirectory(nil)
	if _, err := dir.CreateOwnedRoom("Sala de Ash", "unbound", "2.x", testSHA256, 8, "Ash"); err != nil {
		t.Fatal(err)
	}
	if _, err := dir.CreateOwnedRoom("sala de ash", "unbound", "2.x", testSHA256, 8, "Misty"); !errors.Is(err, directory.ErrRoomNameTaken) {
		t.Fatalf("expected ErrRoomNameTaken, got %v", err)
	}
}

func TestDirectoryUpdateAndDeleteRespectOwnerCapacityAndUniqueness(t *testing.T) {
	dir := directory.NewDirectory(nil)
	room1, err := dir.CreateOwnedRoom("Sala Uno", "unbound", "2.x", testSHA256, 4, "Ash")
	if err != nil {
		t.Fatal(err)
	}
	if _, err := dir.CreateOwnedRoom("Sala Dos", "unbound", "2.x", testSHA256, 4, "Misty"); err != nil {
		t.Fatal(err)
	}
	if _, err := dir.Join(room1.ID, "p1", "Ash", testSHA256); err != nil {
		t.Fatal(err)
	}
	if _, err := dir.Join(room1.ID, "p2", "Misty", testSHA256); err != nil {
		t.Fatal(err)
	}

	if _, err := dir.UpdateRoom(room1.ID, "Misty", "Hijacked", 4); !errors.Is(err, directory.ErrNotRoomOwner) {
		t.Fatalf("expected ErrNotRoomOwner, got %v", err)
	}
	if _, err := dir.UpdateRoom(room1.ID, "Ash", "SALA DOS", 4); !errors.Is(err, directory.ErrRoomNameTaken) {
		t.Fatalf("expected ErrRoomNameTaken, got %v", err)
	}
	if _, err := dir.UpdateRoom(room1.ID, "Ash", "Sala Uno", 1); !errors.Is(err, directory.ErrRoomCapacity) {
		t.Fatalf("expected ErrRoomCapacity, got %v", err)
	}
	updated, err := dir.UpdateRoom(room1.ID, "Ash", "Sala Uno Editada", 2)
	if err != nil {
		t.Fatalf("UpdateRoom: %v", err)
	}
	if info := updated.Info(); info.Name != "Sala Uno Editada" || info.MaxPlayers != 2 {
		t.Fatalf("unexpected updated info: %+v", info)
	}

	if err := dir.DeleteRoom(room1.ID, "Misty"); !errors.Is(err, directory.ErrNotRoomOwner) {
		t.Fatalf("expected ErrNotRoomOwner on delete, got %v", err)
	}
	if err := dir.DeleteRoom(room1.ID, "ash"); err != nil {
		t.Fatalf("DeleteRoom by owner (case-insensitive): %v", err)
	}
	if _, ok := dir.Get(room1.ID); ok {
		t.Fatal("deleted room should not remain in directory")
	}
}

func TestNewDirectoryRenamesLegacyDuplicateRoomsWithoutDeleting(t *testing.T) {
	path := filepath.Join(t.TempDir(), "catalog.sqlite")
	store, err := persistence.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	defer store.Close()

	for _, id := range []string{"r1", "r2"} {
		err := store.SaveRoom(persistence.RoomRecord{
			ID: id, Name: "Repetida", OwnerName: "Ash",
			PackageID: "unbound", PackageVersion: "2.x",
			ResultSHA256: testSHA256, MaxPlayers: 4, CreatedAt: 1700000000,
		})
		if err != nil {
			t.Fatal(err)
		}
	}

	dir := directory.NewDirectory(store)
	rooms := dir.List()
	if len(rooms) != 2 {
		t.Fatalf("expected 2 rooms preserved, got %d", len(rooms))
	}
	if strings.EqualFold(rooms[0].Name, rooms[1].Name) {
		t.Fatalf("expected deduplicated names, got %q and %q", rooms[0].Name, rooms[1].Name)
	}
}
