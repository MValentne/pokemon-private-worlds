# Ficha de ingeniería inversa — Pokémon Unbound (GBA)

**Estado:** Pendiente de Fase 0 · **Adaptador:** `adapters/gba/pokemon-unbound/`

> No se registran direcciones ni hashes inventados. Cada valor se completa solo tras
> verificarlo empíricamente con una copia legítima de la ROM y se acompaña de evidencia.

## Identificación del juego

| Campo | Valor |
|---|---|
| Nombre del paquete | `pokemon_unbound` |
| Versión del juego | Por confirmar (Unbound v2.x) |
| Juego base / decomp de referencia | Por confirmar en Fase 0 |
| SHA-256 ROM base requerida | `PENDIENTE` |
| SHA-256 ROM resultante (parche aplicado) | `PENDIENTE` |
| Versión del adaptador | `0.1.0-dev` |
| Hash del core mGBA usado en el análisis | `PENDIENTE` |

## Variables a localizar

| Variable | Dirección | Tamaño / tipo | Condiciones de validez | Evidencia |
|---|---|---|---|---|
| `map_id` (o bank + map) | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |
| Coordenada X | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |
| Coordenada Y | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |
| Dirección del personaje | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |
| Estado de movimiento | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |
| Estado de warp / transición | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` | `PENDIENTE` |

## Metodología (§8 del informe)

1. Análisis estático: formato de la ROM, versión base, comparación con documentación de decompilación y cambios del hack.
2. Análisis dinámico en mGBA Debugger: buscar candidatos para X, mover al personaje, repetir en varios mapas y confirmar estabilidad.
3. Validar que los valores permanecen coherentes durante warps, menús, combates y guardado/carga.
4. Registrar evidencia (capturas, volcados de memoria, pasos reproducibles) y completar la tabla.
5. Implementar `UnboundAdapter` con validación de hash y de rangos; TODO valor fuera de rango ⇒ `GameState.valid = false`.

## Herramientas

mGBA Debugger · Ghidra · ImHex · Python · Git

## Notas

- La estrategia del MVP es externa (leer memoria del emulador, sin modificar la ROM).
- Todo cambio de versión de Unbound exige una nueva ficha y un nuevo `package_version`, con su propio SHA-256.
