package persistence

import (
	"database/sql"
	"errors"
	"fmt"
)

var ErrAccountExists = errors.New("account already exists")
var ErrAccountNotFound = errors.New("account not found")

type AccountRecord struct {
	Username           string
	PasswordSalt       []byte
	PasswordHash       []byte
	PasswordIterations int
}

func (s *Store) CreateAccount(usernameKey, username string, salt, passwordHash []byte, iterations int) error {
	_, err := s.db.Exec(`INSERT INTO accounts
		(username_key, username, password_salt, password_hash, password_iterations, created_at)
		VALUES (?, ?, ?, ?, ?, unixepoch())`,
		usernameKey, username, salt, passwordHash, iterations)
	if err != nil {
		if isUniqueConstraint(err) {
			return ErrAccountExists
		}
		return fmt.Errorf("create account: %w", err)
	}
	return nil
}

func (s *Store) FindAccount(usernameKey string) (AccountRecord, error) {
	var account AccountRecord
	err := s.db.QueryRow(`SELECT username, password_salt, password_hash, password_iterations
		FROM accounts WHERE username_key = ?`, usernameKey).Scan(
		&account.Username, &account.PasswordSalt, &account.PasswordHash, &account.PasswordIterations)
	if errors.Is(err, sql.ErrNoRows) {
		return AccountRecord{}, ErrAccountNotFound
	}
	if err != nil {
		return AccountRecord{}, fmt.Errorf("find account: %w", err)
	}
	return account, nil
}

func isUniqueConstraint(err error) bool {
	var sqliteErr interface{ Code() int }
	if errors.As(err, &sqliteErr) {
		return sqliteErr.Code() == 2067 || sqliteErr.Code() == 1555
	}
	return false
}
