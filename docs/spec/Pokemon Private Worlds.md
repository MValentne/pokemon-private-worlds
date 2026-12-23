# Pokémon Private Worlds

**Informe de propuesta técnica y viabilidad**  
**Versión:** 0.2 — Diciembre de 2026  
**Estado:** Propuesta preliminar

---

## 1. Resumen ejecutivo

Se propone desarrollar una plataforma propia que permita jugar videojuegos de Pokémon de tercera generación basados en emulación, principalmente ROM hacks de Game Boy Advance, en un entorno multijugador público y autogestionado.

El objetivo es implementar una experiencia de **mundo compartido**, en la que cada participante conserve su propia partida, equipo Pokémon, inventario y progreso individual, pero pueda encontrarse con otros jugadores dentro de los mapas del juego.

La plataforma tendrá un servicio central disponible permanentemente, al que se conectarán los clientes de escritorio de los participantes. Desde el cliente se podrá consultar un catálogo de servidores activos, entrar en una sala, descargar o verificar los archivos necesarios y comenzar a jugar.

El proyecto no pretende replicar PokeMMO ni desarrollar un servidor privado compatible con su cliente. Se plantea construir una infraestructura independiente que aproveche emuladores existentes, proyectos open source e ingeniería inversa para comprender las estructuras internas de los juegos.

La solución se organizará en cinco componentes:

1. **Cliente multiplataforma:** aplicación de escritorio que integra el emulador, el menú inicial y las funcionalidades de red.
2. **Adaptadores de juego:** módulos que interpretan el estado interno de cada ROM hack.
3. **Servicio central:** administra el catálogo de servidores, conexiones y salas.
4. **Sistema multijugador:** sincroniza jugadores, interacciones y mensajes.
5. **Gestor de paquetes:** identifica, verifica y proporciona los archivos necesarios para cada juego compatible.

El alcance inicial se limita a videojuegos de tercera generación. La prioridad es construir una experiencia funcional para un grupo reducido de jugadores, sin introducir complejidad innecesaria en la administración de cuentas o salas.

## 2. Objetivos del proyecto

### 2.1. Objetivo general

Desarrollar una plataforma multiplataforma y autogestionada para videojuegos de Pokémon de tercera generación que permita a múltiples participantes conectarse a mundos compartidos, conservando partidas individuales y utilizando un cliente de escritorio propio.

### 2.2. Objetivos específicos

- Permitir que los participantes se conecten al servicio central cuando quieran.
- Mostrar un catálogo de servidores o mundos disponibles.
- Permitir crear y unirse a salas públicas sin contraseña.
- Garantizar que todos los participantes de una sala utilicen exactamente la misma versión del juego.
- Automatizar la descarga de archivos distribuibles y la verificación de los archivos requeridos.
- Mantener un archivo de guardado independiente para cada jugador.
- Detectar la ubicación, orientación y estado de movimiento del personaje.
- Sincronizar la presencia de los participantes para representarlos dentro del mapa.
- Incorporar un chat global para los usuarios conectados.
- Investigar mecanismos para implementar intercambios y combates entre jugadores.
- Permitir la incorporación progresiva de distintos ROM hacks.
- Aprovechar emuladores y proyectos de código abierto existentes.
- Alojar el servicio central en infraestructura gratuita o de bajo costo.

### 2.3. Alcance inicial

| Característica | Alcance |
|---|---|
| Generación | Tercera generación |
| Plataforma principal | Game Boy Advance |
| Modalidad | Mundo compartido |
| Clientes | Windows, Linux y macOS |
| Servidor | Servicio central permanente |
| Acceso a salas | Público, sin contraseña |
| Comunicación | Internet |
| Chat | Global, compartido entre usuarios conectados |
| Guardados | Individuales |
| Lista de amigos | Baja prioridad |
| Invitaciones | Baja prioridad |
| Salas privadas | Baja prioridad |

## 3. Modelo de funcionamiento

### 3.1. Mundo compartido

El sistema utilizará un modelo de mundo compartido, no un sistema cooperativo de progreso sincronizado.

Cada participante ejecutará su propia instancia del videojuego y conservará su progreso.

| Elemento | Comportamiento |
|---|---|
| Personaje | Individual |
| Posición en el mapa | Visible para otros jugadores |
| Equipo Pokémon | Individual |
| Inventario | Individual |
| Progreso de historia | Individual |
| NPC y eventos | Individuales |
| Capturas | Individuales |
| Intercambios | Interacción entre jugadores |
| Combates | Interacción entre jugadores |
| Salas | Compartidas |

Dos jugadores pueden encontrarse en el mismo mapa, pero avanzar de forma independiente en sus respectivas historias.

### 3.2. Concepto de servidor y sala

Es importante distinguir entre el servicio central y los mundos de juego.

**Servicio central:** infraestructura que permanece disponible y permite descubrir los mundos, conectarse, consultar participantes y utilizar el chat.

**Servidor o mundo de juego:** instancia lógica que agrupa a los jugadores que utilizan una versión específica de un videojuego.

Desde la perspectiva del usuario, el menú inicial mostrará los mundos disponibles como si fueran servidores independientes.

Por ejemplo:

| Mundo | Juego | Jugadores | Estado |
|---|---|---:|---|
| Pokémon Unbound | Unbound v2.x | 3/8 | Disponible |
| Pokémon Emerald | Emerald | 2/8 | Disponible |
| Radical Red | Radical Red v4.x | 0/8 | Disponible |

