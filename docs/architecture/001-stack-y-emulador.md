# ADR 001 — Stack del cliente y motor de emulación

**Estado:** Aceptado · **Fecha:** 2026-12-23

## Contexto

Se necesita un cliente de escritorio para Windows, Linux y macOS que integre emulación GBA, menú de mundos, verificación de archivos, chat y sincronización de presencia, sin que el usuario instale o configure herramientas externas.

## Decisión

- **C++17 + Qt 6** para la interfaz y la lógica de aplicación: base de código única, renderizado multiplataforma y buen enlace con bibliotecas C.
- **libmgba (MPL-2.0)** como núcleo de emulación embebido, usando la API C de `mCore` (`loadROM`, `busRead8/16/32`, `saveState`).
- **Arquitectura externa:** el cliente lee memoria del core sin modificar la ROM; la capa de jugadores remotos se dibuja sobre el frame.
- **Objetivo inicial:** x86-64; ARM64 diferido.

## Alternativas consideradas

- Emulador externo independiente: simplifica el build pero pierde acceso directo a memoria y sincronización de frame.
- Rust + wgpu / otros toolkits: mayor costo de integración con Qt y con la API C de mGBA para este equipo.
- Modificar la ROM para integrar multijugador: más profundo, pero agrava licencias y compatibilidad; queda como línea experimental post-MVP.

## Consecuencias

- Positivo: control total sobre lectura de memoria, render y distribución; licencia MPL-2.0 compatible con el proyecto.
- Negativo: compilar y empaquetar Qt 6 + mGBA en los tres sistemas operativos es la tarea de mayor esfuerzo del MVP; se mitiga validando primero Linux y automatizando los builds.
