# ADR 003 — Alojamiento del servicio central

**Estado:** Aceptado · **Fecha:** 2026-12-23 · **Decidido:** 2026-12-27

## Decisión (2026-12-27)

Render gratis para el proceso y Neon gratis (Postgres) para cuentas y salas. El requisito es no gastar nada; Render ya estaba desplegado y el cambio se limitó a la persistencia (`DATABASE_URL`, con SQLite como antes si no está). Se acepta el arranque en frío de alrededor de un minuto. Supabase se descartó porque pausa los proyectos tras una semana sin uso; Cloudflare, porque exige reescribir el servidor; Oracle, porque hay que administrar una VM y las instancias inactivas pueden reclamarse.

Lo que sigue es la evaluación previa.

## Contexto

El servicio central debe permanecer disponible para que los participantes puedan conectarse en cualquier momento, con presupuesto nulo o muy bajo y conexiones WebSocket de larga duración.

## Decisión preliminar

Evaluar dos arquitecturas y decidir después de la Fase 2:

- **Alternativa A (primera opción):** VM Debian en Oracle Cloud Always Free (2 OCPU Ampere / 12 GB dentro de límites) ejecutando el servicio Go + SQLite, con despliegue reproducible vía Docker.
- **Alternativa B:** Cloudflare Workers + Durable Objects (WebSockets + SQLite integrado), sin VM que mantener.

El servidor local Debian existente se usa solo para desarrollo y pruebas.

**Nota (2026-12-26):** para la primera prueba entre dos redes se usa el plan gratis de Render, a pedido del dueño. No cambia la elección del alojamiento permanente: Render gratis suspende el servicio y pierde SQLite. El servicio de prueba quedó desplegado ese día desde `render.yaml`.

## Riesgos y mitigación

- Oracle puede reclaimar instancias Always Free inactivas durante 7 días → no asumir disponibilidad garantizada; mantener backups, configuración como código y despliegue reproducible en otro proveedor.
- Render/Koyeb suspenden servicios gratuitos por inactividad → descartados como alojamiento principal.
- El servicio no depende del almacenamiento local para los archivos de juego: los paquetes distribuibles viven en un repositorio externo.

## Consecuencias

La lógica multijugador en Go es portable entre VM y contenedores. Migrar a Cloudflare en el futuro exige adaptar el modelo de ejecución, pero sin tocar el cliente.