Los nombres y versiones son ilustrativos.

Cada mundo tendrá una configuración propia, un límite de participantes y un identificador de paquete de juego.

No será necesario levantar una máquina virtual independiente por cada sala. Inicialmente, todas las salas podrán ser administradas por un mismo proceso de servidor.

### 3.3. Acceso público

Las salas serán públicas por defecto.

El usuario podrá:

- Consultar los mundos disponibles.
- Crear un mundo.
- Entrar en un mundo existente.
- Abandonar un mundo.
- Consultar quiénes están conectados.

No se exigirá contraseña para unirse.

Para el MVP tampoco será obligatorio implementar un sistema de cuentas tradicional. Se podrá utilizar un nombre de jugador y un identificador de sesión temporal.

Se deberán incorporar mecanismos básicos de control de abuso, como límites de frecuencia de mensajes, validación de nombres y posibilidad de expulsar participantes.

## 4. Experiencia del usuario y cliente multiplataforma

El cliente será una aplicación de escritorio independiente del sistema operativo.

No se pretende que cada participante tenga que instalar manualmente un emulador, configurar conexiones o modificar archivos de configuración.

La aplicación deberá centralizar estas operaciones.

### 4.1. Menú inicial

Al iniciar la aplicación se mostrará una interfaz con las siguientes secciones:

1. **Servidores:** listado de mundos disponibles.
2. **Chat:** conversación global de los usuarios conectados.
3. **Crear mundo:** configuración y publicación de un nuevo mundo.
4. **Configuración:** preferencias del cliente y archivos locales.
5. **Estado de conexión:** información sobre el servicio central.

Representación conceptual:

```text
+------------------------------------------------------+
|                 POKEMON PRIVATE WORLDS               |
+------------------------------------------------------+
| SERVIDORES | CHAT | CONFIGURACIÓN                    |
+------------------------------------------------------+
|                                                      |
|  MUNDOS DISPONIBLES                                  |
|                                                      |
|  Pokémon Unbound       3 jugadores      [UNIRSE]     |
|  Pokémon Emerald       2 jugadores      [UNIRSE]     |
|  Radical Red           0 jugadores      [UNIRSE]     |
|                                                      |
|  [CREAR MUNDO]                                       |
|                                                      |
+------------------------------------------------------+
| CHAT GLOBAL                                         |
|                                                      |
|  Player01: ¿Alguien jugando Unbound?                  |
|  Player02: Sí, estoy en Pueblo Dresco.               |
|                                                      |
|  [Escribir mensaje...]                   [ENVIAR]     |
+------------------------------------------------------+
| Conectado al servicio central                        |
+------------------------------------------------------+
```

La interfaz definitiva podrá modificarse durante el desarrollo.

### 4.2. Flujo para unirse a un mundo

El proceso de conexión deberá ser lo más automático posible.

1. El usuario abre el cliente.
2. El cliente se conecta al servicio central.
3. Se carga el catálogo de mundos disponibles.
4. El usuario selecciona un mundo.
5. El cliente consulta los requisitos del paquete de juego.
6. Comprueba si los archivos necesarios están instalados.
7. Descarga los archivos distribuibles que falten.
8. Solicita los archivos protegidos que el usuario deba aportar.
9. Verifica los hashes y versiones.
10. Inicializa el emulador y carga la partida individual.
11. Se conecta a la sala multijugador.

El usuario no debería tener que buscar manualmente qué versión del ROM hack debe utilizar.

### 4.3. Multiplataforma

El cliente deberá contemplar:

- Windows 10/11.
- Linux.
- macOS.

Se propone evaluar **C++ y Qt 6** para la interfaz y la integración con mGBA.

La elección permite mantener una base de código compartida y distribuir ejecutables para diferentes sistemas operativos.

La compatibilidad deberá verificarse por plataforma, especialmente en:

- Integración del núcleo de emulación.
- Acceso a archivos.
- Gestión de rutas.
- Renderizado.
- Audio.
- Controles.
- Empaquetado y actualizaciones.

La primera versión puede priorizar arquitecturas x86-64. El soporte ARM64 podrá incorporarse posteriormente.

El cliente deberá empaquetar o instalar automáticamente las dependencias necesarias, evitando que el usuario tenga que configurar compiladores, bibliotecas o herramientas externas.

### 4.4. Distribución y actualizaciones

El cliente deberá contar con un sistema de versiones propio.

Se deberán distinguir:

- Versión de la aplicación.
- Versión del protocolo de red.
- Versión del núcleo del emulador.
- Versión del adaptador del juego.
- Versión del paquete de juego.

Esto permitirá actualizar un componente sin obligar a reemplazar todos los demás.

## 5. Sistema de paquetes y compatibilidad de ROMs

Este componente será especialmente importante porque los participantes deberán utilizar exactamente el mismo juego para conectarse a una sala.

No alcanza con que dos usuarios tengan un archivo llamado `PokemonEmerald.gba`. Podrían ser versiones diferentes.

La plataforma deberá identificar los archivos mediante hashes criptográficos.

### 5.1. Paquete de juego

Cada mundo estará asociado a un paquete de juego.

El paquete describirá los archivos necesarios para ejecutar y sincronizar correctamente el videojuego.

Podrá contener:

- Identificador del juego.
- Nombre y versión.
- Plataforma.
- Hash esperado del ROM.
- Parches necesarios.
- Dependencias adicionales.
- Versión del adaptador.
- Configuración del emulador.
- Compatibilidad del protocolo.
- Recursos adicionales distribuibles.

