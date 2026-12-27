package link

import (
	"errors"
	"testing"
	"time"
)

func peerOf(r *Registry, id string) string {
	p, _ := r.Peer(id)
	return p
}

func TestAcceptingAnInvitationConnectsBoth(t *testing.T) {
	r := NewRegistry()
	if err := r.Invite("a", "b"); err != nil {
		t.Fatal(err)
	}
	if peerOf(r, "a") != "" {
		t.Fatal("invitar no conecta")
	}
	if err := r.Accept("b", "a"); err != nil {
		t.Fatal(err)
	}
	if peerOf(r, "a") != "b" || peerOf(r, "b") != "a" {
		t.Fatalf("peers = %q, %q", peerOf(r, "a"), peerOf(r, "b"))
	}
}

func TestOnlyTheInvitedPlayerCanAnswer(t *testing.T) {
	r := NewRegistry()
	_ = r.Invite("a", "b")
	if err := r.Accept("c", "a"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("err = %v", err)
	}
	if err := r.Reject("c", "a"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("err = %v", err)
	}
}

func TestRejectingRemovesTheInvitation(t *testing.T) {
	r := NewRegistry()
	_ = r.Invite("a", "b")
	if err := r.Reject("b", "a"); err != nil {
		t.Fatal(err)
	}
	if err := r.Accept("b", "a"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("err = %v", err)
	}
}

func TestInvitationsExpire(t *testing.T) {
	now := time.Unix(0, 0)
	r := NewRegistry()
	r.Now = func() time.Time { return now }
	_ = r.Invite("a", "b")
	now = now.Add(InviteTTL)
	if err := r.Accept("b", "a"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("err = %v", err)
	}
}

func TestOneCablePerPlayer(t *testing.T) {
	r := NewRegistry()
	_ = r.Invite("c", "a") // pendiente antes de que a tenga cable
	_ = r.Invite("a", "b")
	if err := r.Accept("b", "a"); err != nil {
		t.Fatal(err)
	}
	for _, pair := range [][2]string{{"a", "c"}, {"c", "a"}, {"c", "b"}} {
		if err := r.Invite(pair[0], pair[1]); !errors.Is(err, ErrBusy) {
			t.Fatalf("Invite%v = %v", pair, err)
		}
	}
	if err := r.Accept("a", "c"); err == nil {
		t.Fatal("a ya tiene cable y aceptó otro")
	}
	if err := r.Invite("d", "d"); !errors.Is(err, ErrSelf) {
		t.Fatalf("err = %v", err)
	}
}

func TestClosingFreesBothAndDropsInvitations(t *testing.T) {
	r := NewRegistry()
	_ = r.Invite("a", "b")
	_ = r.Accept("b", "a")
	if peer, ok := r.Close("b"); !ok || peer != "a" {
		t.Fatalf("Close = %q, %v", peer, ok)
	}
	if peerOf(r, "a") != "" || peerOf(r, "b") != "" {
		t.Fatal("el cable sigue puesto")
	}
	_ = r.Invite("a", "c")
	_ = r.Invite("d", "a")
	if _, ok := r.Close("a"); ok {
		t.Fatal("no había cable")
	}
	if err := r.Accept("c", "a"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("la invitación enviada sigue viva: %v", err)
	}
	if err := r.Accept("a", "d"); !errors.Is(err, ErrNoInvite) {
		t.Fatalf("la invitación recibida sigue viva: %v", err)
	}
}
