package messages

import (
	"errors"
	"fmt"
	"regexp"
	"strings"
	"unicode"
)

var namePattern = regexp.MustCompile(`^[\pL\pN _-]+$`)

var ErrInvalidName = errors.New("invalid player name")

// ValidatePlayerName exige 2..24 caracteres visibles, sin caracteres de control ni símbolos.
func ValidatePlayerName(name string) error {
	trimmed := strings.TrimSpace(name)
	if len([]rune(trimmed)) < 2 || len([]rune(trimmed)) > 24 {
		return fmt.Errorf("%w: debe tener entre 2 y 24 caracteres", ErrInvalidName)
	}
	for _, r := range trimmed {
		if unicode.IsControl(r) {
			return fmt.Errorf("%w: contiene caracteres de control", ErrInvalidName)
		}
	}
	if !namePattern.MatchString(trimmed) {
		return fmt.Errorf("%w: solo letras, números, espacios, guion y guion bajo", ErrInvalidName)
	}
	return nil
}

// IsSHA256Hex comprueba un hash SHA-256 en hexadecimal (64 dígitos).
func IsSHA256Hex(s string) bool {
	if len(s) != 64 {
		return false
	}
	for _, r := range s {
		if !((r >= '0' && r <= '9') || (r >= 'a' && r <= 'f') || (r >= 'A' && r <= 'F')) {
			return false
		}
	}
	return true
}