Ejemplo conceptual:

```yaml
package_id: pokemon_unbound
package_version: "2.x"

platform: gba

rom:
  filename: pokemon_unbound.gba
  sha256: "EXPECTED_HASH"

adapter:
  id: pokemon_unbound
  version: "1.0.0"

emulator:
  core: mgba
  version: "REQUIRED_VERSION"

compatibility:
  presence: true
  movement: true
  trading: experimental
  battles: experimental
```

Los valores reales deberán generarse durante el proceso de validación de cada juego.

### 5.2. Verificación mediante SHA-256

Cada archivo relevante tendrá un hash esperado.

Cuando un participante se una a una sala, el cliente calculará el hash de los archivos locales y los comparará con los requisitos del paquete.

Si el archivo no coincide, el cliente no permitirá iniciar la sesión hasta resolver la incompatibilidad.

Esto evita problemas causados por:

- Versiones diferentes.
- ROM hacks modificados.
- Parches aplicados incorrectamente.
- Archivos corruptos.
- Dependencias incompatibles.

El hash también permitirá identificar exactamente qué versión está utilizando cada participante.

### 5.3. Descarga de archivos y derechos de distribución

La plataforma debe distinguir entre archivos que puede distribuir y archivos que el usuario debe aportar.

**Archivos distribuibles:**

- Parches.
- Configuraciones.
- Adaptadores.
- Recursos originales del proyecto.
- Dependencias open source.
- ROMs homebrew o archivos cuya distribución esté expresamente autorizada.

Estos archivos podrán alojarse en un repositorio de paquetes o almacenamiento externo.

**Archivos protegidos:**

Los ROMs comerciales originales no deberán distribuirse desde el servidor sin autorización de los titulares de derechos.

En esos casos, el procedimiento será:

1. El paquete identifica la ROM base requerida.
2. El cliente solicita al usuario una copia local obtenida legítimamente.
3. Comprueba que la ROM base coincide con el hash requerido.
4. Descarga el parche correspondiente.
5. Aplica el parche localmente.
6. Verifica el hash del ROM resultante.
7. Habilita el acceso a la sala.

Así se consigue que todos los participantes utilicen exactamente el mismo resultado, sin convertir el servidor en un distribuidor de ROMs comerciales.

Cuando el juego sea distribuible legalmente, el cliente sí podrá descargar el paquete completo.

### 5.4. Versionado de paquetes

Los paquetes no deberán actualizarse silenciosamente.

Una sala existente deberá mantener una versión específica del juego.

Si se publica una actualización del ROM hack, deberá crearse una nueva versión del paquete.

Los participantes que quieran entrar a una sala deberán cumplir los requisitos exactos de esa versión.

Esto evita que una actualización rompa la compatibilidad de jugadores que ya están conectados.

## 6. Arquitectura propuesta

Se propone una arquitectura cliente-servidor con un servicio central y múltiples mundos lógicos.

### 6.1. Diagrama general

```mermaid
flowchart TB
    subgraph CLIENTES["Clientes multiplataforma"]
        A["Jugador A"]
        B["Jugador B"]
        C["Jugador C"]
        A --> EA["Cliente + mGBA + Adaptador"]
        B --> EB["Cliente + mGBA + Adaptador"]
        C --> EC["Cliente + mGBA + Adaptador"]
    end

    EA <-->|"WebSocket"| S["Servicio central"]
    EB <-->|"WebSocket"| S
    EC <-->|"WebSocket"| S

    S --> D["Directorio de mundos"]
    S --> R["Gestor de salas"]
    S --> P["Presencia y sincronización"]
    S --> CH["Chat global"]
    S --> I["Gestor de interacciones"]

    D --> DB[("Persistencia")]
    R --> DB
    CH --> DB

    CDN["Repositorio de paquetes"]
    EA -.-> CDN
    EB -.-> CDN
    EC -.-> CDN
```

### 6.2. Cliente

Sus responsabilidades serán:

- Mostrar el menú inicial.
- Consultar los mundos disponibles.
- Permitir crear y entrar en salas.
- Gestionar la descarga de paquetes.
- Verificar los archivos locales.
- Ejecutar el emulador.
- Leer información del estado del juego.
- Enviar actualizaciones al servidor.
- Recibir información de otros participantes.
- Representar visualmente a los jugadores remotos.
- Mostrar el chat.
- Gestionar las interacciones permitidas.

### 6.3. Adaptador del juego

Su función será traducir la información particular de cada videojuego a un modelo común.

Ejemplo:

```json
{
  "game_id": "pokemon_unbound",
  "player_id": "player_001",
  "map_id": 42,
  "position": {
    "x": 12,
    "y": 8
  },
  "direction": "south",
  "movement": "walking"
}
```

El servidor no deberá conocer las direcciones de memoria específicas de cada juego.

La arquitectura podrá definir una interfaz común:

```cpp
class IGameAdapter {
public:
    virtual GameState readGameState() = 0;
    virtual bool isCompatible(const RomInfo& rom) = 0;
    virtual ~IGameAdapter() = default;
};
```

Cada implementación concreta resolverá las particularidades de un juego.

### 6.4. Servicio central

El servicio central será independiente de la ejecución del videojuego.

Sus responsabilidades serán:

