package main

import (
	"context"
	"flag"
	"fmt"
	"log"
	"net"
	"net/http"
	"os"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"

	"github.com/MValentne/pokemon-private-worlds/server/api"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

func main() {
	addr := flag.String("addr", ":8080", "dirección de escucha HTTP/WebSocket")
	dbPath := flag.String("db", "data/catalog.sqlite", "ruta de la base de datos SQLite del catálogo")
	flag.Parse()
	// En el servidor público las cuentas viven en Postgres, fuera del contenedor.
	target := *dbPath
	if url := os.Getenv("DATABASE_URL"); url != "" {
		target = url
	}
	proxy := proxyFromEnv()

	listener, err := net.Listen("tcp", *addr)
	if err != nil {
		log.Fatalf("escuchar en %s: %v", *addr, err)
	}
	// docker stop envía SIGTERM; Ctrl+C envía SIGINT.
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	log.Printf("servidor escuchando en %s (WebSocket en /ws)", *addr)
	if err := run(ctx, listener, target, proxy); err != nil {
		log.Fatal(err)
	}
	log.Print("servidor detenido")
}

// proxyConfig describe el proxy que termina TLS delante del servidor, si lo hay.
type proxyConfig struct {
	trust          bool
	clientIPHeader string
}

func proxyFromEnv() proxyConfig {
	return proxyConfig{
		trust:          os.Getenv("PPW_TRUST_PROXY") == "true",
		clientIPHeader: os.Getenv("PPW_CLIENT_IP_HEADER"),
	}
}

// run sirve sobre listener hasta que se cancele ctx y cierra todo en orden.
func run(ctx context.Context, listener net.Listener, dbPath string, proxy proxyConfig) error {
	defer listener.Close()
	if !strings.Contains(dbPath, "://") {
		if err := os.MkdirAll(filepath.Dir(dbPath), 0o755); err != nil {
			return fmt.Errorf("crear directorio de datos: %w", err)
		}
	}
	store, err := persistence.Open(dbPath)
	if err != nil {
		return fmt.Errorf("abrir catálogo: %w", err)
	}
	defer store.Close()

	srv := api.NewServer(directory.NewDirectory(store), chat.NewChat(), store)
	defer srv.Close()
	srv.TrustProxy = proxy.trust
	srv.ClientIPHeader = proxy.clientIPHeader

	mux := http.NewServeMux()
	mux.Handle("/ws", srv)
	mux.HandleFunc("/healthz", func(w http.ResponseWriter, _ *http.Request) {
		w.WriteHeader(http.StatusOK)
		_, _ = w.Write([]byte("ok\n"))
	})

	httpServer := &http.Server{Handler: mux}
	served := make(chan error, 1)
	go func() { served <- httpServer.Serve(listener) }()
	select {
	case err := <-served:
		return err
	case <-ctx.Done():
	}
	shutdownCtx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	return httpServer.Shutdown(shutdownCtx)
}
