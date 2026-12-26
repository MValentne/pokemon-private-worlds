package persistence_test

import (
	"path/filepath"
	"testing"

	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

func TestStorePersistsRoomsAcrossReopen(t *testing.T) {
	path := filepath.Join(t.TempDir(), "catalog.sqlite")
	store, err := persistence.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	record := persistence.RoomRecord{
		ID: "room-1", Name: "Unbound", PackageID: "unbound", PackageVersion: "2.x",
		ResultSHA256: "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
		MaxPlayers:   8, CreatedAt: 1700000000,
	}
	if err := store.SaveRoom(record); err != nil {
		t.Fatal(err)
	}
	if err := store.Close(); err != nil {
		t.Fatal(err)
	}

	reopened, err := persistence.Open(path)
	if err != nil {
		t.Fatal(err)
	}
	defer reopened.Close()
	rooms, err := reopened.ListRooms()
	if err != nil {
		t.Fatal(err)
	}
	if len(rooms) != 1 || rooms[0] != record {
		t.Fatalf("expected persisted room %+v, got %+v", record, rooms)
	}
}