- Mantener el catálogo de mundos.
- Registrar las salas disponibles.
- Administrar conexiones.
- Identificar participantes.
- Distribuir actualizaciones de estado.
- Administrar el chat global.
- Coordinar sesiones de intercambio y combate.
- Gestionar desconexiones y reconexiones.
- Publicar el estado de cada sala.

El servidor no ejecutará una copia del videojuego por cada participante.

### 6.5. Gestor de paquetes

Este componente administrará los manifiestos y archivos distribuibles.

Podrá utilizar almacenamiento de objetos o un repositorio de releases.

El servicio central solamente deberá informar qué paquete necesita cada sala y dónde obtenerlo.

No es necesario que el servidor multijugador almacene ni transfiera todos los archivos del juego.

## 7. Chat y comunicación comunitaria

El proyecto incorporará un chat global desde el inicio.

Su propósito será permitir que los participantes conversen aunque estén jugando en mundos diferentes.

### 7.1. Chat global

Todos los usuarios conectados al servicio central podrán acceder al mismo chat.

Características iniciales:

- Nombre de usuario.
- Mensajes de texto.
- Indicador de conexión.
- Historial reciente.
- Hora del mensaje.
- Actualización en tiempo real.

No se requiere un sistema de cuentas completo para el MVP.

### 7.2. Chat por sala

El chat por sala se considera una funcionalidad posterior.

Podría permitir conversaciones específicas entre participantes de un mismo mundo, pero no es indispensable para validar el proyecto.

### 7.3. Moderación

Aunque las salas sean públicas y no utilicen contraseña, el servicio deberá incorporar mecanismos básicos de moderación:

- Límite de frecuencia de mensajes.
- Longitud máxima de mensajes.
- Validación de nombres.
- Posibilidad de silenciar usuarios.
- Posibilidad de expulsar participantes.
- Protección frente a spam.

La moderación avanzada queda fuera del MVP.

## 8. Ingeniería inversa

La ingeniería inversa será una actividad central del proyecto, especialmente para ampliar la compatibilidad con ROM hacks.

La primera estrategia será analizar los juegos y obtener información desde el emulador, sin modificar los ROMs.

### 8.1. Análisis estático

Consiste en estudiar los archivos y estructuras del juego para identificar información relevante.

Actividades:

- Analizar el formato del ROM.
- Identificar la versión base.
- Comparar versiones.
- Examinar documentación de proyectos de decompilación.
- Investigar estructuras de mapas y personajes.
- Estudiar modificaciones introducidas por ROM hacks.

### 8.2. Análisis dinámico

Consiste en ejecutar el videojuego y observar cómo cambia su memoria durante la ejecución.

Procedimiento:

1. Ejecutar el juego en un emulador con herramientas de depuración.
2. Identificar una variable observable, por ejemplo, la coordenada X.
3. Buscar valores candidatos en memoria.
4. Mover al personaje y observar qué valores cambian.
5. Repetir el procedimiento en diferentes mapas.
6. Confirmar que la dirección identificada representa realmente la variable buscada.
7. Documentar los resultados para construir el adaptador.

### 8.3. Herramientas

| Herramienta | Utilidad |
|---|---|
| mGBA Debugger | Depuración y observación del estado del juego |
| Ghidra | Análisis de código compilado |
| ImHex | Inspección de estructuras binarias |
| Python | Automatización de análisis |
| Git | Registro de investigaciones y versiones |

Cada adaptador deberá documentar:

- Juego y versión analizada.
- Hash SHA-256 del ROM.
- Direcciones de memoria relevantes.
- Tipo y tamaño de los datos.
- Condiciones bajo las cuales son válidas.
- Evidencias de las pruebas.
- Limitaciones conocidas.

### 8.4. Modificación de ROMs

Aunque la estrategia inicial será trabajar externamente al juego, no se descarta investigar modificaciones controladas de ROMs.

Podrían evaluarse dos enfoques:

**Enfoque externo:** el cliente lee la memoria del emulador y dibuja una capa visual sobre el juego.

**Enfoque integrado:** se modifica una ROM o se desarrolla una variante compatible que incorpore funcionalidades multijugador directamente.

El segundo enfoque podría permitir una integración visual y funcional más profunda, pero aumentaría considerablemente el esfuerzo de desarrollo y los problemas de compatibilidad.

Se mantendrá como línea experimental posterior al MVP.

## 9. Proyectos open source reutilizables

No es necesario desarrollar todos los componentes desde cero.

### 9.1. mGBA

Repositorio: https://github.com/mgba-emu/mgba

**Prioridad: muy alta.**

mGBA es un emulador de Game Boy Advance con soporte para Game Boy y Game Boy Color.

Aspectos interesantes:

- Emulación de GBA.
- Núcleo reutilizable.
- Depuración.
- Lectura del estado de ejecución.
- Soporte de archivos de guardado.
- Licencia Mozilla Public License 2.0.

Es el candidato principal para integrar el emulador dentro del cliente.

### 9.2. GBA-PK Multiplayer

Repositorio: https://github.com/TheHunterManX/GBA-PK-multiplayer

**Prioridad: alta para investigación.**

Es un proyecto que implementa funcionalidades multijugador para juegos de Pokémon de tercera generación.

Es especialmente interesante para estudiar sincronización de jugadores, lectura de memoria y compatibilidad con ROM hacks.

Su repositorio declara una licencia Creative Commons Attribution-NonCommercial 4.0. No debe tratarse como una licencia de software open source convencional ni asumirse que permite cualquier reutilización comercial o redistribución. Se deberá revisar la licencia completa antes de incorporar código.

