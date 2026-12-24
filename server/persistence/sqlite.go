package persistence

import (
	"database/sql"
	"fmt"
	"strings"

	_ "modernc.org/sqlite"
)

// RoomRecord es la fila persistida del catálogo de salas.
type RoomRecord struct {
	ID             string
	Name           string
	PackageID      string
	PackageVersion string
	ResultSHA256   string
	MaxPlayers     int
	OwnerName      string
	CreatedAt      int64
}

type Store struct {
	db *sql.DB
}

func Open(path string) (*Store, error) {
	db, err := sql.Open("sqlite", path)
	if err != nil {
		return nil, fmt.Errorf("open sqlite: %w", err)
	}
	db.SetMaxOpenConns(1)
	if _, err := db.Exec(`CREATE TABLE IF NOT EXISTS rooms (
		id TEXT PRIMARY KEY,
		name TEXT NOT NULL,
		package_id TEXT NOT NULL,
		package_version TEXT NOT NULL,
		result_sha256 TEXT NOT NULL,
		max_players INTEGER NOT NULL,
		owner_name TEXT NOT NULL DEFAULT '',
		created_at INTEGER NOT NULL
	)`); err != nil {
		_ = db.Close()
		return nil, fmt.Errorf("create rooms table: %w", err)
	}
	if _, err := db.Exec(`ALTER TABLE rooms ADD COLUMN owner_name TEXT NOT NULL DEFAULT ''`); err != nil && !strings.Contains(strings.ToLower(err.Error()), "duplicate column name") {
		_ = db.Close()
		return nil, fmt.Errorf("add room owner column: %w", err)
	}
	if _, err := db.Exec(`CREATE TABLE IF NOT EXISTS accounts (
		username_key TEXT PRIMARY KEY,
		username TEXT NOT NULL,
		password_salt BLOB NOT NULL,
		password_hash BLOB NOT NULL,
		password_iterations INTEGER NOT NULL,
		created_at INTEGER NOT NULL
	)`); err != nil {
		_ = db.Close()
		return nil, fmt.Errorf("create accounts table: %w", err)
	}
	return &Store{db: db}, nil
}

func (s *Store) Close() error {
	return s.db.Close()
}

func (s *Store) SaveRoom(r RoomRecord) error {
	_, err := s.db.Exec(`INSERT OR IGNORE INTO rooms
		(id, name, package_id, package_version, result_sha256, max_players, owner_name, created_at)
		VALUES (?, ?, ?, ?, ?, ?, ?, ?)`,
		r.ID, r.Name, r.PackageID, r.PackageVersion, r.ResultSHA256, r.MaxPlayers, r.OwnerName, r.CreatedAt)
	if err != nil {
		return fmt.Errorf("save room: %w", err)
	}
	return nil
}

func (s *Store) UpdateRoom(id, name string, maxPlayers int) error {
	_, err := s.db.Exec(`UPDATE rooms SET name = ?, max_players = ? WHERE id = ?`, name, maxPlayers, id)
	if err != nil {
		return fmt.Errorf("update room: %w", err)
	}
	return nil
}

func (s *Store) DeleteRoom(id string) error {
	if _, err := s.db.Exec(`DELETE FROM rooms WHERE id = ?`, id); err != nil {
		return fmt.Errorf("delete room: %w", err)
	}
	return nil
}

func (s *Store) ListRooms() ([]RoomRecord, error) {
	rows, err := s.db.Query(`SELECT id, name, package_id, package_version, result_sha256, max_players, owner_name, created_at FROM rooms ORDER BY created_at, id`)
	if err != nil {
		return nil, fmt.Errorf("list rooms: %w", err)
	}
	defer rows.Close()

	var rooms []RoomRecord
	for rows.Next() {
		var r RoomRecord
		if err := rows.Scan(&r.ID, &r.Name, &r.PackageID, &r.PackageVersion, &r.ResultSHA256, &r.MaxPlayers, &r.OwnerName, &r.CreatedAt); err != nil {
			return nil, fmt.Errorf("scan room: %w", err)
		}
		rooms = append(rooms, r)
	}
	return rooms, rows.Err()
}
