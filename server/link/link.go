// Package link empareja a dos jugadores con un cable virtual.
package link

import (
	"errors"
	"sync"
	"time"
)

// InviteTTL es lo que dura una invitación sin respuesta.
const InviteTTL = 30 * time.Second

var (
	ErrBusy     = errors.New("ese jugador ya tiene un cable conectado")
	ErrNoInvite = errors.New("la invitación caducó o ya no existe")
	ErrSelf     = errors.New("no puedes conectar el cable contigo")
)

type invite struct {
	to string
	at time.Time
}

// Registry guarda invitaciones y cables. Es seguro para uso concurrente.
type Registry struct {
	// Now permite a las pruebas mover el reloj.
	Now func() time.Time

	mu      sync.Mutex
	invites map[string]invite // por quien invita: solo la última
	peers   map[string]string // en los dos sentidos
}

func NewRegistry() *Registry {
	return &Registry{Now: time.Now, invites: make(map[string]invite), peers: make(map[string]string)}
}

func (r *Registry) busy(a, b string) bool { return r.peers[a] != "" || r.peers[b] != "" }

func (r *Registry) Invite(from, to string) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if from == to {
		return ErrSelf
	}
	if r.busy(from, to) {
		return ErrBusy
	}
	r.invites[from] = invite{to: to, at: r.Now()}
	return nil
}

// take consume la invitación de from a to, si sigue vigente.
func (r *Registry) take(to, from string) error {
	in, ok := r.invites[from]
	if !ok || in.to != to {
		return ErrNoInvite
	}
	delete(r.invites, from)
	if r.Now().Sub(in.at) >= InviteTTL {
		return ErrNoInvite
	}
	return nil
}

func (r *Registry) Accept(to, from string) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	if err := r.take(to, from); err != nil {
		return err
	}
	if r.busy(from, to) {
		return ErrBusy
	}
	r.peers[from], r.peers[to] = to, from
	delete(r.invites, to)
	return nil
}

func (r *Registry) Reject(to, from string) error {
	r.mu.Lock()
	defer r.mu.Unlock()
	return r.take(to, from)
}

func (r *Registry) Peer(id string) (string, bool) {
	r.mu.Lock()
	defer r.mu.Unlock()
	peer, ok := r.peers[id]
	return peer, ok
}

// Close quita el cable de id, si lo hay, y las invitaciones en las que participa.
func (r *Registry) Close(id string) (string, bool) {
	r.mu.Lock()
	defer r.mu.Unlock()
	for from, in := range r.invites {
		if from == id || in.to == id {
			delete(r.invites, from)
		}
	}
	peer, ok := r.peers[id]
	if ok {
		delete(r.peers, id)
		delete(r.peers, peer)
	}
	return peer, ok
}