### 9.3. Unbound Multiplayer Wrapper

Repositorio: https://github.com/AdishAZ/Unbound

**Prioridad: muy alta para estudiar arquitectura.**

Este proyecto contempla:

- Integración de mGBA.
- Servidor TCP en Go.
- Comunicación mediante Protocol Buffers.
- Lectura de memoria mediante direcciones configurables.
- Sincronización de posiciones.
- Presencia de jugadores.
- Gestión de archivos de guardado.
- Preparación de sesiones de intercambio y combate.

Es una referencia especialmente útil para estudiar la separación entre cliente, servidor y adaptadores.

Su código y estado de desarrollo deberán auditarse antes de reutilizarlo.

### 9.4. pokeemerald y pokeemerald-expansion

Repositorios:

- https://github.com/pret/pokeemerald
- https://github.com/rh-hideout/pokeemerald-expansion

**Prioridad: media, orientada a investigación.**

Permiten estudiar estructuras internas de Pokémon Emerald y proyectos derivados.

Son recursos valiosos para entender mapas, variables del jugador, eventos y lógica interna.

No representan una solución directa para hacer compatibles ROM hacks arbitrarios.

### 9.5. Resumen

| Proyecto | Utilidad | Estrategia |
|---|---|---|
| mGBA | Motor de emulación | Integrar o adaptar |
| GBA-PK | Mecánicas multijugador | Estudiar e investigar licencia |
| Unbound Wrapper | Arquitectura cliente-servidor | Referencia técnica |
| pokeemerald | Estructuras internas | Investigación |
| pokeemerald-expansion | Base de ROM hacks | Investigación |

La estrategia no será fusionar todos estos proyectos en un único repositorio. Se seleccionarán componentes concretos y se mantendrá una arquitectura propia.

## 10. Protocolo de comunicación

Se recomienda definir un protocolo independiente de los videojuegos.

Para el MVP se propone utilizar:

- WebSocket sobre TLS para comunicación cliente-servidor.
- JSON durante la etapa inicial de desarrollo.
- Protocol Buffers si se necesita optimizar el intercambio de mensajes.
- HTTP/HTTPS para consultar el catálogo y descargar manifiestos.

WebSocket permite mantener una conexión bidireccional persistente, adecuada para sincronización de jugadores y chat.

### 10.1. Mensajes iniciales

| Mensaje | Función |
|---|---|
| `CONNECT` | Conectar al servicio |
| `AUTH` | Identificar al jugador |
| `GET_SERVERS` | Consultar mundos disponibles |
| `CREATE_ROOM` | Crear un mundo |
| `JOIN_ROOM` | Entrar en un mundo |
| `LEAVE_ROOM` | Abandonar un mundo |
| `PLAYER_STATE_UPDATE` | Actualizar posición |
| `PLAYER_JOINED` | Notificar una conexión |
| `PLAYER_LEFT` | Notificar una desconexión |
| `CHAT_MESSAGE` | Enviar mensaje al chat |
| `CHAT_HISTORY` | Consultar mensajes recientes |
| `INTERACTION_REQUEST` | Solicitar una interacción |
| `LINK_SESSION_START` | Iniciar una sesión de link |
| `LINK_SESSION_DATA` | Transmitir datos de link |
| `LINK_SESSION_END` | Finalizar una sesión de link |

### 10.2. Separación de tráfico

Se deberán distinguir tres tipos de comunicación:

1. **Control:** conexión, catálogo, creación y administración de salas.
2. **Presencia:** posiciones, movimientos y estados de los jugadores.
3. **Interacciones:** intercambios, combates y datos de cable link.

Esta separación permitirá optimizar cada tipo de comunicación de acuerdo con sus necesidades.

## 11. Hosting e infraestructura

El servicio central deberá permanecer disponible para que los participantes puedan conectarse en cualquier momento.

Por eso, no alcanza con que un proveedor permita desplegar una aplicación gratuitamente. Debemos evaluar si ofrece un proceso persistente, conexiones de larga duración y disponibilidad razonable.

### 11.1. Arquitectura de despliegue

```text
                  CLIENTES
       +-------------+-------------+
       |             |             |
    Windows        Linux         macOS
       |             |             |
       +-------------+-------------+
                     |
                  Internet
                     |
                     v
           SERVICIO CENTRAL
           +------------------+
           | API / WebSocket  |
           | Directorio       |
           | Gestor de salas  |
           | Chat global      |
           | Sincronización   |
           +------------------+
                     |
              +------+------+
              |             |
           SQLite       Paquetes
                       distribuibles
```

El servidor no necesita ejecutar los videojuegos. La emulación se realizará localmente en los equipos de los participantes.

### 11.2. Alternativas de alojamiento

Se evaluarán principalmente las siguientes opciones:

| Proveedor | Modalidad gratuita | Ventajas | Limitaciones |
|---|---|---|---|
| Oracle Cloud | Always Free | Máquina virtual propia y servicio persistente | Reclamación por inactividad y disponibilidad de recursos |
| Azure for Students | USD 100 de crédito | Infraestructura cloud completa | Crédito temporal y verificación académica |
| Cloudflare Workers + Durable Objects | Plan gratuito | WebSockets, estado y chat | Arquitectura específica, no es una VM convencional |
| Render | Plan gratuito | Despliegue sencillo | Suspensión por inactividad |
| Koyeb | Instancia gratuita | Despliegue sencillo | Recursos muy limitados |

