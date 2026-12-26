package main

import (
	"context"
	"net"
	"net/http"
	"path/filepath"
	"testing"
	"time"

	"github.com/gorilla/websocket"
)

func TestRunStopsCleanlyWhenContextIsCancelled(t *testing.T) {
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	done := make(chan error, 1)
	go func() {
		done <- run(ctx, listener, filepath.Join(t.TempDir(), "data", "catalog.sqlite"), proxyConfig{})
	}()

	addr := listener.Addr().String()
	conn, _, err := websocket.DefaultDialer.Dial("ws://"+addr+"/ws", nil)
	if err != nil {
		t.Fatalf("dial: %v", err)
	}
	defer conn.Close()
	resp, err := http.Get("http://" + addr + "/healthz")
	if err != nil {
		t.Fatalf("healthz: %v", err)
	}
	resp.Body.Close()

	cancel()
	select {
	case err := <-done:
		if err != nil {
			t.Fatalf("run: %v", err)
		}
	case <-time.After(10 * time.Second):
		t.Fatal("run no terminó tras cancelar el contexto")
	}
	_ = conn.SetReadDeadline(time.Now().Add(5 * time.Second))
	_, _, err = conn.ReadMessage()
	if err == nil {
		t.Fatal("la conexión WebSocket sigue entregando mensajes")
	}
	if timeout, ok := err.(net.Error); ok && timeout.Timeout() {
		t.Fatal("la conexión WebSocket no se cerró al apagar")
	}
}

func TestProxySettingsComeFromTheEnvironment(t *testing.T) {
	t.Setenv("PPW_TRUST_PROXY", "true")
	t.Setenv("PPW_CLIENT_IP_HEADER", "CF-Connecting-IP")
	want := proxyConfig{trust: true, clientIPHeader: "CF-Connecting-IP"}
	if got := proxyFromEnv(); got != want {
		t.Fatalf("proxyFromEnv() = %+v, want %+v", got, want)
	}
	t.Setenv("PPW_TRUST_PROXY", "")
	t.Setenv("PPW_CLIENT_IP_HEADER", "")
	if got := proxyFromEnv(); got != (proxyConfig{}) {
		t.Fatalf("sin variables: %+v, want cero", got)
	}
}
