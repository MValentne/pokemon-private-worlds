package api_test

import (
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"

	"github.com/gorilla/websocket"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
	"github.com/MValentne/pokemon-private-worlds/server/api"
	"github.com/MValentne/pokemon-private-worlds/server/chat"
	"github.com/MValentne/pokemon-private-worlds/server/directory"
	"github.com/MValentne/pokemon-private-worlds/server/persistence"
)

const clientIPHeader = "CF-Connecting-IP"

// newProxiedServer simula un proxy remoto: el par TCP nunca es loopback.
func newProxiedServer(t *testing.T, configure func(*api.Server)) *httptest.Server {
	t.Helper()
	store, err := persistence.Open(":memory:")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = store.Close() })
	srv := api.NewServer(directory.NewDirectory(store), chat.NewChat(), store)
	configure(srv)
	ts := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		r.RemoteAddr = "10.0.0.5:40000"
		srv.ServeHTTP(w, r)
	}))
	t.Cleanup(ts.Close)
	return ts
}

func dialWith(t *testing.T, ts *httptest.Server, headers map[string]string) (*websocket.Conn, int) {
	t.Helper()
	h := http.Header{}
	for k, v := range headers {
		h.Set(k, v)
	}
	conn, resp, err := websocket.DefaultDialer.Dial("ws"+strings.TrimPrefix(ts.URL, "http")+"/ws", h)
	if err != nil {
		if resp == nil {
			t.Fatal(err)
		}
		return nil, resp.StatusCode
	}
	t.Cleanup(func() { _ = conn.Close() })
	return conn, resp.StatusCode
}

func TestForwardedProtoIsIgnoredWithoutTrustedProxy(t *testing.T) {
	ts := newProxiedServer(t, func(*api.Server) {})
	_, status := dialWith(t, ts, map[string]string{"X-Forwarded-Proto": "https"})
	if status != http.StatusUpgradeRequired {
		t.Fatalf("status = %d, want %d", status, http.StatusUpgradeRequired)
	}
}

func TestTrustedProxyRequiresHTTPS(t *testing.T) {
	ts := newProxiedServer(t, func(s *api.Server) { s.TrustProxy = true })
	cases := []struct {
		proto string
		want  int
	}{
		{"https", http.StatusSwitchingProtocols},
		{"http", http.StatusUpgradeRequired},
		{"", http.StatusUpgradeRequired},
		// El último valor es el que añade nuestro proxy.
		{"https, http", http.StatusUpgradeRequired},
	}
	for _, c := range cases {
		headers := map[string]string{}
		if c.proto != "" {
			headers["X-Forwarded-Proto"] = c.proto
		}
		if _, status := dialWith(t, ts, headers); status != c.want {
			t.Errorf("proto %q: status = %d, want %d", c.proto, status, c.want)
		}
	}
}

func TestAuthLimitIsPerClientBehindProxy(t *testing.T) {
	ts := newProxiedServer(t, func(s *api.Server) {
		s.TrustProxy = true
		s.ClientIPHeader = clientIPHeader
	})
	attempt := func(ip string) string {
		conn, status := dialWith(t, ts, map[string]string{"X-Forwarded-Proto": "https", clientIPHeader: ip})
		if conn == nil {
			t.Fatalf("conexión rechazada: %d", status)
		}
		send(t, conn, messages.LOGIN, messages.LoginPayload{PlayerName: "Nadie", Password: "wrong-password-42"})
		return errorCode(t, conn)
	}
	for i := 0; i < 10; i++ {
		attempt("203.0.113.1")
	}
	if code := attempt("203.0.113.1"); code != messages.ErrCodeAuthRateLimited {
		t.Fatalf("mismo cliente: code = %q, want %q", code, messages.ErrCodeAuthRateLimited)
	}
	if code := attempt("203.0.113.2"); code != messages.ErrCodeInvalidCredentials {
		t.Fatalf("otro cliente: code = %q, want %q", code, messages.ErrCodeInvalidCredentials)
	}
}