#### Oracle Cloud Infrastructure

Documentación: https://www.oracle.com/cloud/free/

Oracle ofrece recursos Always Free, entre ellos máquinas virtuales Ampere A1 con una asignación equivalente a 2 OCPU y 12 GB de memoria, dentro de los límites establecidos.

Es una opción interesante para alojar un servidor convencional en Linux.

Sin embargo, existe una limitación importante: Oracle puede reclamar instancias Always Free consideradas inactivas durante un período de siete días. Esto puede afectar a un servidor pequeño que permanece disponible pero tiene poco tráfico.

Por lo tanto, no debe asumirse que Always Free equivale a disponibilidad garantizada.

#### Azure for Students

Información: https://azure.microsoft.com/en-us/free/students

Microsoft ofrece USD 100 de crédito durante 12 meses, sin exigir tarjeta de crédito al registrarse. El programa puede renovarse anualmente mientras se mantenga la condición de estudiante.

Requiere cumplir las condiciones académicas y verificar la condición de estudiante mediante un correo institucional.

Es una buena alternativa para desplegar y probar infraestructura cloud, aunque no debe confundirse el crédito temporal con alojamiento gratuito permanente.

#### Cloudflare Workers y Durable Objects

Documentación:

- https://developers.cloudflare.com/workers/
- https://developers.cloudflare.com/durable-objects/

Cloudflare permite desarrollar servicios basados en Workers y Durable Objects, con soporte para WebSockets y almacenamiento SQLite en el plan gratuito.

Puede resultar especialmente interesante para implementar:

- Catálogo de mundos.
- Chat global.
- Gestión de conexiones.
- Presencia.
- Coordinación de salas.

La limitación es arquitectónica: no se trata de una máquina virtual Linux en la que podamos ejecutar cualquier servidor TCP. La aplicación debe adaptarse al modelo de ejecución de Cloudflare.

Podría ser una alternativa muy eficiente para un sistema de pocos jugadores, siempre que se diseñe el servidor alrededor de sus capacidades.

#### Render y Koyeb

Ambos permiten desplegar servicios gratuitos, pero presentan limitaciones que los hacen menos adecuados como alojamiento principal.

Render suspende los servicios web gratuitos después de 15 minutos sin tráfico entrante y el siguiente acceso puede requerir aproximadamente un minuto de arranque. Además, el sistema de archivos local es efímero.

Koyeb ofrece una instancia gratuita con recursos limitados, pensada para pruebas y proyectos pequeños, no para producción.

Pueden utilizarse durante el desarrollo, pero no son la primera opción para el servicio permanente.

### 11.3. Recomendación de hosting

Se propone evaluar dos arquitecturas:

**Alternativa A — Servidor convencional**

- Oracle Cloud o Azure.
- Debian o Ubuntu Server.
- Servicio Go.
- WebSocket.
- SQLite.
- Repositorio externo de paquetes.

**Alternativa B — Arquitectura serverless**

- Cloudflare Workers.
- Durable Objects.
- WebSocket.
- SQLite integrado.
- Almacenamiento externo para paquetes.

La alternativa A permite reutilizar directamente una arquitectura tradicional en Go y desplegar procesos persistentes.

La alternativa B puede reducir el mantenimiento y los costos, pero exige adaptar el diseño al ecosistema de Cloudflare.

La decisión deberá tomarse después de implementar un prototipo de conexión y chat.

### 11.4. Servidor local de desarrollo

El servidor Debian existente con Celeron N3450 y 4 GB de RAM puede seguir utilizándose para pruebas, desarrollo y experimentación.

No será la infraestructura pública principal, porque los cortes de energía y conectividad pueden impedir que los participantes se conecten cuando quieran.

El hosting externo será responsable de la disponibilidad del servicio central.

## 12. Plan de desarrollo

Se propone dividir el proyecto en etapas verificables.

### Fase 0 — Investigación y especificación

**Objetivo:** reducir incertidumbres técnicas.

Actividades:

- Estudiar mGBA.
- Analizar GBA-PK Multiplayer.
- Estudiar Unbound Multiplayer Wrapper.
- Elegir el primer juego objetivo.
- Investigar lectura de memoria.
- Identificar variables necesarias.
- Revisar licencias.
- Definir protocolo inicial.
- Evaluar hosting.

**Entregable:** arquitectura preliminar y ficha técnica del primer juego.

### Fase 1 — Cliente y emulación

**Objetivo:** ejecutar el juego desde una aplicación propia.

Actividades:

- Integrar mGBA.
- Crear una ventana de aplicación.
- Cargar ROMs.
- Gestionar archivos de guardado.
- Probar controles y renderizado.
- Compilar en Windows y Linux inicialmente.

**Criterio de aceptación:** el cliente puede ejecutar correctamente un juego de GBA en los sistemas operativos objetivo de la primera prueba.

### Fase 2 — Servicio central

**Objetivo:** permitir que los clientes se conecten a una infraestructura pública.

Actividades:

- Implementar conexiones WebSocket.
- Crear el catálogo de mundos.
- Implementar creación de salas.
- Implementar entrada y salida.
- Publicar estado de conexión.
- Desplegar el servicio en la nube.

**Criterio de aceptación:** dos clientes pueden conectarse desde redes distintas y consultar el mismo catálogo de mundos.

### Fase 3 — Chat global

