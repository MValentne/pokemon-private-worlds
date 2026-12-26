# Despliegue del servicio central

El servicio es un binario Go estático (`server/cmd/server`) con WebSocket en `/ws` y healthcheck en `/healthz`. No distribuye ROMs ni parches: solo coordina salas, catálogo SQLite y chat.

## Imagen Docker reproducible

Desde la raíz del repo:

```bash
docker build -f infrastructure/docker/Dockerfile -t ppw-server .
docker run -d --name ppw-server --restart unless-stopped --network host \
  -v ppw-data:/data ppw-server -addr 127.0.0.1:8080
```

**No publiques el puerto con `-p`.** El servidor solo acepta WebSocket con TLS o desde loopback; con `-p` las conexiones llegan desde la red interna de Docker (`172.17.x.x`) y `/ws` responde `426 Upgrade Required`, incluso detrás de un proxy en el host (`/healthz` sigue respondiendo, así que no sirve para detectarlo). Con `--network host` y `-addr 127.0.0.1:8080`, el proxy TLS del mismo host llega por loopback y el puerto en texto plano no queda expuesto. Esto aplica a Linux.

La imagen usa multi-stage (`golang:1.24-alpine` → `distroless/static-debian12:nonroot`) y `CGO_ENABLED=0`, sin dependencias del sistema en runtime. Los datos persisten en `/data/catalog.sqlite`.

### Limitaciones conocidas

- Detrás del proxy, todos los clientes comparten la dirección `127.0.0.1`, así que el límite de 10 intentos de autenticación por minuto es **global**, no por jugador.
- El servidor no atiende `SIGTERM`: `docker stop` lo corta de inmediato (código de salida 2), sin cerrar las conexiones ni la base de forma ordenada.
- La configuración es solo por flags (`-addr`, `-db`), no por variables de entorno.

## Opción recomendada: Oracle Cloud Always Free

1. Crear una instancia `VM.Standard.E2.1.Micro` (AMD, 1 GB RAM) con Ubuntu 24.04 y abrir los puertos 80 y 443 (no el 8080) en el firewall de la subred y en `ufw`.
2. Instalar Docker y ejecutar el contenedor con un volumen persistente.
3. Terminar con TLS (Caddy o nginx) para exponer `wss://` y ocultar el puerto interno:

```text
worlds.ejemplo.com {
    reverse_proxy 127.0.0.1:8080
}
```

4. Respaldar periódicamente el volumen que contiene `catalog.sqlite` (SQLite en WAL; copiar con `sqlite3 .backup` o detener el contenedor antes de copiar el archivo).

**Aviso:** la capa Always Free de Oracle puede reclaimar recursos inactivos; monitorear la instancia y no depender de ella sin respaldo.

## Alternativa: Cloudflare Workers + Durable Objects

Adecuada si se quiere escalado sin administrar VM, pero el estado WebSocket y el catálogo deben reescribirse sobre Durable Objects (ver `docs/architecture/001-stack-y-emulador.md` y `003-hosting.md`). No es un despliegue drop-in del binario Go; el tier gratuito no garantiza disponibilidad ni cuota ilimitada de WebSocket.

## Verificación

```bash
curl -fsS http://127.0.0.1:8080/healthz
go test ./...
```

## Legal

Servicio independiente, sin afiliación con Nintendo, Game Freak ni The Pokémon Company. No aloja ROMs comerciales ni parches protegidos; consulte `NOTICE.md`.
