# Despliegue del servicio central

El servicio es un binario Go estático (`server/cmd/server`) con WebSocket en `/ws` y healthcheck en `/healthz`. No distribuye ROMs ni parches: solo coordina salas, catálogo y chat. Las cuentas y salas se guardan en SQLite o, si existe la variable `DATABASE_URL` (`postgres://…`), en Postgres: en el plan gratuito de Render es lo que evita perderlas al dormirse el servicio. La base pública es un proyecto gratuito de Neon en la misma región (Oregon); la URL se escribe en el panel de Render y nunca en el repositorio.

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

- Sin el modo proxy (abajo), todos los clientes comparten la dirección del proxy y el límite de 10 intentos de autenticación por minuto es **global**, no por jugador.
- La dirección y la base de datos se configuran solo por flags (`-addr`, `-db`).

### Modo proxy

| Variable | Efecto |
|---|---|
| `PPW_TRUST_PROXY=true` | Acepta conexiones no locales si el proxy declara `X-Forwarded-Proto: https`. |
| `PPW_CLIENT_IP_HEADER` | Cabecera con la IP real del jugador, para que el límite de autenticación sea por jugador. |

Actívalo **solo** si el puerto del servidor no es alcanzable sin pasar por el proxy: cualquiera que llegue directo puede falsificar esas cabeceras.

## Beta de prueba: Render (plan gratis)

[`render.yaml`](../../render.yaml) define el servicio con el Dockerfile de este repo y el modo proxy.

1. Subir el repo a GitHub.
2. En Render: **New → Blueprint**, autorizar el acceso al repo y aplicar.
3. Comprobar `https://<servicio>.onrender.com/healthz` y usar `wss://<servicio>.onrender.com/ws` en el cliente.

Los despliegues son manuales (`autoDeployTrigger: off`): tras un push que toque `server/` o `protocol/`, usar **Manual Deploy** en Render. Cada despliegue borra cuentas y salas.

El cliente trae esta dirección por defecto (`MainWindow::serverUrl` en `client/application/main_window.h`). Si el servicio cambia de nombre, hay que actualizarla y recompilar.

Límites del [plan gratis](https://render.com/docs/free): el servicio se duerme tras 15 minutos sin tráfico, tarda en despertar y **pierde la base de datos** (cuentas y salas) al dormirse, reiniciarse o redesplegarse. Las partidas están en cada equipo y no se pierden; vuelve a crear la cuenta con el mismo nombre para recuperarlas. Sirve para probar entre dos redes, no como alojamiento permanente.

Comprobado en el primer despliegue (2026-12-26): `/healthz` responde, `/ws` acepta `wss://`, el undécimo intento de autenticación en un minuto se rechaza, una petición con `CF-Connecting-IP` falsa recibe `403` antes de llegar al servidor y falsificar `X-Forwarded-For` no evita el límite. Sin verificar: que jugadores con IP distinta tengan límites separados (si la cabecera faltara, el límite sería global).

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
