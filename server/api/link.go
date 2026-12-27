package api

import (
	"encoding/json"

	"github.com/MValentne/pokemon-private-worlds/protocol/messages"
)

// Mensajes del cable virtual. Nada de esto toma s.mu mientras encola: un
// destinatario lento no debe frenar al resto del servidor.

func (s *Server) clientByID(id string) *client {
	s.mu.Lock()
	defer s.mu.Unlock()
	for c := range s.clients {
		if c.id == id {
			return c
		}
	}
	return nil
}

func linkClosed(reason string) messages.Envelope {
	return messages.Envelope{Type: messages.LINK_CLOSED, Payload: mustJSON(messages.LinkClosedPayload{Reason: reason})}
}

// closeLink quita el cable de c y avisa al otro. selfReason vacío: no avisar a c.
func (s *Server) closeLink(c *client, peerReason, selfReason string) {
	peerID, ok := s.Links.Close(c.id)
	if !ok {
		return
	}
	if peer := s.clientByID(peerID); peer != nil {
		peer.enqueue(linkClosed(peerReason))
	}
	if selfReason != "" {
		c.enqueue(linkClosed(selfReason))
	}
}

// relayLink reenvía sin interpretar. Sin cable se descarta en silencio: son los
// paquetes que iban en camino cuando se cerró.
func (s *Server) relayLink(c *client, env messages.Envelope) {
	peerID, ok := s.Links.Peer(c.id)
	if !ok {
		return
	}
	if peer := s.clientByID(peerID); peer != nil {
		peer.enqueue(env)
	}
}

// linkPartner devuelve a playerID si está en la sala de c y puede usar el cable.
func (s *Server) linkPartner(c *client, playerID string) *client {
	room := c.currentRoom()
	if room == "" {
		sendError(c, messages.ErrCodeNotInRoom, "no estás en ninguna sala")
		return nil
	}
	other := s.clientInRoom(room, playerID)
	if other == nil {
		sendError(c, messages.ErrCodeNotInRoom, "ese jugador no está en tu sala")
		return nil
	}
	if c.protocolVersion() < messages.LinkProtocol {
		sendError(c, messages.ErrCodeClientOutdated, "actualiza la aplicación para usar el cable")
		return nil
	}
	if other.protocolVersion() < messages.LinkProtocol {
		sendError(c, messages.ErrCodeClientOutdated, "ese jugador usa una versión antigua")
		return nil
	}
	return other
}

func (s *Server) linkInvite(c *client, env messages.Envelope) {
	var p messages.LinkPlayerPayload
	if err := json.Unmarshal(env.Payload, &p); err != nil {
		sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
		return
	}
	other := s.linkPartner(c, p.PlayerID)
	if other == nil {
		return
	}
	if err := s.Links.Invite(c.id, other.id); err != nil {
		sendError(c, errorCodeFor(err), err.Error())
		return
	}
	other.enqueue(messages.Envelope{
		Type:    messages.LINK_INVITATION,
		Payload: mustJSON(messages.LinkInvitationPayload{PlayerID: c.id, Name: c.name}),
	})
}

func (s *Server) linkRespond(c *client, env messages.Envelope) {
	var p messages.LinkRespondPayload
	if err := json.Unmarshal(env.Payload, &p); err != nil {
		sendError(c, messages.ErrCodeInvalidMessage, "payload inválido")
		return
	}
	if !p.Accept {
		if err := s.Links.Reject(c.id, p.PlayerID); err != nil {
			sendError(c, errorCodeFor(err), err.Error())
		} else if inviter := s.clientByID(p.PlayerID); inviter != nil {
			inviter.enqueue(linkClosed(messages.LinkRejected))
		}
		return
	}
	inviter := s.linkPartner(c, p.PlayerID)
	if inviter == nil {
		return
	}
	if err := s.Links.Accept(c.id, inviter.id); err != nil {
		sendError(c, errorCodeFor(err), err.Error())
		return
	}
	// Pudo salir de la sala mientras se aceptaba: quien sale vacía su sala antes
	// de cerrar el cable, así que uno de los dos lados lo ve.
	if inviter.currentRoom() != c.currentRoom() {
		s.Links.Close(c.id)
		sendError(c, messages.ErrCodeNotInRoom, "ese jugador no está en tu sala")
		return
	}
	// Primero al invitado: el otro no puede mandar datos antes de recibir el suyo.
	open := func(to, peer *client, id int) {
		to.enqueue(messages.Envelope{
			Type:    messages.LINK_OPENED,
			Payload: mustJSON(messages.LinkOpenedPayload{PeerID: peer.id, PeerName: peer.name, ID: id}),
		})
	}
	open(c, inviter, 1)
	open(inviter, c, 0)
}
