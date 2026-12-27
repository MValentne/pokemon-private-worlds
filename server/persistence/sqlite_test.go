package persistence_test

import (
	"bytes"
	"errors"
	"path/filepath"
	"strings"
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

func TestStoreKeepsAccountsAndIgnoresRepeatedRooms(t *testing.T) {
	store, err := persistence.Open(filepath.Join(t.TempDir(), "catalog.sqlite"))
	if err != nil {
		t.Fatal(err)
	}
	defer store.Close()
	if err := store.CreateAccount("ash", "Ash", []byte{1, 0, 2}, []byte{3, 0}, 7); err != nil {
		t.Fatal(err)
	}
	if err := store.CreateAccount("ash", "ASH", []byte{9}, []byte{9}, 1); !errors.Is(err, persistence.ErrAccountExists) {
		t.Fatalf("esperaba cuenta repetida, got %v", err)
	}
	got, err := store.FindAccount("ash")
	if err != nil || got.Username != "Ash" || got.PasswordIterations != 7 ||
		!bytes.Equal(got.PasswordSalt, []byte{1, 0, 2}) || !bytes.Equal(got.PasswordHash, []byte{3, 0}) {
		t.Fatalf("cuenta leída mal: %+v (%v)", got, err)
	}
	room := persistence.RoomRecord{ID: "r", Name: "Kanto", PackageID: "p", PackageVersion: "1", ResultSHA256: "h", MaxPlayers: 4, CreatedAt: 1}
	for i := 0; i < 2; i++ {
		if err := store.SaveRoom(room); err != nil {
			t.Fatal(err)
		}
	}
	if rooms, err := store.ListRooms(); err != nil || len(rooms) != 1 {
		t.Fatalf("esperaba una sala: %v %v", rooms, err)
	}
}

// Un destino de Postgres no debe tratarse como ruta de un archivo SQLite.
func TestPostgresTargetsAreNotOpenedAsFiles(t *testing.T) {
	for _, target := range []string{"postgres://u:secreto@127.0.0.1:1/d?connect_timeout=2", "postgresql://u:secreto@127.0.0.1:1/d?connect_timeout=2"} {
		store, err := persistence.Open(target)
		if err == nil {
			store.Close()
			t.Fatal("esperaba no poder conectar")
		}
		if !strings.Contains(err.Error(), "postgres") || strings.Contains(err.Error(), "secreto") {
			t.Fatalf("error inesperado: %v", err)
		}
	}
}
