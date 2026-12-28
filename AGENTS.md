# AGENTS.md — Pokémon Private Worlds

**Guardrails:** en el repo solo viven código, documentación, manifiestos y recursos propios; los archivos de juego (`.gba`, `.sav`, parches, assets) permanecen en el equipo del usuario. El servidor es agnóstico del juego; el cliente verifica SHA-256 exacto antes de entrar a una sala.

**Punteros:**

- **Implementar o retomar:** abrir `docs/superpowers/plans/2026-12-23-mvp-unbound-implementation.md` — estado actual, dependencias, tareas TDD, criterios de done y registro de avances. Al cerrar una tarea, actualizar ese archivo en el mismo commit.
- **Cambiar stack, protocolo o hosting:** abrir `docs/superpowers/specs/2026-12-23-pokemon-private-worlds-design.md` y `docs/architecture/` antes de modificar decisiones.
- **Añadir un juego:** abrir `docs/architecture/adding-a-game.md`.
- **Tocar memoria de un juego:** abrir `docs/reverse-engineering/` (`unbound.md`, `emerald.md`, `radical-red.md`) — solo se registran hashes y direcciones verificadas empíricamente.
- **Añadir dependencias o recursos externos:** abrir `NOTICE.md` — licencias, atribuciones y no afiliación.
- **Contexto general:** `README.md` y `docs/spec/Pokemon Private Worlds.md`.

**Convención de commits:** `feat:`, `fix:`, `docs:`, `test:`, `refactor:`, `chore:` (en español o inglés, consistente con el historial).
