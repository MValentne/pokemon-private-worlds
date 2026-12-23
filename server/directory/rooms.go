package directory

import (
	"crypto/rand"
	"encoding/hex"
	"errors"
	"fmt"
	"strings"
	"sync"
	"time"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

const maxRoomCapacity = 32

var (
	ErrWrongPackageHash = errors.New("rom sha256 does not match the room package")
	ErrRoomFull         = errors.New("room is full")
	ErrRoomNotReady     = errors.New("room has no verified package hash")
	ErrRoomNotFound     = errors.New("room not found")
	ErrAlreadyInRoom    = errors.New("player already in this room")
	ErrNotInRoom        = errors.New("player is not in this room")
)

type Player struct {
	ID   string
	Name string
}

type Room struct {
	mu             sync.RWMutex
	ID             string
	Name           string
	PackageID      string
	PackageVersion string
	resultSHA256   string
	maxPlayers     int
	createdAt      int64
	players        map[string]Player
}

func newID() (string, error) {
	b := make([]byte, 8)
	if _, err := rand.Read(b); err != nil {
		return "", err
	}
	return hex.EncodeToString(b), nil
}

func NewRoom(name, packageID, packageVersion string, maxPlayers int) (*Room, error) {
	name = strings.TrimSpace(name)
	if name == "" {
		return nil, errors.New("room name is required")
	}
	if strings.TrimSpace(packageID) == "" || strings.TrimSpace(packageVersion) == "" {
		return nil, errors.New("package id and version are required")
	}
	if maxPlayers < 1 || maxPlayers > maxRoomCapacity {
		return nil, fmt.Errorf("maxPlayers must be between 1 and %d", maxRoomCapacity)
	}
	id, err := newID()
	if err != nil {
		return nil, err
	}
	return &Room{
		ID:             id,
		Name:           name,
		PackageID:      strings.TrimSpace(packageID),
		PackageVersion: strings.TrimSpace(packageVersion),
		maxPlayers:     maxPlayers,
		createdAt:      time.Now().Unix(),
		players:        make(map[string]Player),
	}, nil
}

func (r *Room) SetResultSHA256(hash string) error {
	if !messages.IsSHA256Hex(hash) {
		return errors.New("result_sha256 must be a 64-character hex string")
	}
	r.mu.Lock()
	defer r.mu.Unlock()
	r.resultSHA256 = strings.ToLower(hash)
	return nil
}

func (r *Room) ResultSHA256() string {
	r.mu.RLock()
	defer r.mu.RUnlock()
	return r.resultSHA256
}

func (r *Room) Info() messages.RoomInfo {
	r.mu.RLock()
	defer r.mu.RUnlock()
	return messages.RoomInfo{
		ID:             r.ID,
		Name:           r.Name,
		PackageID:      r.PackageID,
		PackageVersion: r.PackageVersion,
		ResultSHA256:   r.resultSHA256,
		Players:        len(r.players),
		MaxPlayers:     r.maxPlayers,
	}
}

func (r *Room) Record() persistence.RoomRecord {
	return persistence.RoomRecord{
		ID:             r.ID,
		Name:           r.Name,
		PackageID:      r.PackageID,
		PackageVersion: r.PackageVersion,
		ResultSHA256:   r.ResultSHA256(),
		MaxPlayers:     r.maxPlayers,
		CreatedAt:      r.createdAt,
	}
}

func (r *Room) Join(playerID, name, romSHA256 string) error {
	if err := messages.ValidatePlayerName(name); err != nil {
		return err
	}
	r.mu.Lock()
	defer r.mu.Unlock()
	if r.resultSHA256 == "" {
		return ErrRoomNotReady
	}
	if !strings.EqualFold(romSHA256, r.resultSHA256) {
		return ErrWrongPackageHash
	}
	if _, exists := r.players[playerID]; exists {
		return ErrAlreadyInRoom
	}
	if len(r.players) >= r.maxPlayers {
		return ErrRoomFull
	}
	r.players[playerID] = Player{ID: playerID, Name: strings.TrimSpace(name)}
	return nil
}

func (r *Room) Leave(playerID string) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if _, exists := r.players[playerID]; !exists {
		return ErrNotInRoom
	}
	delete(r.players, playerID)
	return nil
}

func (r *Room) Players() []Player {
	r.mu.RLock()
	defer r.mu.RUnlock()
	out := make([]Player, 0, len(r.players))
	for _, p := range r.players {
		out = append(out, p)
	}
	return out
}

func (r *Room) HasPlayer(playerID string) bool {
	r.mu.RLock()
	defer r.mu.RUnlock()
	_, ok := r.players[playerID]
	return ok
}

type Directory struct {
	mu    sync.RWMutex
	rooms map[string]*Room
	store *persistence.Store
}

func NewDirectory(store *persistence.Store) *Directory {
	d := &Directory{rooms: make(map[string]*Room), store: store}
	if store != nil {
		if records, err := store.ListRooms(); err == nil {
			for _, rec := range records {
				room, err := NewRoom(rec.Name, rec.PackageID, rec.PackageVersion, rec.MaxPlayers)
				if err != nil {
					continue
				}
				room.ID = rec.ID
				room.createdAt = rec.CreatedAt
				if messages.IsSHA256Hex(rec.ResultSHA256) {
					_ = room.SetResultSHA256(rec.ResultSHA256)
				}
				d.rooms[room.ID] = room
			}
		}
	}
	return d
}

func (d *Directory) CreateRoom(name, packageID, packageVersion, resultSHA256 string, maxPlayers int) (*Room, error) {
	room, err := NewRoom(name, packageID, packageVersion, maxPlayers)
	if err != nil {
		return nil, err
	}
	if err := room.SetResultSHA256(resultSHA256); err != nil {
		return nil, err
	}
	d.mu.Lock()
	d.rooms[room.ID] = room
	d.mu.Unlock()
	if d.store != nil {
		if err := d.store.SaveRoom(room.Record()); err != nil {
			return nil, err
		}
	}
	return room, nil
}

func (d *Directory) Get(roomID string) (*Room, bool) {
	d.mu.RLock()
	defer d.mu.RUnlock()
	r, ok := d.rooms[roomID]
	return r, ok
}

func (d *Directory) List() []messages.RoomInfo {
	d.mu.RLock()
	rooms := make([]*Room, 0, len(d.rooms))
	for _, r := range d.rooms {
		rooms = append(rooms, r)
	}
	d.mu.RUnlock()
	out := make([]messages.RoomInfo, 0, len(rooms))
	for _, r := range rooms {
		out = append(out, r.Info())
	}
	return out
}

func (d *Directory) Join(roomID, playerID, name, romSHA256 string) (*Room, error) {
	room, ok := d.Get(roomID)
	if !ok {
		return nil, ErrRoomNotFound
	}
	if err := room.Join(playerID, name, romSHA256); err != nil {
		return nil, err
	}
	return room, nil
}

func (d *Directory) Leave(roomID, playerID string) error {
	room, ok := d.Get(roomID)
	if !ok {
		return ErrRoomNotFound
	}
	return room.Leave(playerID)
}
