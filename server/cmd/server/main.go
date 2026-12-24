package main

import (
	"flag"
	"log"
	"net/http"
	"os"
	"path/filepath"

	"github.com/MValentne/pokemon-private-worlds/server/api"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

func main() {
	addr := flag.String("addr", ":8080", "dirección de escucha HTTP/WebSocket")
	dbPath := flag.String("db", "data/catalog.sqlite", "ruta de la base de datos SQLite del catálogo")
	flag.Parse()

	if err := os.MkdirAll(filepath.Dir(*dbPath), 0o755); err != nil {
		log.Fatalf("crear directorio de datos: %v", err)
	}
	store, err := persistence.Open(*dbPath)
	if err != nil {
		log.Fatalf("abrir catálogo: %v", err)
	}
	defer store.Close()

	srv := api.NewServer(directory.NewDirectory(store), chat.NewChat(), store)
	defer srv.Close()

	mux := http.NewServeMux()
	mux.Handle("/ws", srv)
	mux.HandleFunc("/healthz", func(w http.ResponseWriter, _ *http.Request) {
		w.WriteHeader(http.StatusOK)
		_, _ = w.Write([]byte("ok\n"))
	})

	log.Printf("servidor escuchando en %s (WebSocket en /ws)", *addr)
	log.Fatal(http.ListenAndServe(*addr, mux))
}
