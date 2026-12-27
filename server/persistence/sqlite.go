package persistence

import (
	"database/sql"
	"fmt"
	"net/url"
	"strings"
	"time"

	_ "github.com/jackc/pgx/v5/stdlib"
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

// Open abre el catálogo: una URL postgres:// usa esa base; cualquier otra cosa
// es la ruta de un archivo SQLite. Las consultas sirven para las dos.
func Open(target string) (*Store, error) {
	if strings.HasPrefix(target, "postgres://") || strings.HasPrefix(target, "postgresql://") {
		return openPostgres(target)
	}
	db, err := sql.Open("sqlite", target)
	if err != nil {
		return nil, fmt.Errorf("open sqlite: %w", err)
	}
	db.SetMaxOpenConns(1)
	if err := createTables(db, "BLOB"); err != nil {
		_ = db.Close()
		return nil, err
	}
	// Catálogos creados antes de que las salas tuvieran dueño.
	if _, err := db.Exec(`ALTER TABLE rooms ADD COLUMN owner_name TEXT NOT NULL DEFAULT ''`); err != nil && !strings.Contains(strings.ToLower(err.Error()), "duplicate column name") {
		_ = db.Close()
		return nil, fmt.Errorf("add room owner column: %w", err)
	}
	return &Store{db: db}, nil
}

// postgresURL quita lo que pgx no conoce; el cifrado lo sigue exigiendo sslmode.
func postgresURL(target string) string {
	parsed, err := url.Parse(target)
	if err != nil {
		return target
	}
	query := parsed.Query()
	query.Del("channel_binding")
	parsed.RawQuery = query.Encode()
	return parsed.String()
}

func openPostgres(target string) (*Store, error) {
	db, err := sql.Open("pgx", postgresURL(target))
	if err != nil {
		return nil, fmt.Errorf("open postgres: %w", err)
	}
	db.SetMaxOpenConns(4)
	// La base gratuita se duerme y corta las conexiones ociosas.
	db.SetConnMaxIdleTime(time.Minute)
	if err := createTables(db, "BYTEA"); err != nil {
		_ = db.Close()
		return nil, fmt.Errorf("postgres: %w", err)
	}
	return &Store{db: db}, nil
}

func createTables(db *sql.DB, bytesType string) error {
	if _, err := db.Exec(`CREATE TABLE IF NOT EXISTS rooms (
		id TEXT PRIMARY KEY,
		name TEXT NOT NULL,
		package_id TEXT NOT NULL,
		package_version TEXT NOT NULL,
		result_sha256 TEXT NOT NULL,
		max_players INTEGER NOT NULL,
		owner_name TEXT NOT NULL DEFAULT '',
		created_at BIGINT NOT NULL
	)`); err != nil {
		return fmt.Errorf("create rooms table: %w", err)
	}
	if _, err := db.Exec(`CREATE TABLE IF NOT EXISTS accounts (
		username_key TEXT PRIMARY KEY,
		username TEXT NOT NULL,
		password_salt ` + bytesType + ` NOT NULL,
		password_hash ` + bytesType + ` NOT NULL,
		password_iterations INTEGER NOT NULL,
		created_at BIGINT NOT NULL
	)`); err != nil {
		return fmt.Errorf("create accounts table: %w", err)
	}
	return nil
}

func (s *Store) Close() error {
	return s.db.Close()
}

func (s *Store) SaveRoom(r RoomRecord) error {
	_, err := s.db.Exec(`INSERT INTO rooms
		(id, name, package_id, package_version, result_sha256, max_players, owner_name, created_at)
		VALUES ($1, $2, $3, $4, $5, $6, $7, $8) ON CONFLICT (id) DO NOTHING`,
		r.ID, r.Name, r.PackageID, r.PackageVersion, r.ResultSHA256, r.MaxPlayers, r.OwnerName, r.CreatedAt)
	if err != nil {
		return fmt.Errorf("save room: %w", err)
	}
	return nil
}

func (s *Store) UpdateRoom(id, name string, maxPlayers int) error {
	_, err := s.db.Exec(`UPDATE rooms SET name = $1, max_players = $2 WHERE id = $3`, name, maxPlayers, id)
	if err != nil {
		return fmt.Errorf("update room: %w", err)
	}
	return nil
}

func (s *Store) DeleteRoom(id string) error {
	if _, err := s.db.Exec(`DELETE FROM rooms WHERE id = $1`, id); err != nil {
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
