# Avisos, atribuciones y licencias

## No afiliación y contenido protegido

**Pokémon Private Worlds** es un proyecto independiente de la comunidad. No está
afiliado, patrocinado ni autorizado por Nintendo, Game Freak, The Pokémon
Company ni los autores de los ROM hacks soportados. "Pokémon" y los nombres de
los juegos pertenecen a sus respectivos titulares.

Este repositorio **no contiene** ROMs comerciales, ROMs parcheadas, parches de
juegos protegidos ni assets extraídos de videojuegos. El cliente solicita al
usuario una copia obtenida legítimamente, aplica el parche en su equipo y
verifica el SHA-256 del resultado antes de permitir el ingreso a una sala.

Este apartado no constituye asesoramiento jurídico. Antes de incorporar código,
parches o recursos de terceros, revisar su licencia completa (ver §15 del
[informe técnico](docs/spec/Pokemon%20Private%20Worlds.md)).

## Icono del proyecto

`assets/icon.png` (1377 × 1076, PNG) fue dibujado por un amigo del proyecto para
esta iniciativa. Se incluye con autorización de su autor para uso en el proyecto;
**no está cubierto por la licencia MIT del código**. Confirmar con el autor los
términos exactos de publicación y cualquier adaptación de tamaño/formato antes
de redistribuirlo fuera del repositorio.

## Recursos de la interfaz

| Archivo | Autor | Licencia | Origen |
|---|---|---|---|
| `assets/ui/dusk.png` | Luis Zuno (ansimuz), *Mountain at Dusk Background* | CC0 1.0 | <https://opengameart.org/content/mountain-at-dusk-background> |
| `assets/ui/PixelifySans.ttf` | The Pixelify Sans Project Authors | SIL OFL 1.1 (`assets/ui/PixelifySans-OFL.txt`) | <https://github.com/eifetx/Pixelify-Sans> |
| `assets/ui/emblem.png`, `emblem-256.png` | Propio del proyecto | MIT, como el código | Emblema de la aplicación: un mundo con cerradura |

El fondo es un cuadro de la animación original, sin modificar el dibujo. El
emblema no reemplaza a `assets/icon.png`.

## Componentes de terceros previstos

| Componente | Licencia | Uso | Obligaciones |
|---|---|---|---|
| [mGBA](https://github.com/mgba-emu/mgba) | MPL-2.0 | Núcleo de emulación embebido | Conservar avisos y cumplir MPL-2.0 para modificaciones a archivos cubiertos |
| [Qt 6](https://www.qt.io/) | LGPL-3.0 / GPL (según módulo) | Interfaz multiplataforma | Enlace dinámico y cumplimiento de la licencia elegida |
| FFmpeg (incluido con Qt Multimedia) | LGPL-2.1+ | Bibliotecas que acompañan a los paquetes | Enlace dinámico y aviso de licencia |
| Go | BSD-3-Clause | Servicio central | Atribución estándar |
| SQLite | Dominio público | Persistencia | Ninguna |
| pgx (y pgpassfile, pgservicefile, puddle) | MIT | Persistencia en Postgres | Conservar el aviso |
| golang.org/x/crypto, golang.org/x/text | BSD-3-Clause | Dependencias de pgx | Conservar el aviso |
| [GBA-PK Multiplayer](https://github.com/TheHunterManX/GBA-PK-multiplayer) | Creative Commons Atribución-NoComercial 4.0 (según el informe) | **Solo investigación** | No asumir reutilización de código; auditar licencia antes de copiar cualquier fragmento |
| [AdishAZ/Unbound](https://github.com/AdishAZ/Unbound) | Sin licencia declarada | **Solo referencia de arquitectura** | No copiar código sin autorización explícita |
| [pret/pokeemerald](https://github.com/pret/pokeemerald), [pokeemerald-expansion](https://github.com/rh-hideout/pokeemerald-expansion) | Ver repositorios | Investigación de estructuras internas | Revisar licencia antes de reutilizar datos o código |

Las licencias y el estado de cada proyecto deben verificarse nuevamente antes de
incorporar dependencias o fragmentos de código.
