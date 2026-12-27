package persistence

import (
	"errors"
	"testing"

	"github.com/jackc/pgx/v5"
)

type pgError string

func (e pgError) Error() string    { return string(e) }
func (e pgError) SQLState() string { return string(e) }

func TestRepeatedAccountIsRecognisedInPostgres(t *testing.T) {
	if !isUniqueConstraint(pgError("23505")) {
		t.Fatal("23505 es una clave repetida")
	}
	if isUniqueConstraint(pgError("42P01")) || isUniqueConstraint(errors.New("otro")) {
		t.Fatal("solo la clave repetida cuenta")
	}
}

// Neon entrega la URL con channel_binding, que pgx mandaría al servidor como
// un parámetro desconocido y rechazaría la conexión.
func TestNeonConnectionStringSendsNoUnknownParameters(t *testing.T) {
	url := "postgresql://u:p@ep-x.aws.neon.tech/neondb?sslmode=require&channel_binding=require"
	config, err := pgx.ParseConfig(postgresURL(url))
	if err != nil {
		t.Fatal(err)
	}
	if len(config.RuntimeParams) != 0 || config.TLSConfig == nil {
		t.Fatalf("parámetros %v, TLS %v", config.RuntimeParams, config.TLSConfig != nil)
	}
}
