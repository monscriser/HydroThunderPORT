# HydroThunderPORT: Hydro Thunder Hurricane en PC, Windows y Linux

[English](README.md) · [Português (Brasil)](README.pt-BR.md) · **Español**

Hydro Thunder Hurricane como código nativo en Windows y Linux, con un renderizador Vulkan hecho para él. Juega el original como siempre fue o el nuevo modo Reworked, con garaje, mejoras y lanchas hechas por jugadores.

[**Descargar**](https://github.com/monscriser/HydroThunderPORT/releases/latest) · [Sitio](https://monscriser.github.io/HydroThunderPORT/es/) · [Lanchas y mods](https://hydrothunderport.pages.dev/) · [Informar de un problema](https://github.com/monscriser/HydroThunderPORT/issues)

[![Get it on RecompLauncher](https://img.shields.io/badge/RecompLauncher-HydroThunderPORT-ffc91f?labelColor=06263b)](https://recomplauncher.com/game/hydrothunderport)

<p align="center">
  <img src="docs/img/2.0/race-on.jpg" width="100%" alt="Efectos activados">
</p>

> El juego no está incluido. Necesitas tu propia copia, su actualización 0.0.2.1 y, si lo tienes, el DLC.

## Corregido en la 2.2.1

- **Inicio**: si algo retiene o bloquea la apertura, como un antivirus, los clics repetidos ya no se acumulan y el programa dice qué pasó.
- **Lanchas de mod**: el humo de los escapes ahora se ve en la carrera cuando sopla el nitro, como en Brutus V8.
- **Pistas del DLC**: vuelven los sonidos del escenario para quien importó el DLC desde un paquete. No hace falta importarlo de nuevo. Gracias a [Koufu765](https://github.com/Koufu765) por el reporte y el registro.
- **Monitores ultrawide**: la pantalla completa exclusiva ya no se abre en 16:9 con franjas negras, y el tutorial ocupa toda la pantalla. Gracias a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) por el reporte.
- **RecompLauncher**: la elección entre Reworked y Original está arriba de las opciones.

## Nuevo en la 2.2.0

- **Equilibrio de las lanchas**: en Profesional, Experto y Demencial, las lanchas más débiles, originales y de mod, reciben velocidad y aceleración para competir. Novato no cambia. En Original y en Reworked. Gracias a [avidichard](https://github.com/avidichard) por la idea.
- **Reto del día** en Reworked: son 365, pagados en créditos o puntos de mejora. Para desactivarlo: Reworked > Juego y trucos > Avisos > Reto del día. La señal dorada de lancha nueva también se desactiva ahí, en Aviso de lancha nueva.
- **Mods**: lista que baja, las más descargadas primero, con las barras de cada lancha. Puntúa sin cuenta, en el launcher y en el juego. Hasta 100 lanchas instaladas, con mucha menos memoria, y una señal dorada cuando hay una nueva.
- **13 idiomas** en el launcher y en el sitio de mods, según tu sistema.

## Qué cambió desde la FINAL BUILD

### Renderizador

- Renderizador Vulkan nuevo, que lee las órdenes de dibujo del propio juego en lugar del chip gráfico emulado de Xbox 360.
- La escena 3D se dibuja a la resolución de tu pantalla, o por encima. MSAA 2x/4x, SMAA y FXAA.
- AMD FSR 3.1 en los dos sistemas, NVIDIA DLSS (tarjetas RTX) e Intel XeSS en Windows. Generación de fotogramas con AMD FSR 3.1 o NVIDIA DLSS (Windows, RTX 40+): el juego va a la mitad de los Hz de tu pantalla y la otra mitad se genera (experimental).
- Las imágenes en 16:10, 21:9 y 32:9 muestran más pista a los lados o arriba, sin estirar nada.
- Lo que está oculto detrás de las paredes no se dibuja, y los dibujos iguales seguidos se juntan. La distancia de visión tiene tres niveles.
- Texturas HD opcionales (511), que se descargan y se quitan en el launcher. Están listas antes de la salida y dejan la memoria al cambiar de pista.

### Efectos gráficos

- Sombras suaves, oclusión ambiental, agua nueva con reflejos, cáusticas, niebla, rayos de sol, Bloom, tono, exposición y desenfoque de movimiento.
- Todos vienen apagados, y entonces la imagen es la original. Hay seis perfiles, elección por pista y el coste de cada efecto en pantalla.
- Funcionan en los dos modos y se pueden cambiar durante la carrera.

### Modo Reworked

- Partida propia. El modo Original y su partida siguen como estaban.
- Los créditos se gastan en pistas, lanchas, campeonatos y mejoras, con premios y precios nuevos.
- Garaje: cinco mejoras por lancha, colores, pegatinas, letras, banderas, nombre de la lancha y estadísticas. Cada partida empieza con 5 puntos de mejora gratis.
- Cada logro paga créditos, y los más difíciles también dan puntos de mejora. Se puede desactivar.
- Dificultad Demencial: los rivales de Experto, y tu lancha explota al tocar las paredes.
- Modo fotografía con cámara libre y fotos de hasta 8K.

### En los dos modos

- Cualquier lancha en cualquier dificultad. El nivel cambia a los rivales, no tu lancha.
- Lanchas hechas por jugadores: búscalas por categoría o nota, míralas en 3D e instálalas sin salir del juego, solo con el mando. El launcher también lo hace.
- Una lancha puede traer hasta 8 skins, cada una con sus piezas, turbo y rareza (común, épica o legendaria).
- Opciones dentro del juego: casi todos los gráficos cambian al momento, incluso en plena carrera. Los iconos de los botones siguen tu mando (Xbox, PlayStation, Nintendo) o el teclado.
- 13 idiomas, en el texto de todo el juego: empieza en el idioma de tu sistema y cambia al momento en las opciones, incluso en plena carrera. Ruso, polaco, turco y chino simplificado son nuevos. Las voces siguen en los idiomas que el juego ya tenía.
- Los logros se guardan en tu ordenador y se ven en el juego y en el launcher. El que pedía victorias en línea ahora cuenta las de pantalla dividida.
- Pantalla dividida para 2 a 4 jugadores en el mismo ordenador, en los dos modos.

### Launcher

- Aspecto nuevo, que funciona solo con el mando. La primera instalación es guiada.
- Copias automáticas de la partida con restauración, editor de partida y pinturas en ZIP para compartir.
- Analizador de rendimiento: mide tus carreras y crea una página con gráficos, caídas y su causa probable. Viene apagado.
- En Linux el juego se cierra bien cuando Steam lo termina. Se quitó la integración con Lossless Scaling.

### Corregido

- Las estelas de viento junto a la lancha en caída ya no empiezan con un corte seco: aparecen poco a poco.
- La lata de turbo que pasaba junto a la cámara quedaba cortada y dejaba una línea azul en la pantalla por un instante. Ya no ocurre.
- La nave del Área 51 termina su descenso en vez de saltar al final.
- Las texturas HD ya no aparecen tarde al final de la carrera ni en los carteles pequeños.
- El agua ya no cubre parte de la cubierta, y los reflejos aparecen y se van poco a poco en vez de saltar.
- Las sombras se quedan quietas cuando la cámara se mueve.
- Las texturas ya no se pierden tras la primera carrera con 4 jugadores, y las sesiones largas, de 11 pistas seguidas, mantienen la memoria en su sitio.
- Con los efectos activados, la primera carrera de una pista ya tiene todo el escenario desde el principio.
- Instalar y jugar funciona en carpetas con nombres en ruso, chino o con acentos.

## Fotos

| Efectos apagados | Efectos activados |
| --- | --- |
| ![Efectos apagados](docs/img/2.0/race-off.jpg) | ![Efectos activados](docs/img/2.0/race-on.jpg) |

<p align="center">
  <img src="docs/img/2.0/stadium.jpg" width="49%" alt="Copa Tsunami">
  <img src="docs/img/2.0/paris.jpg" width="49%" alt="Sena">
</p>
<p align="center">
  <img src="docs/img/2.0/area51.jpg" width="49%" alt="Área 51">
  <img src="docs/img/2.0/lake-powell.jpg" width="49%" alt="Lago Powell">
</p>
<p align="center">
  <img src="docs/img/2.0/superwide.jpg" width="99%" alt="Imagen en 32:9">
</p>
<p align="center">
  <img src="docs/img/2.0/ultrawide.jpg" width="99%" alt="Imagen en 21:9">
</p>
<p align="center">
  <img src="docs/img/2.0/main-menu.jpg" width="32%" alt="Menú principal">
  <img src="docs/img/2.0/garage.jpg" width="32%" alt="Garaje">
  <img src="docs/img/2.0/upgrades.jpg" width="32%" alt="Mejoras">
</p>
<p align="center">
  <img src="docs/img/2.0/launcher-home.jpg" width="32%" alt="Launcher">
  <img src="docs/img/2.0/launcher-mods.jpg" width="32%" alt="Mods">
  <img src="docs/img/2.0/launcher-save.jpg" width="32%" alt="Editor de partida">
</p>

## Lanchas

Los jugadores modelan lanchas en Blender y las publican en el sitio de mods, con hasta 8 skins cada una. Aparecen al momento en el juego y en el launcher, para descargarlas, correr y dar de 1 a 5 estrellas. El sitio tiene una guía y un kit para crear una lancha con la ayuda de una IA. [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)

<p align="center">
  <img src="docs/img/2.0/boats/corsario-13.jpg" width="32%" alt="Corsário 13">
  <img src="docs/img/2.0/boats/santuario-20.jpg" width="32%" alt="Santuário 20">
  <img src="docs/img/2.0/boats/kyuubi-09.jpg" width="32%" alt="Kyuubi 09">
  <img src="docs/img/2.0/boats/grimorio-05.jpg" width="32%" alt="Grimório 05">
  <img src="docs/img/2.0/boats/kitsune-99.jpg" width="32%" alt="Kitsune 99">
  <img src="docs/img/2.0/boats/shenron-07.jpg" width="32%" alt="Shenron 07">
  <img src="docs/img/2.0/boats/shenlong-07.jpg" width="32%" alt="Shenlong 07">
  <img src="docs/img/2.0/boats/sol-pirata.jpg" width="32%" alt="Sol Pirata">
  <img src="docs/img/2.0/boats/vespera-13.jpg" width="32%" alt="Vespera 13">
</p>

## Rendimiento

![Rendimiento](docs/img/2.0/ally.es.svg)

Carreras reales en una ROG Ally Z1 Extreme con CachyOS, límite de 120 FPS, con la distancia de visión al máximo, texturas HD, SMAA y filtro 16x. Media de las 11 pistas a 1080p: 113,6 FPS a 20 W con los efectos apagados (29/12/2026; de 102,9 a 119,9) y 87,8 FPS a 25 W con el perfil Cinemático, el más pesado (31/12/2026; de 79,0 a 109,3). El gráfico es del Área 51, una de las pistas pesadas: las barras sin efectos son del 28/12. De la 1.3.0 FINAL BUILD no se anotó una media: la barra es el FPS más bajo informado entonces en esta pista, donde la 1.2 bajaba a 55.

Los dos paquetes son PGO: el código del juego se compila con un perfil grabado en carreras reales, y por eso va más rápido.

## Requisitos

| | |
| --- | --- |
| **Sistema** | Windows 10/11 de 64 bits, o Linux con glibc 2.38 o posterior |
| **Mínimo: 720p, 60 FPS, efectos apagados (estimación)** | Procesador de 4 núcleos y 8 hilos (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Tarjeta gráfica con Vulkan 1.3 y 2 GB (GeForce GTX 1050, Radeon RX 560) o Radeon 660M integrada. |
| **Recomendado: 4K, 120 FPS, efectos en Cinemático (estimación)** | Procesador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Tarjeta gráfica con 12 GB o más, del nivel de una GeForce RTX 5070 Ti o Radeon RX 9070 XT. |
| **Disco** | 2 GB, y 4,5 GB más para las texturas HD opcionales |
| **De dónde salen las estimaciones** | Medidas en dos máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS a 720p con 20 W, con 2,3 GB de memoria en uso, y hasta 4,6 GB con Cinemático a 1080p. PC con Ryzen 7 5700X, 32 GB y GeForce RTX 5060 Ti (Windows): a 4K la tarjeta tarda unos 8 ms por fotograma sin efectos, suficiente para 125 FPS, y de 8 a 13 ms con Cinemático, suficiente para 75 a 125 FPS. Los otros modelos citados aquí no se probaron. |
| **Controles** | Mando o teclado, hasta 4 jugadores locales |

## Instalar

1. **Windows:** Extrae el ZIP en una carpeta propia y abre `Launcher-Config.exe`.<br>**Linux:** Permite que la AppImage se ejecute (`chmod +x HydroThunderPORT*.AppImage`) y ábrela.
2. Elige tu juego, la actualización 0.0.2.1 y el DLC. El launcher prepara una copia y no cambia los originales.
3. Elige Original o Reworked y pulsa Jugar. En Ajustes puedes crear el acceso directo de Steam.

¿Vienes de una versión anterior? Extrae la nueva en otra carpeta. El launcher recuerda dónde están el juego y las partidas.

De 1.3.0 a RecompLauncher: las partidas no se mueven solas. 1.3.0 las guardaba en una carpeta `user_data` junto a tu juego (dentro de la carpeta que elegiste como juego, o al lado de la ISO o del paquete que elegiste), salvo que eligieras otro sitio. La copia del launcher lee `recompdata\library\user_data` (Linux: `recompdata/library/user_data`), dentro de la carpeta donde está instalado el juego: copia ahí lo que haya en la antigua, con el juego cerrado. Del mismo modo, los mods que pusiste en `data\MODS` o junto a tu ISO van a `recompdata\library\MODS`.

## RecompLauncher

El paquete trae el archivo de integración de RecompLauncher: instalación guiada, directo al juego, ajustes, partidas en la nube, comprobación de tu copia y la carpeta de mods.

## Limitaciones conocidas

- La generación de fotogramas es experimental: aún no se ha confirmado en una consola portátil, y la espuma puede verse más suave en los fotogramas creados.
- FSR 3.1 y XeSS pueden dejar rastros en la espuma. NVIDIA DLSS necesita Windows y una tarjeta RTX (RTX 40 o posterior para generación de fotogramas).
- 21:9 y 32:9 se probaron en ventanas de esa forma, todavía no en una pantalla ultrawide real.
- Con los efectos activados, la primera apertura de cada pista tarda unos segundos más.
- No hay Xbox LIVE. En Original, Multijugador también corre por la red local, o por una VPN como Radmin VPN, donde también se puede entrar por la dirección de quien creó la partida. Una sala puede tener un código: deja fuera a quien no fue invitado, pero no es una contraseña fuerte, pues nada va cifrado. Todos necesitan la misma versión y, si quien creó la partida tiene el DLC, también el DLC, y el cortafuegos de cada ordenador tiene que dejar pasar los puertos UDP 36000 a 36016 (Windows pregunta en la primera partida). No recomendamos abrir puertos en el router. Reworked solo tiene pantalla dividida.

## Juego en línea

Esta versión no tiene partidas en línea por internet, solo red local y VPN. El juego en línea se estudió en serio y se puede hacer, pero necesita un servidor siempre encendido, lo que trae costes mensuales que crecen con el número de jugadores. No puedo asumir ese coste ahora, así que queda para más adelante, sin fecha prometida.

## Versiones

| | |
| --- | --- |
| **2.2.1 REWORKED** | Correcciones: sonidos de las pistas del DLC, monitores ultrawide, opciones de RecompLauncher, humo de las lanchas de mod |
| **2.2.0 REWORKED** | Equilibrio de las lanchas por dificultad, desafío del día, mejor lista de mods, puntuación sin cuenta, 13 idiomas |
| **2.1.0 REWORKED** | Carreras en red local en el Original, las skins de Xbox LIVE se abren sin conexión, protección contra el bloqueo en pantalla completa en Wayland, texturas HD en RecompLauncher |
| **2.0.0 REWORKED** | Renderizador Vulkan nativo, modo Reworked, efectos gráficos, lanchas hechas por jugadores, launcher nuevo |
| **1.3.0 FINAL BUILD** | Shaders de todas las pistas preparados antes del menú |
| **1.2.0 BETA** | Menos trabajo del controlador por dibujo; el hilo de audio dejó de girar en vacío en Linux |
| **1.1.0 BETA** | Editor de partida, jugadores 3 y 4, filtro anisotrópico |
| **1.0.0 BETA** | Compilación PGO y elección de la carpeta de partidas |

## Compilar

Todo lo que se escribió para este proyecto se compila desde el repositorio, sin ningún archivo del juego: launcher, importador, renderizador y runtime, para Windows y Linux. [GitHub Actions](.github/workflows/build.yml) lo hace con cada cambio. El código recompilado del juego no está aquí: lo generas de tu propia copia. Sigue [docs/BUILDING.md](docs/BUILDING.md) (en inglés).

## Informar de un problema

Abre una [issue](https://github.com/monscriser/HydroThunderPORT/issues) con la versión, el sistema, la tarjeta gráfica y el controlador, la pista y lo que hiciste antes del problema. Nunca adjuntes archivos del juego.

## Apoya mi trabajo

Si quieres apoyar mi trabajo como desarrollador independiente, puedes hacerlo en [Patreon](https://www.patreon.com/monscriser). El apoyo es opcional: cada versión sigue siendo gratis e igual para todos, y nunca se ofrecen archivos del juego.

## Créditos

Gracias a cada persona y proyecto de abajo. Las licencias están en [`licenses/`](licenses/).

**El juego**

- [Vector Unit](https://www.vectorunit.com/): hizo Hydro Thunder Hurricane; Microsoft Game Studios lo publicó
- Midway: hizo el primer Hydro Thunder

**Base del proyecto**

- [htrecomp](https://github.com/visibou/htrecomp), de visibou: el comienzo de este port y las notas del formato de la partida
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), de Tom Clay y colaboradores: convierte el código de Xbox 360 en código nativo
- [Xenia](https://github.com/xenia-project/xenia), de Ben Vanik y colaboradores: el emulador del que viene ReXGlue
- [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), de Gustavo Garcia (ElGuslml): la base del renderizador nuevo
- [DiligentCore](https://github.com/DiligentGraphics/DiligentCore), de Diligent Graphics: la capa Vulkan del renderizador
- [XexTool-RE](https://github.com/mrtitanic777/XexTool-RE), de Logan Greer y colaboradores: lee tu copia del juego

**Ideas y referencias**

- [Xenia Canary](https://github.com/xenia-canary/xenia-canary): formas de gastar menos procesador en los dibujos
- [Xenia Edge](https://github.com/has207/xenia-edge), de has207: envío más rápido de texturas y constantes
- [peerloomllc/xenia-canary](https://github.com/peerloomllc/xenia-canary): búferes de constantes dinámicos
- [King Kong Recompiled](https://github.com/TekRantGaming/king-kong-recompiled), de TekRantGaming y colaboradores: cómo encontrar la cámara de la escena (código adaptado)
- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp): la idea de renderizador nativo que sigue NativeXRenderer
- [Hell's Gate](https://github.com/florinp93/hells-gate-recomp), de florinp93: esa idea en ReXGlue con DiligentCore
- [PiratesAtWorldsEndRecomp](https://github.com/ElGuslml/PiratesAtWorldsEndRecomp) y [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: NativeXRenderer en otros juegos
- [UFC3ReX](https://github.com/360recomper/UFC3ReX) y [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): proyectos estudiados en la planificación
- [UFC3MONS](https://github.com/monscriser/UFC3MONS): proyecto hermano: launcher y rendimiento
- [Lossless Scaling](https://store.steampowered.com/app/993090/): [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, y su [plugin de Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): generación de fotogramas en las versiones anteriores

**Imagen**

- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK): FSR 3.1 y generación de fotogramas, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) y [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)
- [NVIDIA DLSS](https://github.com/NVIDIA/DLSS) e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)
- [Intel XeSS](https://github.com/intel/xess): escalado de imagen en Windows
- [SMAA](https://github.com/iryoku/smaa), de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro y Diego Gutierrez
- [hdtext](https://github.com/hdtext/hdtexthydrothunder): las texturas HD opcionales

**Bibliotecas y herramientas**

- [Dear ImGui](https://github.com/ocornut/imgui), de Omar Cornut: el launcher y los paneles
- [SDL](https://github.com/libsdl-org/SDL) y [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): mandos
- [FFmpeg](https://ffmpeg.org/): sonido del juego
- [LLVM](https://llvm.org/) y [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: el compilador
- [Khronos](https://github.com/KhronosGroup): Vulkan Headers y Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers y glslang
- [volk](https://github.com/zeux/volk), Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap y aes_128
- [three.js](https://github.com/mrdoob/three.js) y [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): el sitio de mods
- [RecompLauncher](https://github.com/elripalda/RecompLauncher), de elripalda: el formato de la integración

**Arte y letras**

- [SteamGridDB](https://www.steamgriddb.com/game/34946): arte para Steam de CriticalComposer, JayTYo, mickeya42 y Monscriser
- [Barlow](https://github.com/jpt/barlow), Anybody, Roboto, Karla y Noto Sans SC: las fuentes

**Comunidad**

- [Xarishark](https://github.com/Xarishark): el soporte de RecompLauncher y las carreras en red local
- [avidichard](https://github.com/avidichard): la idea del equilibrio de las lanchas por dificultad y de las barras de cada mod
- [undecuple](https://github.com/undecuple): el límite de FPS que no se guardaba
- [Informes](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI y game713
- [Lanchas](https://hydrothunderport.pages.dev/): todos los que las crean, puntúan y corren con ellas

Proyecto no oficial de la comunidad, sin relación con Microsoft, Xbox ni Vector Unit. Los nombres y el arte del juego son de sus dueños. No se distribuye ningún archivo del juego.
