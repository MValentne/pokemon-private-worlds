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
- La dirección (`-addr`) y la ruta de SQLite (`-db`) se configuran solo por flags; Postgres, con la variable `DATABASE_URL`.

### Modo proxy

| Variable | Efecto |
|---|---|
| `PPW_TRUST_PROXY=true` | Acepta conexiones no locales si el proxy declara `X-Forwarded-Proto: https`. |
| `PPW_CLIENT_IP_HEADER` | Cabecera con la IP real del jugador, para que el límite de autenticación sea por jugador. |

Actívalo **solo** si el puerto del servidor no es alcanzable sin pasar por el proxy: cualquiera que llegue directo puede falsificar esas cabeceras.

## Servidor público: Render + Neon (gratis)

[`render.yaml`](../../render.yaml) define el servicio con el Dockerfile de este repo y el modo proxy.

1. Subir el repo a GitHub.
2. En Render: **New → Blueprint**, autorizar el acceso al repo y aplicar.
3. En [Neon](https://neon.com), crear un proyecto gratuito en la región más cercana al servicio y copiar la cadena de **Connect** (`postgresql://…`, sin `psql` ni comillas).
4. En Render → **Environment**, guardarla como `DATABASE_URL` con **Save and deploy**. No va nunca al repositorio.
5. Comprobar `https://<servicio>.onrender.com/healthz`; las tablas `rooms` y `accounts` aparecen en Neon al arrancar.

Los despliegues son manuales (`autoDeployTrigger: off`): tras un push que toque `server/` o `protocol/`, usar **Manual Deploy** en Render. Las cuentas y salas sobreviven; las conexiones abiertas se cortan y el cliente reconecta.

El cliente trae esta dirección por defecto (`MainWindow::serverUrl` en `client/application/main_window.h`). Si el servicio cambia de nombre, hay que actualizarla y publicar una versión.

Límites a vigilar:
- [Render gratis](https://render.com/docs/free): se duerme tras 15 minutos sin tráfico y tarda en despertar; el disco es temporal (por eso `DATABASE_URL`; sin ella se usa SQLite y se pierde). Incluye 750 horas y [5 GB de tráfico al mes](https://render.com/pricing); **sin tarjeta cargada**, al superarlos suspende el servicio hasta el mes siguiente en vez de cobrar. El tráfico del cable virtual no se ha medido en Render.
- [Neon gratis](https://neon.com/faqs/free-plan-limits-and-quotas): 1 GB por proyecto y 100 horas de cómputo al mes; se duerme tras 5 minutos y despierta solo.

Comprobado en el primer despliegue (2026-12-26): `/healthz` responde, `/ws` acepta `wss://`, el undécimo intento de autenticación en un minuto se rechaza, una petición con `CF-Connecting-IP` falsa recibe `403` antes de llegar al servidor y falsificar `X-Forwarded-For` no evita el límite. Sin verificar: que jugadores con IP distinta tengan límites separados (si la cabecera faltara, el límite sería global).

## Alternativa: VM en Oracle Cloud Always Free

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
