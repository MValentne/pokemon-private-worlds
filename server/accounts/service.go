package accounts

import (
	"crypto/pbkdf2"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"errors"
	"strings"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

const (
	passwordIterations = 600_000
	passwordSaltSize   = 16
	passwordHashSize   = 32
)

var (
	ErrInvalidCredentials = errors.New("invalid credentials")
	ErrPasswordMismatch   = errors.New("password confirmation does not match")
)

type Service struct {
	store *persistence.Store
}

func NewService(store *persistence.Store) *Service {
	return &Service{store: store}
}

func usernameKey(name string) string {
	return strings.ToLower(strings.TrimSpace(name))
}

func (s *Service) Register(name, password, confirmation string) (string, error) {
	name = strings.TrimSpace(name)
	if err := messages.ValidatePlayerName(name); err != nil {
		return "", err
	}
	if err := messages.ValidatePassword(password); err != nil {
		return "", err
	}
	if password != confirmation {
		return "", ErrPasswordMismatch
	}

	salt := make([]byte, passwordSaltSize)
	if _, err := rand.Read(salt); err != nil {
		return "", err
	}
	hash, err := pbkdf2.Key(sha256.New, password, salt, passwordIterations, passwordHashSize)
	if err != nil {
		return "", err
	}
	if err := s.store.CreateAccount(usernameKey(name), name, salt, hash, passwordIterations); err != nil {
		return "", err
	}
	return name, nil
}

func (s *Service) Login(name, password string) (string, error) {
	name = strings.TrimSpace(name)
	if err := messages.ValidatePlayerName(name); err != nil {
		return "", ErrInvalidCredentials
	}
	if err := messages.ValidatePassword(password); err != nil {
		return "", ErrInvalidCredentials
	}

	account, err := s.store.FindAccount(usernameKey(name))
	if err != nil {
		return "", ErrInvalidCredentials
	}
	derived, err := pbkdf2.Key(sha256.New, password, account.PasswordSalt,
		account.PasswordIterations, len(account.PasswordHash))
	if err != nil || subtle.ConstantTimeCompare(derived, account.PasswordHash) != 1 {
		return "", ErrInvalidCredentials
	}
	return account.Username, nil
}