**Objetivo:** permitir comunicación entre participantes.

Actividades:

- Implementar mensajes de texto.
- Registrar nombres de jugadores.
- Distribuir mensajes.
- Mantener historial reciente.
- Implementar límites de frecuencia.
- Gestionar desconexiones.

**Criterio de aceptación:** todos los usuarios conectados reciben los mensajes del chat global en tiempo real.

### Fase 4 — Sistema de paquetes

**Objetivo:** garantizar que todos los participantes utilicen exactamente el mismo juego.

Actividades:

- Diseñar manifiestos.
- Implementar identificación SHA-256.
- Crear repositorio de paquetes.
- Descargar parches y dependencias.
- Aplicar parches localmente.
- Validar versiones finales.

**Criterio de aceptación:** un usuario no puede entrar a una sala con un archivo incompatible y el cliente puede resolver automáticamente las dependencias distribuibles.

### Fase 5 — Presencia multijugador

**Objetivo:** sincronizar jugadores.

Actividades:

- Investigar direcciones de memoria.
- Implementar adaptador del primer juego.
- Detectar mapa y coordenadas.
- Enviar estados al servidor.
- Distribuir actualizaciones.
- Representar sprites remotos.

**Criterio de aceptación:** dos jugadores pueden encontrarse y desplazarse por el mismo mapa.

### Fase 6 — Gestión de partidas e interacciones

**Objetivo:** garantizar partidas independientes e incorporar interacciones.

Actividades:

- Validar archivos de guardado.
- Implementar copias de seguridad.
- Detectar jugadores cercanos.
- Investigar sesiones de cable link.
- Implementar intercambio.
- Investigar combates.

**Criterio de aceptación:** los participantes pueden interactuar sin sobrescribir accidentalmente sus partidas.

### Fase 7 — Compatibilidad ampliada

**Objetivo:** incorporar otros ROM hacks de tercera generación.

Actividades:

- Crear nuevos adaptadores.
- Documentar diferencias entre versiones.
- Automatizar identificación de ROMs.
- Implementar pruebas de compatibilidad.
- Mantener una matriz de funcionalidades soportadas.

**Criterio de aceptación:** el núcleo de la plataforma puede funcionar con más de un juego sin modificar el servidor central.

## 13. Priorización de funcionalidades

Se utilizará una clasificación por prioridad.

| Funcionalidad | Prioridad |
|---|---|
| Cliente de escritorio multiplataforma | P0 |
| Integración de mGBA | P0 |
| Conexión al servicio central | P0 |
| Catálogo de mundos disponibles | P0 |
| Creación y unión a salas públicas | P0 |
| Acceso sin contraseña | P0 |
| Sistema de paquetes y hashes | P0 |
| Chat global | P0 |
| Guardados individuales | P0 |
| Lectura de posición | P0 |
| Presencia de jugadores | P0 |
| Sincronización de movimiento | P0 |
| Reconexión automática | P1 |
| Chat por sala | P1 |
| Intercambios | P2 |
| Combates | P2 |
| Compatibilidad con múltiples ROM hacks | P2 |
| Lista de amigos | P3 |
| Invitaciones | P3 |
| Salas privadas | P3 |
| Eventos comunitarios | P3 |

La prioridad P0 representa las funcionalidades necesarias para conseguir la primera versión utilizable.

La prioridad P3 agrupa funcionalidades que no justifican retrasar el desarrollo del núcleo multijugador.

## 14. Riesgos y limitaciones

| Riesgo | Impacto | Mitigación |
|---|---|---|
| Diferencias entre ROM hacks | Alto | Adaptadores independientes |
| Direcciones de memoria incorrectas | Alto | Pruebas y documentación |
| Corrupción de guardados | Alto | Backups y validación |
| Versiones diferentes del juego | Alto | Identificación por hash |
| Dependencias incompatibles | Medio | Manifiestos versionados |
| Latencia de red | Medio | Actualizaciones optimizadas |
| Hosting gratuito limitado | Alto | Arquitectura portable y monitoreo |
| Suspensión del servicio cloud | Alto | Backups y despliegue reproducible |
| Incompatibilidad entre sistemas operativos | Alto | Pruebas multiplataforma |
| Abuso del chat público | Medio | Rate limiting y moderación |
| Incompatibilidad de licencias | Alto | Auditoría previa |
| Complejidad de intercambios | Alto | Aprovechar cable link emulado |

## 15. Consideraciones legales y de licenciamiento

La ingeniería inversa puede utilizarse como herramienta de interoperabilidad e investigación técnica, pero no significa que cualquier método de análisis, modificación o distribución esté automáticamente autorizado.

Se recomienda:

- Trabajar con copias de juegos obtenidas legítimamente.
- No distribuir ROMs comerciales ni archivos protegidos.
- No incorporar assets protegidos sin autorización.
- No distribuir ROMs modificadas que contengan material protegido sin contar con los derechos necesarios.
- Revisar las condiciones de uso de cada proyecto reutilizado.
- Conservar atribuciones, avisos de copyright y obligaciones de las licencias.
- Evitar utilizar marcas o nombres de forma que sugieran afiliación oficial.

La plataforma deberá separar el código propio, los componentes open source y los archivos de los juegos.

Un repositorio público no implica que su autor haya concedido permiso para copiar o redistribuir su contenido.

Este apartado no constituye asesoramiento jurídico.

## 16. Organización del repositorio

Se recomienda mantener una separación entre cliente, servidor, adaptadores, paquetes y documentación.

```text
pokemon-private-worlds/
│
├── client/
│   ├── application/
│   ├── emulator/
│   ├── networking/
│   ├── rendering/
│   ├── package-manager/
│   └── ui/
│
├── server/
│   ├── api/
│   ├── directory/
│   ├── rooms/
│   ├── players/
│   ├── chat/
│   ├── synchronization/
│   └── persistence/
│
├── adapters/
│   ├── gba/
│   ├── pokemon-firered/
│   └── pokemon-emerald/
│
├── packages/
│   ├── manifests/
│   └── patches/
│
├── protocol/
│   ├── messages/
│   └── schemas/
│
├── infrastructure/
│   ├── docker/
│   └── deployment/
│
├── docs/
│   ├── architecture/
│   ├── reverse-engineering/
│   ├── compatibility/
│   ├── hosting/
│   └── decisions/
│
└── tests/
```

Se recomienda documentar las decisiones arquitectónicas mediante ADR (Architecture Decision Records), especialmente las relacionadas con:

- Motor de emulación.
- Framework multiplataforma.
- Protocolo de red.
- Hosting.
- Formato de paquetes.
- Compatibilidad de ROMs.
- Tratamiento de los guardados.

## 17. Criterios de éxito del proyecto

La primera versión se considerará exitosa cuando se cumplan las siguientes condiciones:

1. Un usuario puede descargar e instalar el cliente en su sistema operativo.
2. El cliente puede conectarse al servicio central público.
3. El menú muestra los mundos disponibles.
4. Un usuario puede crear una sala pública sin contraseña.
5. Otro usuario puede encontrar esa sala y unirse.
6. El cliente comprueba que ambos utilizan exactamente la misma versión del juego.
7. Los participantes pueden comunicarse mediante el chat global.
8. Cada jugador ejecuta su propia partida.
9. Dos jugadores pueden verse y desplazarse por el mismo mapa.
10. El servicio central permanece disponible independientemente de que haya jugadores conectados.

## 18. Evaluación final y recomendación

El proyecto es técnicamente viable si se limita inicialmente a juegos de tercera generación y se adopta una arquitectura modular.

La dificultad principal no será desarrollar el servidor de red, sino integrar correctamente el emulador, interpretar el estado interno de los juegos y conseguir que diferentes clientes mantengan una representación coherente del mundo.

La plataforma deberá diseñarse alrededor de tres principios:

**1. Independencia del juego:** el servidor no debe depender de las estructuras internas de cada ROM hack. Esa responsabilidad pertenece a los adaptadores.

**2. Independencia del cliente:** Windows, Linux y macOS deben utilizar el mismo protocolo y los mismos paquetes de juego.

**3. Independencia del alojamiento:** el servicio debe poder desplegarse en diferentes proveedores sin reescribir la lógica multijugador.

Se recomienda comenzar con un único juego de GBA y construir el siguiente MVP:

- Cliente de escritorio con mGBA.
- Servicio central desplegado en la nube.
- Catálogo de mundos.
- Creación y unión a salas públicas.
- Chat global.
- Sistema de manifiestos y verificación de ROMs.
- Sincronización de posiciones entre dos jugadores.

No se recomienda implementar todavía lista de amigos, invitaciones, salas privadas ni un sistema avanzado de cuentas.

El objetivo inicial no es construir un MMORPG completo, sino demostrar que podemos conectar instancias independientes de un videojuego Pokémon y hacer que compartan una representación coherente del mundo, mediante una plataforma propia, accesible y multiplataforma.

---

## 19. Referencias técnicas

### Emulación

- [mGBA — GitHub](https://github.com/mgba-emu/mgba)
- [Qt — Framework multiplataforma](https://www.qt.io/)
- [mGBA — Sitio oficial](https://mgba.io/)

### Multijugador y sincronización

- [GBA-PK Multiplayer — GitHub](https://github.com/TheHunterManX/GBA-PK-multiplayer)
- [Unbound Multiplayer Wrapper — GitHub](https://github.com/AdishAZ/Unbound)

### Decompilación y ROM hacking

- [pret/pokeemerald — GitHub](https://github.com/pret/pokeemerald)
- [pokeemerald-expansion — GitHub](https://github.com/rh-hideout/pokeemerald-expansion)

### Infraestructura y hosting

- [Oracle Cloud Free Tier](https://www.oracle.com/cloud/free/)
- [Oracle Always Free Resources](https://docs.oracle.com/en-us/iaas/Content/FreeTier/freetier_topic-Always_Free_Resources.htm)
- [Azure for Students](https://azure.microsoft.com/en-us/free/students)
- [Cloudflare Workers](https://developers.cloudflare.com/workers/)
- [Cloudflare Durable Objects](https://developers.cloudflare.com/durable-objects/)
- [Render Free Instances](https://render.com/docs/free)
- [Koyeb Free Instances](https://www.koyeb.com/docs/faqs/pricing)

### Herramientas de investigación

- [Ghidra](https://ghidra-sre.org/)
- [ImHex](https://github.com/WerWolv/ImHex)
- [Protocol Buffers](https://protobuf.dev/)
- [WebSocket API](https://developer.mozilla.org/en-US/docs/Web/API/WebSockets_API)

**Nota:** los repositorios, sus licencias y los límites de los proveedores de hosting deben revisarse nuevamente antes de tomar decisiones de incorporación de código o despliegue.