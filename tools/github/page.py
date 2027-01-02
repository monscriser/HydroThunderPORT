"""page.py <repository clone> <package folder>: writes the public page of the project from one set of texts.
READMEs, release notes, the website (index.html, pt-br/, es/) and the chart. Texts are (English, Portuguese, Spanish)."""
import hashlib, html, json, re, sys
from pathlib import Path

out, pkg = Path(sys.argv[1]), json.loads((Path(sys.argv[2]) / 'package.json').read_text())
pkg_dir = Path(sys.argv[2]); DATE = 'January 2, 2027'
V = pkg['version']; WIN = f'HydroThunderPORT-{V}-windows-x64.zip'; LIN = f'HydroThunderPORT-{V}-linux-x64.AppImage'
REPO = 'https://github.com/monscriser/HydroThunderPORT'; SITE = 'https://monscriser.github.io/HydroThunderPORT/'
MODS = 'https://hydrothunderport.pages.dev/'; RECOMP = 'https://recomplauncher.com/game/hydrothunderport'
VT = 'https://www.virustotal.com/gui/file/'
LANG = ('en', 'pt-BR', 'es'); NAME = ('English', 'Português (Brasil)', 'Español'); README = ('README.md', 'README.pt-BR.md', 'README.es.md')
FOLDER = ('', 'pt-br/', 'es/')

LEDE = ('Hydro Thunder Hurricane running as native code on Windows and Linux, with a Vulkan renderer made for it. Play the original game as it was, or the new Reworked mode with a garage, upgrades and boats made by players.',
        'Hydro Thunder Hurricane rodando como código nativo no Windows e no Linux, com um renderizador Vulkan feito para ele. Jogue o original como sempre foi ou o novo modo Reworked, com garagem, melhorias e barcos feitos por jogadores.',
        'Hydro Thunder Hurricane como código nativo en Windows y Linux, con un renderizador Vulkan hecho para él. Juega el original como siempre fue o el nuevo modo Reworked, con garaje, mejoras y lanchas hechas por jugadores.')
OWN = ('The game is not included. You need your own copy, its update 0.0.2.1 and, if you have it, the DLC.',
       'O jogo não vem junto. Você precisa da sua própria cópia, da atualização 0.0.2.1 e, se tiver, da DLC.',
       'El juego no está incluido. Necesitas tu propia copia, su actualización 0.0.2.1 y, si lo tienes, el DLC.')
T = dict(
 new=('What changed since the FINAL BUILD', 'O que mudou desde a FINAL BUILD', 'Qué cambió desde la FINAL BUILD'),
 get=('Download', 'Baixar', 'Descargar'), look=('Graphics', 'Gráficos', 'Gráficos'), boats=('Boats', 'Barcos', 'Lanchas'),
 perf=('Performance', 'Desempenho', 'Rendimiento'), start=('Install', 'Instalar', 'Instalar'), limits=('Known limitations', 'Limitações conhecidas', 'Limitaciones conocidas'),
 credits=('Credits', 'Créditos', 'Créditos'), req=('Requirements', 'Requisitos', 'Requisitos'), build=('Building from source', 'Compilar', 'Compilar'),
 modes=('Two modes', 'Dois modos', 'Dos modos'), recomp=('RecompLauncher', 'RecompLauncher', 'RecompLauncher'), report=('Report a problem', 'Relatar um problema', 'Informar de un problema'),
 sponsor=('Support my work', 'Apoie o meu trabalho', 'Apoya mi trabajo'), history=('Versions', 'Versões', 'Versiones'), photos=('Photos', 'Fotos', 'Fotos'))

# title, items
NEW = [
 (('Renderer', 'Renderizador', 'Renderizador'), [
  ('New Vulkan renderer that reads the drawing calls of the game itself, in place of the emulated Xbox 360 graphics chip.', 'Renderizador Vulkan novo, que lê os comandos de desenho do próprio jogo no lugar do chip gráfico emulado do Xbox 360.', 'Renderizador Vulkan nuevo, que lee las órdenes de dibujo del propio juego en lugar del chip gráfico emulado de Xbox 360.'),
  ('The 3D scene is drawn at the resolution of your screen, or above it. MSAA 2x/4x, SMAA and FXAA.', 'A cena 3D é desenhada na resolução da sua tela, ou acima dela. MSAA 2x/4x, SMAA e FXAA.', 'La escena 3D se dibuja a la resolución de tu pantalla, o por encima. MSAA 2x/4x, SMAA y FXAA.'),
  ('AMD FSR 3.1 on both systems, NVIDIA DLSS (RTX cards) and Intel XeSS on Windows. Frame generation with AMD FSR 3.1 or NVIDIA DLSS (Windows, RTX 40+): the game runs at half the refresh rate of your screen and the other half is generated (experimental).', 'AMD FSR 3.1 nos dois sistemas, NVIDIA DLSS (placas RTX) e Intel XeSS no Windows. Geração de quadros com AMD FSR 3.1 ou NVIDIA DLSS (Windows, RTX 40+): o jogo roda na metade dos Hz da sua tela e a outra metade é gerada (experimental).', 'AMD FSR 3.1 en los dos sistemas, NVIDIA DLSS (tarjetas RTX) e Intel XeSS en Windows. Generación de fotogramas con AMD FSR 3.1 o NVIDIA DLSS (Windows, RTX 40+): el juego va a la mitad de los Hz de tu pantalla y la otra mitad se genera (experimental).'),
  ('16:10, 21:9 and 32:9 pictures show more of the track to the sides or above, with nothing stretched.', 'Imagens em 16:10, 21:9 e 32:9 mostram mais da pista dos lados ou em cima, sem esticar nada.', 'Las imágenes en 16:10, 21:9 y 32:9 muestran más pista a los lados o arriba, sin estirar nada.'),
  ('What is hidden behind walls is not drawn, and equal draws in a row are joined. Draw distance has three levels.', 'O que está escondido atrás das paredes não é desenhado, e desenhos iguais seguidos são juntados. A distância de visão tem três níveis.', 'Lo que está oculto detrás de las paredes no se dibuja, y los dibujos iguales seguidos se juntan. La distancia de visión tiene tres niveles.'),
  ('Optional HD textures (511), downloaded and removed in the launcher. They are ready before the race starts and leave memory when the track changes.', 'Texturas HD opcionais (511), baixadas e removidas pelo launcher. Ficam prontas antes da largada e saem da memória quando a pista muda.', 'Texturas HD opcionales (511), que se descargan y se quitan en el launcher. Están listas antes de la salida y dejan la memoria al cambiar de pista.')]),
 (('Graphics effects', 'Efeitos gráficos', 'Efectos gráficos'), [
  ('Soft shadows, ambient occlusion, new water with reflections, caustics, fog, sun shafts, Bloom, tone, exposure and motion blur.', 'Sombras suaves, oclusão de ambiente, água nova com reflexos, cáusticas, névoa, raios de sol, Bloom, tons, exposição e desfoque de movimento.', 'Sombras suaves, oclusión ambiental, agua nueva con reflejos, cáusticas, niebla, rayos de sol, Bloom, tono, exposición y desenfoque de movimiento.'),
  ('All start off, and then the picture is the original one. There are six presets, a choice per track, and the cost of each effect on screen.', 'Todos vêm desligados, e então a imagem é a original. Há seis perfis prontos, escolha por pista e o custo de cada efeito na tela.', 'Todos vienen apagados, y entonces la imagen es la original. Hay seis perfiles, elección por pista y el coste de cada efecto en pantalla.'),
  ('They work in both modes, and can be changed during the race.', 'Valem nos dois modos e podem ser trocados durante a corrida.', 'Funcionan en los dos modos y se pueden cambiar durante la carrera.')]),
 (('Reworked mode', 'Modo Reworked', 'Modo Reworked'), [
  ('A save of its own. The Original mode and its save stay as they were.', 'Save próprio. O modo Original e o save dele continuam como estavam.', 'Partida propia. El modo Original y su partida siguen como estaban.'),
  ('Credits are spent on tracks, boats, championships and upgrades, with new prizes and prices.', 'Os créditos são gastos em pistas, barcos, campeonatos e melhorias, com prêmios e preços refeitos.', 'Los créditos se gastan en pistas, lanchas, campeonatos y mejoras, con premios y precios nuevos.'),
  ('Garage: five upgrades per boat, colours, stickers, letters, flags, a name for the boat and statistics. Every save starts with 5 free upgrade points.', 'Garagem: cinco melhorias por barco, cores, adesivos, letras, bandeiras, nome do barco e estatísticas. Todo save começa com 5 pontos grátis de melhoria.', 'Garaje: cinco mejoras por lancha, colores, pegatinas, letras, banderas, nombre de la lancha y estadísticas. Cada partida empieza con 5 puntos de mejora gratis.'),
  ('Each achievement pays credits, and the hardest also pay upgrade points. You can turn this off.', 'Cada conquista paga créditos, e as mais difíceis também dão pontos de melhoria. Dá para desligar.', 'Cada logro paga créditos, y los más difíciles también dan puntos de mejora. Se puede desactivar.'),
  ('Insane difficulty: the rivals of Expert, and your boat blows up when it touches a wall.', 'Dificuldade Insana: os rivais do Especialista, e o seu barco explode ao tocar nas paredes.', 'Dificultad Demencial: los rivales de Experto, y tu lancha explota al tocar las paredes.'),
  ('Photo mode with a free camera and pictures up to 8K.', 'Modo fotografia com câmera livre e fotos de até 8K.', 'Modo fotografía con cámara libre y fotos de hasta 8K.')]),
 (('In both modes', 'Nos dois modos', 'En los dos modos'), [
  ('Any boat at any difficulty. The level changes the rivals, not your boat.', 'Qualquer barco em qualquer dificuldade. O nível muda os rivais, não o seu barco.', 'Cualquier lancha en cualquier dificultad. El nivel cambia a los rivales, no tu lancha.'),
  ('Boats made by players: find them by category or rating, see them in 3D and install them without leaving the game, with just the controller. The launcher does it too.', 'Barcos feitos por jogadores: ache por categoria ou nota, veja em 3D e instale sem sair do jogo, só com o controle. O launcher também faz isso.', 'Lanchas hechas por jugadores: búscalas por categoría o nota, míralas en 3D e instálalas sin salir del juego, solo con el mando. El launcher también lo hace.'),
  ('One boat can bring up to 8 skins, each with its own parts, turbo and rarity (common, epic or legendary).', 'Um barco pode trazer até 8 skins, cada uma com peças, turbo e raridade próprios (comum, épica ou lendária).', 'Una lancha puede traer hasta 8 skins, cada una con sus piezas, turbo y rareza (común, épica o legendaria).'),
  ('Options inside the game: most of the graphics change at once, even in the middle of a race. The button icons follow your controller (Xbox, PlayStation, Nintendo) or keyboard.', 'Opções dentro do jogo: quase todos os gráficos mudam na hora, até no meio da corrida. Os ícones dos botões seguem o seu controle (Xbox, PlayStation, Nintendo) ou o teclado.', 'Opciones dentro del juego: casi todos los gráficos cambian al momento, incluso en plena carrera. Los iconos de los botones siguen tu mando (Xbox, PlayStation, Nintendo) o el teclado.'),
  ('13 languages, in the text of the whole game: the game starts in the language of your system and changes at once in the options, even during a race. Russian, Polish, Turkish and Simplified Chinese are new. Voices stay in the languages the game already had.', '13 idiomas, no texto do jogo inteiro: ele abre no idioma do seu sistema e troca na hora pelas opções, até durante a corrida. Russo, polonês, turco e chinês simplificado são novos. As vozes continuam nos idiomas que o jogo já tinha.', '13 idiomas, en el texto de todo el juego: empieza en el idioma de tu sistema y cambia al momento en las opciones, incluso en plena carrera. Ruso, polaco, turco y chino simplificado son nuevos. Las voces siguen en los idiomas que el juego ya tenía.'),
  ('Achievements are kept on your computer and shown in the game and in the launcher. The one that asked for online wins now counts split screen wins.', 'As conquistas ficam no seu computador e aparecem no jogo e no launcher. A que pedia vitórias online agora vale com vitórias em tela dividida.', 'Los logros se guardan en tu ordenador y se ven en el juego y en el launcher. El que pedía victorias en línea ahora cuenta las de pantalla dividida.'),
  ('Split screen for 2 to 4 players on one computer, in both modes.', 'Tela dividida para 2 a 4 jogadores no mesmo computador, nos dois modos.', 'Pantalla dividida para 2 a 4 jugadores en el mismo ordenador, en los dos modos.')]),
 (('Launcher', 'Launcher', 'Launcher'), [
  ('New look, usable with just the controller. The first installation is guided.', 'Visual novo, que funciona só com o controle. A primeira instalação é guiada.', 'Aspecto nuevo, que funciona solo con el mando. La primera instalación es guiada.'),
  ('Automatic save backups with restore, save editor and paints shared as ZIP files.', 'Cópias automáticas do save com restauração, editor de save e pinturas em ZIP para compartilhar.', 'Copias automáticas de la partida con restauración, editor de partida y pinturas en ZIP para compartir.'),
  ('Performance analyzer: measures your races and makes a page with charts, drops and their likely cause. It starts off.', 'Analisador de desempenho: mede as suas corridas e gera uma página com gráficos, quedas e a causa provável. Vem desligado.', 'Analizador de rendimiento: mide tus carreras y crea una página con gráficos, caídas y su causa probable. Viene apagado.'),
  ('On Linux the game closes cleanly when Steam ends it. The Lossless Scaling integration was removed.', 'No Linux, o jogo fecha direito quando a Steam o encerra. A integração com o Lossless Scaling saiu.', 'En Linux el juego se cierra bien cuando Steam lo termina. Se quitó la integración con Lossless Scaling.')]),
 (('Fixed', 'Corrigido', 'Corregido'), [
  ('Wind trails beside a falling boat no longer start with a dry cut: they fade in.', 'As fitas de vento ao lado do barco em queda não começam mais com um corte seco: surgem aos poucos.', 'Las estelas de viento junto a la lancha en caída ya no empiezan con un corte seco: aparecen poco a poco.'),
  ('A can of boost that went past the camera was cut open and left a blue line on the screen for a moment. It is gone.', 'A lata de boost que passava rente à câmera era fatiada e deixava uma listra azul na tela por um instante. Sumiu.', 'La lata de turbo que pasaba junto a la cámara quedaba cortada y dejaba una línea azul en la pantalla por un instante. Ya no ocurre.'),
  ('The alien ship of Area 51 finishes its landing instead of jumping to the end of it.', 'A nave da Área 51 termina a descida em vez de pular para o fim dela.', 'La nave del Área 51 termina su descenso en vez de saltar al final.'),
  ('HD textures no longer show up late near the end of a race or on small signs.', 'As texturas HD não aparecem mais atrasadas no fim da corrida nem nas placas pequenas.', 'Las texturas HD ya no aparecen tarde al final de la carrera ni en los carteles pequeños.'),
  ('Water no longer covers part of the deck, and what it mirrors grows and fades instead of popping in.', 'A água não cobre mais parte do convés, e os reflexos surgem e somem aos poucos em vez de aparecer de repente.', 'El agua ya no cubre parte de la cubierta, y los reflejos aparecen y se van poco a poco en vez de saltar.'),
  ('Shadows stay still while the camera moves.', 'As sombras ficam paradas quando a câmera anda.', 'Las sombras se quedan quietas cuando la cámara se mueve.'),
  ('Textures are not lost after the first race with 4 players, and long sessions of 11 tracks in a row keep the memory in place.', 'As texturas não se perdem mais depois da primeira corrida com 4 jogadores, e sessões longas, de 11 pistas seguidas, mantêm a memória no lugar.', 'Las texturas ya no se pierden tras la primera carrera con 4 jugadores, y las sesiones largas, de 11 pistas seguidas, mantienen la memoria en su sitio.'),
  ('With effects on, the first race of a track has all of its scenery from the start.', 'Com os efeitos ligados, a primeira corrida de uma pista já tem todo o cenário desde o começo.', 'Con los efectos activados, la primera carrera de una pista ya tiene todo el escenario desde el principio.'),
  ('Installing and playing work in folders with Russian, Chinese or accented names.', 'Instalar e jogar funciona em pastas com nomes em russo, chinês ou com acentos.', 'Instalar y jugar funciona en carpetas con nombres en ruso, chino o con acentos.')]),
]
START = {'win': [
  ('Extract the ZIP to a folder of its own and open <code>Launcher-Config.exe</code>.', 'Extraia o ZIP numa pasta só dele e abra o <code>Launcher-Config.exe</code>.', 'Extrae el ZIP en una carpeta propia y abre <code>Launcher-Config.exe</code>.')],
 'lin': [
  ('Allow the AppImage to run (<code>chmod +x HydroThunderPORT*.AppImage</code>) and open it.', 'Permita que o AppImage rode (<code>chmod +x HydroThunderPORT*.AppImage</code>) e abra.', 'Permite que la AppImage se ejecute (<code>chmod +x HydroThunderPORT*.AppImage</code>) y ábrela.')],
 'both': [
  ('Choose your game, the update 0.0.2.1 and the DLC. The launcher prepares a copy and does not change the originals.', 'Escolha o seu jogo, a atualização 0.0.2.1 e a DLC. O launcher prepara uma cópia e não muda os originais.', 'Elige tu juego, la actualización 0.0.2.1 y el DLC. El launcher prepara una copia y no cambia los originales.'),
  ('Pick Original or Reworked and press Play. Settings can create a Steam shortcut.', 'Escolha Original ou Reworked e aperte Jogar. Em Configurações dá para criar o atalho da Steam.', 'Elige Original o Reworked y pulsa Jugar. En Ajustes puedes crear el acceso directo de Steam.')]}
UPG = ('Coming from an older version? Extract the new one to another folder. The launcher remembers where the game and the saves are.',
       'Vindo de uma versão antiga? Extraia a nova em outra pasta. O launcher lembra onde estão o jogo e os saves.',
       '¿Vienes de una versión anterior? Extrae la nueva en otra carpeta. El launcher recuerda dónde están el juego y las partidas.')
UPG13 = ('From 1.3.0 to RecompLauncher: your saves are not moved by themselves. 1.3.0 kept them in a `user_data` folder next to your game (inside the folder you chose as the game, or beside the ISO or package you chose), unless you picked another place. The launcher\'s copy reads `recompdata\\library\\user_data` (Linux: `recompdata/library/user_data`) inside the folder the game is installed in: copy what is in the old folder there, with the game closed. In the same way, mods you put in `data\\MODS` or beside your ISO go to `recompdata\\library\\MODS`.',
         'Da 1.3.0 para o RecompLauncher: os saves não são movidos sozinhos. A 1.3.0 os guardava numa pasta `user_data` junto do seu jogo (dentro da pasta que você escolheu como jogo, ou ao lado da ISO ou do pacote que você escolheu), a não ser que você tenha escolhido outro lugar. A cópia do launcher lê `recompdata\\library\\user_data` (Linux: `recompdata/library/user_data`), dentro da pasta onde o jogo está instalado: copie para lá o que houver na antiga, com o jogo fechado. Do mesmo jeito, os mods que você pôs em `data\\MODS` ou ao lado da sua ISO vão para `recompdata\\library\\MODS`.',
         'De 1.3.0 a RecompLauncher: las partidas no se mueven solas. 1.3.0 las guardaba en una carpeta `user_data` junto a tu juego (dentro de la carpeta que elegiste como juego, o al lado de la ISO o del paquete que elegiste), salvo que eligieras otro sitio. La copia del launcher lee `recompdata\\library\\user_data` (Linux: `recompdata/library/user_data`), dentro de la carpeta donde está instalado el juego: copia ahí lo que haya en la antigua, con el juego cerrado. Del mismo modo, los mods que pusiste en `data\\MODS` o junto a tu ISO van a `recompdata\\library\\MODS`.')
REQ = [(('System', 'Sistema', 'Sistema'), ('Windows 10/11 64-bit, or Linux with glibc 2.38 or newer', 'Windows 10/11 de 64 bits, ou Linux com glibc 2.38 ou mais nova', 'Windows 10/11 de 64 bits, o Linux con glibc 2.38 o posterior')),
       (('Minimum: 720p, 60 FPS, effects off (estimate)', 'Mínimo: 720p, 60 FPS, efeitos desligados (estimativa)', 'Mínimo: 720p, 60 FPS, efectos apagados (estimación)'),
        ('Processor with 4 cores and 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB of RAM. Vulkan 1.3 graphics card with 2 GB (GeForce GTX 1050, Radeon RX 560) or an integrated Radeon 660M.', 'Processador de 4 núcleos e 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Placa de vídeo com Vulkan 1.3 e 2 GB (GeForce GTX 1050, Radeon RX 560) ou Radeon 660M integrada.', 'Procesador de 4 núcleos y 8 hilos (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Tarjeta gráfica con Vulkan 1.3 y 2 GB (GeForce GTX 1050, Radeon RX 560) o Radeon 660M integrada.')),
       (('Recommended: 4K, 120 FPS, Cinematic effects (estimate)', 'Recomendado: 4K, 120 FPS, efeitos no Cinemático (estimativa)', 'Recomendado: 4K, 120 FPS, efectos en Cinemático (estimación)'),
        ('Processor with 8 cores (Ryzen 7 5700X, Core i7-12700). 16 GB of RAM. Graphics card with 12 GB or more, of the level of a GeForce RTX 5070 Ti or Radeon RX 9070 XT.', 'Processador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Placa de vídeo com 12 GB ou mais, do nível de uma GeForce RTX 5070 Ti ou Radeon RX 9070 XT.', 'Procesador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Tarjeta gráfica con 12 GB o más, del nivel de una GeForce RTX 5070 Ti o Radeon RX 9070 XT.')),
       (('Disk', 'Disco', 'Disco'), ('2 GB, and 4.5 GB more for the optional HD textures', '2 GB, e mais 4,5 GB para as texturas HD opcionais', '2 GB, y 4,5 GB más para las texturas HD opcionales')),
       (('Where the estimates come from', 'De onde vêm as estimativas', 'De dónde salen las estimaciones'),
        ('Measured on two machines. ROG Ally Z1 Extreme (CachyOS): 119.5 FPS at 720p with 20 W, 2.3 GB of memory in use, and up to 4.6 GB with Cinematic at 1080p. PC with a Ryzen 7 5700X, 32 GB and a GeForce RTX 5060 Ti (Windows): at 4K the card takes about 8 ms per frame with effects off, enough for 125 FPS, and 8 to 13 ms with Cinematic, enough for 75 to 125 FPS. The other models named here were not tested.', 'Medidas em duas máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS em 720p com 20 W, com 2,3 GB de memória em uso, e até 4,6 GB no Cinemático em 1080p. PC com Ryzen 7 5700X, 32 GB e GeForce RTX 5060 Ti (Windows): em 4K a placa leva cerca de 8 ms por quadro sem efeitos, o bastante para 125 FPS, e de 8 a 13 ms no Cinemático, o bastante para 75 a 125 FPS. Os outros modelos citados aqui não foram testados.', 'Medidas en dos máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS a 720p con 20 W, con 2,3 GB de memoria en uso, y hasta 4,6 GB con Cinemático a 1080p. PC con Ryzen 7 5700X, 32 GB y GeForce RTX 5060 Ti (Windows): a 4K la tarjeta tarda unos 8 ms por fotograma sin efectos, suficiente para 125 FPS, y de 8 a 13 ms con Cinemático, suficiente para 75 a 125 FPS. Los otros modelos citados aquí no se probaron.')),
       (('Input', 'Controles', 'Controles'), ('Controller or keyboard, up to 4 local players', 'Controle ou teclado, até 4 jogadores locais', 'Mando o teclado, hasta 4 jugadores locales'))]
PERF = ('Real races on a ROG Ally Z1 Extreme with CachyOS, limit of 120 FPS, with draw distance at the maximum, HD textures, SMAA and 16x filtering. Average of the 11 tracks at 1080p: 113.6 FPS at 20 W with effects off (December 29, 2026; from 102.9 to 119.9) and 87.8 FPS at 25 W with the Cinematic preset, the heaviest one (December 31, 2026; from 79.0 to 109.3). The chart is of Area 51, one of the heavy tracks: the bars with effects off are of December 28. The 1.3.0 FINAL BUILD had no average written down: its bar is the lowest FPS reported at the time on this track, where 1.2 went down to 55.',
        'Corridas reais num ROG Ally Z1 Extreme com CachyOS, limite de 120 FPS, com a distância de visão no máximo, texturas HD, SMAA e filtro 16x. Média das 11 pistas em 1080p: 113,6 FPS a 20 W com os efeitos desligados (29/12/2026; de 102,9 a 119,9) e 87,8 FPS a 25 W com o perfil Cinemático, o mais pesado (31/12/2026; de 79,0 a 109,3). O gráfico é da Área 51, uma das pistas pesadas: as barras sem efeitos são de 28/12. A 1.3.0 FINAL BUILD não teve média anotada: a barra é o menor FPS relatado na época nesta pista, onde a 1.2 caía a 55.',
        'Carreras reales en una ROG Ally Z1 Extreme con CachyOS, límite de 120 FPS, con la distancia de visión al máximo, texturas HD, SMAA y filtro 16x. Media de las 11 pistas a 1080p: 113,6 FPS a 20 W con los efectos apagados (29/12/2026; de 102,9 a 119,9) y 87,8 FPS a 25 W con el perfil Cinemático, el más pesado (31/12/2026; de 79,0 a 109,3). El gráfico es del Área 51, una de las pistas pesadas: las barras sin efectos son del 28/12. De la 1.3.0 FINAL BUILD no se anotó una media: la barra es el FPS más bajo informado entonces en esta pista, donde la 1.2 bajaba a 55.')
PGO = ('Both packages are PGO builds: the game code is compiled with a profile recorded in real races, so it runs faster.',
       'Os dois pacotes são PGO: o código do jogo é compilado com um perfil gravado em corridas reais, e por isso roda mais rápido.',
       'Los dos paquetes son PGO: el código del juego se compila con un perfil grabado en carreras reales, y por eso va más rápido.')
LIMITS = [
  ('Frame generation is experimental: it was not confirmed yet on a handheld, and foam can look softer in the frames it makes.', 'A geração de quadros é experimental: ainda não foi confirmada num portátil, e a espuma pode ficar mais suave nos quadros criados.', 'La generación de fotogramas es experimental: aún no se ha confirmado en una consola portátil, y la espuma puede verse más suave en los fotogramas creados.'),
  ('FSR 3.1 and XeSS can leave trails in the foam. NVIDIA DLSS needs Windows and an RTX card (RTX 40 or newer for frame generation).', 'O FSR 3.1 e o XeSS podem deixar rastros na espuma. O NVIDIA DLSS precisa de Windows e placa RTX (RTX 40 ou mais nova para geração de quadros).', 'FSR 3.1 y XeSS pueden dejar rastros en la espuma. NVIDIA DLSS necesita Windows y una tarjeta RTX (RTX 40 o posterior para generación de fotogramas).'),
  ('21:9 and 32:9 were tested in windows of that shape, not yet on a real ultrawide screen.', '21:9 e 32:9 foram testados em janelas desse formato, ainda não numa tela ultrawide de verdade.', '21:9 y 32:9 se probaron en ventanas de esa forma, todavía no en una pantalla ultrawide real.'),
  ('With effects on, the first opening of each track takes a few seconds more.', 'Com os efeitos ligados, a primeira abertura de cada pista demora alguns segundos a mais.', 'Con los efectos activados, la primera apertura de cada pista tarda unos segundos más.'),
  ('There is no Xbox LIVE. In Original, Multiplayer also races over the local network, or over a VPN such as Radmin VPN, where a match can also be joined by its host\'s address. A lobby can have a code: it keeps out players who were not invited, but it is no strong password, as nothing is encrypted. Everyone needs the same version and, if the host has the DLC, the DLC too, and the firewall of each computer has to let UDP ports 36000 to 36016 through (Windows asks at the first match). We do not recommend opening ports on the router. Reworked has split screen only.',
   'Não há Xbox LIVE. No Original, o Multijogador também corre pela rede local, ou por uma VPN como a Radmin VPN, onde também dá para entrar pelo endereço de quem criou a partida. Uma sala pode ter um código: ele deixa de fora quem não foi convidado, mas não é uma senha forte, pois nada é criptografado. Todos precisam da mesma versão e, se quem criou a partida tem a DLC, da DLC também, e o firewall de cada computador tem de liberar as portas UDP 36000 a 36016 (o Windows pergunta na primeira partida). Não recomendamos abrir portas no roteador. O Reworked tem só a tela dividida.',
   'No hay Xbox LIVE. En Original, Multijugador también corre por la red local, o por una VPN como Radmin VPN, donde también se puede entrar por la dirección de quien creó la partida. Una sala puede tener un código: deja fuera a quien no fue invitado, pero no es una contraseña fuerte, pues nada va cifrado. Todos necesitan la misma versión y, si quien creó la partida tiene el DLC, también el DLC, y el cortafuegos de cada ordenador tiene que dejar pasar los puertos UDP 36000 a 36016 (Windows pregunta en la primera partida). No recomendamos abrir puertos en el router. Reworked solo tiene pantalla dividida.')]
FIX = (('Fixed in 2.2.1', 'Corrigido na 2.2.1', 'Corregido en la 2.2.1'), [
  ('**Opening**: if something holds or blocks the start, such as an antivirus, repeated clicks no longer pile up and the program says what happened.',
   '**Abertura**: se algo segurar ou bloquear o início, como um antivírus, cliques repetidos não se acumulam mais e o programa diz o que aconteceu.',
   '**Inicio**: si algo retiene o bloquea la apertura, como un antivirus, los clics repetidos ya no se acumulan y el programa dice qué pasó.'),
  ('**Mod boats**: the smoke of the exhausts now shows in the race when the boost blows, as in Brutus V8.',
   '**Barcos de mod**: a fumaça dos escapamentos agora aparece na corrida quando o nitro sopra, como no Brutus V8.',
   '**Lanchas de mod**: el humo de los escapes ahora se ve en la carrera cuando sopla el nitro, como en Brutus V8.'),
  ('**DLC tracks**: the sounds of the scenery are back for those who imported the DLC from a package. No need to import it again. Thank you to [Koufu765](https://github.com/Koufu765) for the report and the log.',
   '**Pistas da DLC**: os sons do cenário voltam para quem importou a DLC por pacote. Não precisa importar de novo. Obrigado a [Koufu765](https://github.com/Koufu765) pelo relato e pelo registro.',
   '**Pistas del DLC**: vuelven los sonidos del escenario para quien importó el DLC desde un paquete. No hace falta importarlo de nuevo. Gracias a [Koufu765](https://github.com/Koufu765) por el reporte y el registro.'),
  ('**Ultrawide monitors**: exclusive full screen no longer opens in 16:9 with black bars, and the tutorial fills the whole screen. Thank you to [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) for the report.',
   '**Monitores ultrawide**: a tela cheia exclusiva não abre mais em 16:9 com faixas pretas, e o tutorial ocupa a tela inteira. Obrigado a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) pelo relato.',
   '**Monitores ultrawide**: la pantalla completa exclusiva ya no se abre en 16:9 con franjas negras, y el tutorial ocupa toda la pantalla. Gracias a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) por el reporte.'),
  ('**RecompLauncher**: the choice between Reworked and Original is at the top of the options.',
   '**RecompLauncher**: a escolha entre Reworked e Original fica no topo das opções.',
   '**RecompLauncher**: la elección entre Reworked y Original está arriba de las opciones.')])
SMALL = ('A small update with fixes only. Thank you to everyone who plays, tests and reports.',
         'Uma atualização pequena, só com correções. Obrigado a todo mundo que joga, testa e relata.',
         'Una actualización pequeña, solo con correcciones. Gracias a todos los que juegan, prueban y reportan.')
NOW = (('New in 2.2.0', 'Novo na 2.2.0', 'Nuevo en la 2.2.0'), [
  ('**Boat balance**: on Pro, Expert and Insane the weaker boats, original and mods, get speed and acceleration to compete. Novice does not change. In Original and in Reworked. Thank you to [avidichard](https://github.com/avidichard) for the idea.',
   '**Equilíbrio dos barcos**: no Profissional, no Especialista e na Insana, os barcos mais fracos, originais e de mod, recebem velocidade e aceleração para disputar. O Novato não muda. Vale no Original e no Reworked. Obrigado a [avidichard](https://github.com/avidichard) pela ideia.',
   '**Equilibrio de las lanchas**: en Profesional, Experto y Demencial, las lanchas más débiles, originales y de mod, reciben velocidad y aceleración para competir. Novato no cambia. En Original y en Reworked. Gracias a [avidichard](https://github.com/avidichard) por la idea.'),
  ('**Daily challenge** in Reworked: 365 of them, paid in credits or upgrade points. To turn it off: Reworked > Game and cheats > Notices > Daily challenge. The golden sign of new boats turns off there too, in New boat notice.',
   '**Desafio do dia** no Reworked: são 365, pagos em créditos ou pontos de melhoria. Para desligar: Reworked > Jogo e trapaças > Avisos > Desafio do dia. O sinal dourado de barco novo também desliga ali, em Aviso de barco novo.',
   '**Reto del día** en Reworked: son 365, pagados en créditos o puntos de mejora. Para desactivarlo: Reworked > Juego y trucos > Avisos > Reto del día. La señal dorada de lancha nueva también se desactiva ahí, en Aviso de lancha nueva.'),
  ('**Mods**: a list that goes down, the most downloaded first, with the bars of each boat. Rate without an account, in the launcher and in the game. Up to 100 boats installed, with much less memory, and a golden sign when there is a new one.',
   '**Mods**: lista que rola para baixo, mais baixados primeiro, com as barras de cada barco. Dê nota sem conta, no launcher e no jogo. Até 100 barcos instalados, com bem menos memória, e um sinal dourado quando há um novo.',
   '**Mods**: lista que baja, las más descargadas primero, con las barras de cada lancha. Puntúa sin cuenta, en el launcher y en el juego. Hasta 100 lanchas instaladas, con mucha menos memoria, y una señal dorada cuando hay una nueva.'),
  ('**13 languages** in the launcher and on the mods site, picked from your system.',
   '**13 idiomas** no launcher e no site de mods, escolhidos pelo seu sistema.',
   '**13 idiomas** en el launcher y en el sitio de mods, según tu sistema.')])
ONLINE = (('Online play', 'Jogo online', 'Juego en línea'),
  ('This version has no online matches over the internet, only the local network and VPN. We looked into it seriously and it can be done, but it needs a server running all the time, which brings monthly costs that grow with the number of players. I cannot take on that cost now, so online is on hold, with no date promised.',
   'Esta versão não tem partidas online pela internet, só rede local e VPN. O online foi estudado a sério e dá para fazer, mas precisa de um servidor sempre ligado, o que traz custos mensais que crescem com o número de jogadores. Não posso assumir esse custo agora, então o online fica para depois, sem data prometida.',
   'Esta versión no tiene partidas en línea por internet, solo red local y VPN. El juego en línea se estudió en serio y se puede hacer, pero necesita un servidor siempre encendido, lo que trae costes mensuales que crecen con el número de jugadores. No puedo asumir ese coste ahora, así que queda para más adelante, sin fecha prometida.'))
BOATS = ('Players model boats in Blender and publish them on the mods site, with up to 8 skins each. They show up in the game and in the launcher right away, for you to download, race and give 1 to 5 stars. The site has a guide and a kit to make a boat with the help of an AI.', 'Jogadores modelam barcos no Blender e publicam no site de mods, com até 8 skins cada. Eles aparecem na hora no jogo e no launcher, para você baixar, correr e dar de 1 a 5 estrelas. O site tem um guia e um kit para criar um barco com a ajuda de uma IA.', 'Los jugadores modelan lanchas en Blender y las publican en el sitio de mods, con hasta 8 skins cada una. Aparecen al momento en el juego y en el launcher, para descargarlas, correr y dar de 1 a 5 estrellas. El sitio tiene una guía y un kit para crear una lancha con la ayuda de una IA.')
RL = ('The package carries the integration file of RecompLauncher: guided setup, straight to the game, settings, saves in the cloud, check of your copy and the mods folder.',
      'O pacote traz o arquivo de integração do RecompLauncher: instalação guiada, direto para o jogo, configurações, saves na nuvem, conferência da sua cópia e a pasta de mods.',
      'El paquete trae el archivo de integración de RecompLauncher: instalación guiada, directo al juego, ajustes, partidas en la nube, comprobación de tu copia y la carpeta de mods.')
SLIDE = ('Drag to compare: effects off and on, same race.', 'Arraste para comparar: efeitos desligados e ligados, mesma corrida.', 'Arrastra para comparar: efectos apagados y activados, misma carrera.')
OFFON = (('Effects off', 'Efeitos desligados', 'Efectos apagados'), ('Effects on', 'Efeitos ligados', 'Efectos activados'))
SHOTS = [('main-menu', ('Main menu', 'Menu principal', 'Menú principal')), ('garage', ('Garage', 'Garagem', 'Garaje')), ('upgrades', ('Upgrades', 'Melhorias', 'Mejoras')),
         ('paris', ('Seine', 'Rio Sena', 'Sena')), ('stadium', ('Tsunami Cup', 'Taça Tsunami', 'Copa Tsunami')), ('effects-menu', ('Options, inside the game', 'Opções, dentro do jogo', 'Opciones, dentro del juego')),
         ('area51', ('Area 51', 'Área 51', 'Área 51')), ('lake-powell', ('Lake Powell', 'Lago Powell', 'Lago Powell')),
         ('ultrawide', ('21:9 picture', 'Imagem em 21:9', 'Imagen en 21:9')), ('superwide', ('32:9 picture', 'Imagem em 32:9', 'Imagen en 32:9')), ('launcher-home', ('Launcher', 'Launcher', 'Launcher')), ('launcher-mods', ('Mods', 'Mods', 'Mods')), ('launcher-save', ('Save editor', 'Editor de save', 'Editor de partida'))]
FLEET = [('corsario-13', 'Corsário 13'), ('santuario-20', 'Santuário 20'), ('kyuubi-09', 'Kyuubi 09'), ('grimorio-05', 'Grimório 05'), ('kitsune-99', 'Kitsune 99'),
         ('shenron-07', 'Shenron 07'), ('shenlong-07', 'Shenlong 07'), ('sol-pirata', 'Sol Pirata'), ('vespera-13', 'Vespera 13')]
# group: [(name, link, what for)]
gh = lambda r: 'https://github.com/' + r
CREDITS = [
 (('The game', 'O jogo', 'El juego'), [
  ('Vector Unit', 'https://www.vectorunit.com/', ('made Hydro Thunder Hurricane; Microsoft Game Studios published it', 'fez o Hydro Thunder Hurricane; a Microsoft Game Studios publicou', 'hizo Hydro Thunder Hurricane; Microsoft Game Studios lo publicó')),
  ('Midway', None, ('made the first Hydro Thunder', 'fez o primeiro Hydro Thunder', 'hizo el primer Hydro Thunder'))]),
 (('Foundation', 'Base do projeto', 'Base del proyecto'), [
  ('htrecomp', gh('visibou/htrecomp'), ('by visibou: the start of this port, and the notes on the save format', 'de visibou: o começo deste port e as anotações do formato do save', 'de visibou: el comienzo de este port y las notas del formato de la partida')),
  ('ReXGlue SDK', gh('rexglue/rexglue-sdk'), ('by Tom Clay and contributors: turns the Xbox 360 code into native code', 'de Tom Clay e colaboradores: transforma o código do Xbox 360 em código nativo', 'de Tom Clay y colaboradores: convierte el código de Xbox 360 en código nativo')),
  ('Xenia', gh('xenia-project/xenia'), ('by Ben Vanik and contributors: the emulator ReXGlue comes from', 'de Ben Vanik e colaboradores: o emulador de onde vem o ReXGlue', 'de Ben Vanik y colaboradores: el emulador del que viene ReXGlue')),
  ('NativeXRenderer', gh('ElGuslml/NativeXRenderer'), ('by Gustavo Garcia (ElGuslml): the base of the new renderer', 'de Gustavo Garcia (ElGuslml): a base do renderizador novo', 'de Gustavo Garcia (ElGuslml): la base del renderizador nuevo')),
  ('DiligentCore', gh('DiligentGraphics/DiligentCore'), ('by Diligent Graphics: the Vulkan layer of the renderer', 'da Diligent Graphics: a camada Vulkan do renderizador', 'de Diligent Graphics: la capa Vulkan del renderizador')),
  ('XexTool-RE', gh('mrtitanic777/XexTool-RE'), ('by Logan Greer and contributors: reads your copy of the game', 'de Logan Greer e colaboradores: lê a sua cópia do jogo', 'de Logan Greer y colaboradores: lee tu copia del juego'))]),
 (('Ideas and references', 'Ideias e referências', 'Ideas y referencias'), [
  ('Xenia Canary', gh('xenia-canary/xenia-canary'), ('ways to spend less processor time on drawing', 'formas de gastar menos processador nos desenhos', 'formas de gastar menos procesador en los dibujos')),
  ('Xenia Edge', gh('has207/xenia-edge'), ('by has207: faster texture uploads and constants', 'de has207: envio mais rápido de texturas e constantes', 'de has207: envío más rápido de texturas y constantes')),
  ('peerloomllc/xenia-canary', gh('peerloomllc/xenia-canary'), ('dynamic constant buffers', 'buffers de constantes dinâmicos', 'búferes de constantes dinámicos')),
  ('King Kong Recompiled', gh('TekRantGaming/king-kong-recompiled'), ('by TekRantGaming and contributors: finding the camera of the scene (adapted code)', 'de TekRantGaming e colaboradores: como achar a câmera da cena (código adaptado)', 'de TekRantGaming y colaboradores: cómo encontrar la cámara de la escena (código adaptado)')),
  ('Unleashed Recompiled', gh('hedge-dev/UnleashedRecomp'), ('the idea of a native renderer that NativeXRenderer follows', 'a ideia de renderizador nativo que o NativeXRenderer segue', 'la idea de renderizador nativo que sigue NativeXRenderer')),
  ("Hell's Gate", gh('florinp93/hells-gate-recomp'), ('by florinp93: that idea on ReXGlue with DiligentCore', 'de florinp93: essa ideia no ReXGlue com o DiligentCore', 'de florinp93: esa idea en ReXGlue con DiligentCore')),
  ('PiratesAtWorldsEndRecomp', gh('ElGuslml/PiratesAtWorldsEndRecomp'), ('and [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), by ElGuslml: NativeXRenderer in other games', 'e [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: o NativeXRenderer em outros jogos', 'y [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: NativeXRenderer en otros juegos')),
  ('UFC3ReX', gh('360recomper/UFC3ReX'), ('and [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): projects studied during planning', 'e [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): projetos estudados no planejamento', 'y [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): proyectos estudiados en la planificación')),
  ('UFC3MONS', gh('monscriser/UFC3MONS'), ('sister project: launcher and performance work', 'projeto irmão: launcher e desempenho', 'proyecto hermano: launcher y rendimiento')),
  ('Lossless Scaling', 'https://store.steampowered.com/app/993090/', ('[lsfg-vk](https://github.com/PancakeTAS/lsfg-vk) by PancakeTAS and its [Decky plugin](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): frame generation in the earlier versions', '[lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, e o [plugin do Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): geração de quadros nas versões anteriores', '[lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, y su [plugin de Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): generación de fotogramas en las versiones anteriores'))]),
 (('Picture', 'Imagem', 'Imagen'), [
  ('AMD FidelityFX', gh('GPUOpen-LibrariesAndSDKs/FidelityFX-SDK'), ('FSR 3.1 and frame generation, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) and [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)', 'FSR 3.1 e geração de quadros, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) e [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)', 'FSR 3.1 y generación de fotogramas, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) y [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)')),
  ('NVIDIA DLSS', gh('NVIDIA/DLSS'), ('and [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)', 'e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)', 'e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)')),
  ('Intel XeSS', gh('intel/xess'), ('upscaling on Windows', 'ampliação de imagem no Windows', 'escalado de imagen en Windows')),
  ('SMAA', gh('iryoku/smaa'), ('by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez', 'de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro e Diego Gutierrez', 'de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro y Diego Gutierrez')),
  ('hdtext', gh('hdtext/hdtexthydrothunder'), ('the optional HD textures', 'as texturas HD opcionais', 'las texturas HD opcionales'))]),
 (('Libraries and tools', 'Bibliotecas e ferramentas', 'Bibliotecas y herramientas'), [
  ('Dear ImGui', gh('ocornut/imgui'), ('by Omar Cornut: the launcher and the panels', 'de Omar Cornut: o launcher e os painéis', 'de Omar Cornut: el launcher y los paneles')),
  ('SDL', gh('libsdl-org/SDL'), ('and [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): controllers', 'e [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): controles', 'y [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): mandos')),
  ('FFmpeg', 'https://ffmpeg.org/', ('sound of the game', 'som do jogo', 'sonido del juego')),
  ('LLVM', 'https://llvm.org/', ('and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) by Martin Storsjö: the compiler', 'e [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: o compilador', 'y [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: el compilador')),
  ('Khronos', gh('KhronosGroup'), ('Vulkan Headers and Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers and glslang', 'Vulkan Headers e Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers e glslang', 'Vulkan Headers y Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers y glslang')),
  ('volk', gh('zeux/volk'), (', Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap and aes_128', ', Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap e aes_128', ', Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap y aes_128')),
  ('three.js', gh('mrdoob/three.js'), ('and [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): the mods site', 'e [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): o site de mods', 'y [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): el sitio de mods')),
  ('RecompLauncher', gh('elripalda/RecompLauncher'), ('by elripalda: the integration format', 'de elripalda: o formato da integração', 'de elripalda: el formato de la integración'))]),
 (('Art and letters', 'Artes e letras', 'Arte y letras'), [
  ('SteamGridDB', 'https://www.steamgriddb.com/game/34946', ('art for Steam by CriticalComposer, JayTYo, mickeya42 and Monscriser', 'artes para a Steam de CriticalComposer, JayTYo, mickeya42 e Monscriser', 'arte para Steam de CriticalComposer, JayTYo, mickeya42 y Monscriser')),
  ('Barlow', gh('jpt/barlow'), (', Anybody, Roboto, Karla and Noto Sans SC: the fonts', ', Anybody, Roboto, Karla e Noto Sans SC: as fontes', ', Anybody, Roboto, Karla y Noto Sans SC: las fuentes'))]),
 (('Community', 'Comunidade', 'Comunidad'), [
  ('Xarishark', gh('Xarishark'), ('the RecompLauncher support and the LAN races', 'o suporte ao RecompLauncher e a corrida em rede local', 'el soporte de RecompLauncher y las carreras en red local')),
  ('avidichard', gh('avidichard'), ('the idea of the boat balance by difficulty and of the bars of each mod', 'a ideia do equilíbrio dos barcos por dificuldade e das barras de cada mod', 'la idea del equilibrio de las lanchas por dificultad y de las barras de cada mod')),
  ('undecuple', gh('undecuple'), ('the frame rate limit that was not saved', 'o limite de FPS que não ficava salvo', 'el límite de FPS que no se guardaba')),
  (('Reports', 'Relatos', 'Informes'), gh('monscriser/HydroThunderPORT/issues?q=is%3Aissue'), ('I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI and game713', 'I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI e game713', 'I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI y game713')),
  (('Boats', 'Barcos', 'Lanchas'), MODS, ('everyone who makes, rates and races them', 'todos que criam, dão nota e correm com eles', 'todos los que las crean, puntúan y corren con ellas'))])]
CRED = ('Thank you to every person and project below. The licenses are in [`licenses/`](LIC).', 'Obrigado a cada pessoa e projeto abaixo. As licenças estão em [`licenses/`](LIC).', 'Gracias a cada persona y proyecto de abajo. Las licencias están en [`licenses/`](LIC).')
def credit(c, l):  # 'name and another: what for', 'name, by someone: what for' or 'name: what for'
    n, d = c[0] if isinstance(c[0], str) else c[0][l], c[2][l]
    return (f'[{n}]({c[1]})' if c[1] else n) + ('' if d[0] == ',' else ' ' if re.match('(and|e|y) ', d) else ', ' if re.match('(by|da|de) ', d) else ': ') + d
def credits(l): return '\n\n'.join(f'**{t[l]}**\n\n' + '\n'.join('- ' + credit(c, l) for c in items) for t, items in CREDITS)
LEGAL = ('Unofficial community project, not affiliated with Microsoft, Xbox or Vector Unit. Names and artwork of the game belong to their owners. No game files are distributed.',
         'Projeto não oficial da comunidade, sem ligação com Microsoft, Xbox ou Vector Unit. Nomes e artes do jogo são dos seus donos. Nenhum arquivo do jogo é distribuído.',
         'Proyecto no oficial de la comunidad, sin relación con Microsoft, Xbox ni Vector Unit. Los nombres y el arte del juego son de sus dueños. No se distribuye ningún archivo del juego.')
PATREON = 'https://www.patreon.com/monscriser'
SPONSOR = tuple(t % PATREON for t in ('If you would like to support my work as an independent developer, you can do so on [Patreon](%s). Support is entirely optional: every release stays free and identical for everyone, and no game files are ever offered.', 'Se quiser apoiar o meu trabalho como desenvolvedor independente, use o [Patreon](%s). O apoio é opcional: toda versão continua grátis e igual para todos, e nenhum arquivo do jogo é oferecido.', 'Si quieres apoyar mi trabajo como desarrollador independiente, puedes hacerlo en [Patreon](%s). El apoyo es opcional: cada versión sigue siendo gratis e igual para todos, y nunca se ofrecen archivos del juego.'))
REPORT = ('Open an [issue](%s/issues) with the version, system, graphics card and driver, the track, and what you did before the problem. Never attach game files.' % REPO,
          'Abra uma [issue](%s/issues) com a versão, o sistema, a placa de vídeo e o driver, a pista e o que você fez antes do problema. Nunca anexe arquivos do jogo.' % REPO,
          'Abre una [issue](%s/issues) con la versión, el sistema, la tarjeta gráfica y el controlador, la pista y lo que hiciste antes del problema. Nunca adjuntes archivos del juego.' % REPO)
BUILD = ('Everything written for this project builds from the repository, without any file of the game: launcher, importer, renderer and runtime, for Windows and Linux. [GitHub Actions](.github/workflows/build.yml) does it on every change. The recompiled code of the game is not here: you make it from your own copy. Follow [docs/BUILDING.md](docs/BUILDING.md).',
         'Tudo o que foi escrito para este projeto compila a partir do repositório, sem nenhum arquivo do jogo: launcher, importador, renderizador e runtime, para Windows e Linux. O [GitHub Actions](.github/workflows/build.yml) faz isso a cada mudança. O código recompilado do jogo não está aqui: você o gera da sua própria cópia. Siga o [docs/BUILDING.md](docs/BUILDING.md) (em inglês).',
         'Todo lo que se escribió para este proyecto se compila desde el repositorio, sin ningún archivo del juego: launcher, importador, renderizador y runtime, para Windows y Linux. [GitHub Actions](.github/workflows/build.yml) lo hace con cada cambio. El código recompilado del juego no está aquí: lo generas de tu propia copia. Sigue [docs/BUILDING.md](docs/BUILDING.md) (en inglés).')
HISTORY = [('2.2.1 REWORKED', ('Fixes: sounds of the DLC tracks, ultrawide monitors, RecompLauncher options, smoke of the mod boats', 'Correções: sons das pistas da DLC, monitores ultrawide, opções do RecompLauncher, fumaça dos barcos de mod', 'Correcciones: sonidos de las pistas del DLC, monitores ultrawide, opciones de RecompLauncher, humo de las lanchas de mod')),
           ('2.2.0 REWORKED', ('Boat balance by difficulty, challenge of the day, a better mods list, ratings without an account, 13 languages', 'Equilíbrio dos barcos por dificuldade, desafio do dia, lista de mods melhor, notas sem conta, 13 idiomas', 'Equilibrio de las lanchas por dificultad, desafío del día, mejor lista de mods, puntuación sin cuenta, 13 idiomas')),
           ('2.1.0 REWORKED', ('LAN races in Original, the Xbox LIVE skins open offline, a guard against the full-screen freeze on Wayland, HD textures in RecompLauncher', 'Corrida em rede local no Original, as skins da Xbox LIVE abrem offline, proteção contra o travamento em tela cheia no Wayland, texturas HD no RecompLauncher', 'Carreras en red local en el Original, las skins de Xbox LIVE se abren sin conexión, protección contra el bloqueo en pantalla completa en Wayland, texturas HD en RecompLauncher')),
           ('2.0.0 REWORKED', ('Native Vulkan renderer, Reworked mode, graphics effects, boats made by players, new launcher', 'Renderizador Vulkan nativo, modo Reworked, efeitos gráficos, barcos feitos por jogadores, launcher novo', 'Renderizador Vulkan nativo, modo Reworked, efectos gráficos, lanchas hechas por jugadores, launcher nuevo')),
           ('1.3.0 FINAL BUILD', ('Shaders of every track prepared before the menu', 'Shaders de todas as pistas preparados antes do menu', 'Shaders de todas las pistas preparados antes del menú')),
           ('1.2.0 BETA', ('Less driver work per draw; the audio thread stopped spinning on Linux', 'Menos trabalho do driver por desenho; a thread de áudio parou de girar à toa no Linux', 'Menos trabajo del controlador por dibujo; el hilo de audio dejó de girar en vacío en Linux')),
           ('1.1.0 BETA', ('Save editor, players 3 and 4, anisotropic filtering', 'Editor de save, jogadores 3 e 4, filtro anisotrópico', 'Editor de partida, jugadores 3 y 4, filtro anisotrópico')),
           ('1.0.0 BETA', ('PGO builds and the choice of the saves folder', 'Compilação PGO e escolha da pasta dos saves', 'Compilación PGO y elección de la carpeta de partidas'))]
RUNS = [(('1.3.0 FINAL BUILD · 720p · lowest FPS reported', '1.3.0 FINAL BUILD · 720p · menor FPS relatado', '1.3.0 FINAL BUILD · 720p · FPS más bajo informado'), None, 70.0),
        (('2.0.0 · 720p · 20 W',) * 3, 119.5, 87.8), (('2.0.0 · 1080p · 20 W',) * 3, 116.2, 78.6),
        (('2.0.0 · 1080p · 25 W · Cinematic effects', '2.0.0 · 1080p · 25 W · efeitos no Cinemático', '2.0.0 · 1080p · 25 W · efectos en Cinemático'), 84.0, 47.1)]
AREA = ('Area 51, ROG Ally', 'Área 51, ROG Ally', 'Área 51, ROG Ally')
METRIC = (('Average FPS', 'FPS médio', 'FPS medio'), ('Worst 1% (FPS)', '1% piores (FPS)', '1% peor (FPS)'))

num = lambda v, l: '–' if v is None else f'{v:.0f}' if v == int(v) else f'{v:.1f}'.replace('.', '.' if l == 0 else ',')
strip = lambda s: re.sub(r'</?code>', '`', s)

# light: for the light theme of GitHub
def chart(l, light=False):
    ink, back, low_c, avg_c = ('#0b2c40', '#f4f8fa', '#7fa9bd', '#e0a800') if light else ('#f6ebd6', '#06263b', '#5f93ab', '#ffc91f')
    y, body = 92, ''
    for name, avg, low in RUNS:
        body += f'<text x="28" y="{y}" class="t">{name[l]}</text>'
        for k, (v, c) in enumerate(x for x in ((avg, avg_c), (low, low_c)) if x[0]):
            w = v / 120 * 640; body += f'<path d="M28 {y + 10 + k * 20}h{w - 4:.1f}q4 0 4 4v10q0 4 -4 4h-{w - 4:.1f}z" fill="{c}"/><text x="{36 + w:.1f}" y="{y + 24 + k * 20}" class="v">{num(v, l)}</text>'
        y += 78 if avg else 58
    y -= 4; leg = ''.join(f'<rect x="{x}" y="48" width="14" height="14" rx="3" fill="{c}"/><text x="{x + 22}" y="60" class="v">{METRIC[m][l]}</text>' for m, (x, c) in enumerate(((28, avg_c), (180, low_c))))
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 760 {y}" role="img" aria-label="{AREA[l]}"><title>{AREA[l]}</title><style>text{{font-family:Barlow,"Segoe UI",sans-serif;fill:{ink}}}.h{{font-size:19px;font-weight:700}}.t{{font-size:16px;font-weight:600}}.v{{font-size:15px}}</style><rect width="760" height="{y}" rx="10" fill="{back}"/><text x="28" y="34" class="h">{AREA[l]}</text>{leg}{body}</svg>'

def write(p, s): p = out / p; p.parent.mkdir(parents=True, exist_ok=True); p.write_text(s, encoding='utf8', newline='\n')
def news(l, h='###'): return '\n\n'.join(f'{h} {t[l]}\n\n' + '\n'.join(f'- {i[l]}' for i in items) for t, items in NEW)
IMG = 'docs/img/2.0/'
def pics(names, l, w): return '<p align="center">\n' + '\n'.join(f'  <img src="{IMG}{n}.jpg" width="{w}%" alt="{dict(SHOTS)[n][l]}">' for n in names) + '\n</p>'
def table(rows, l): return '| | |\n| --- | --- |\n' + '\n'.join(f'| **{a[l]}** | {b[l]} |' for a, b in rows)
def steps(l): return '\n'.join(f'{i}. {s}' for i, s in enumerate([f'**Windows:** {strip(START["win"][0][l])}<br>**Linux:** {strip(START["lin"][0][l])}'] + [strip(s[l]) for s in START['both']], 1))

def readme(l):
    langs = ' · '.join(f'**{NAME[k]}**' if k == l else f'[{NAME[k]}]({README[k]})' for k in range(3))
    links = f'[**{T["get"][l]}**]({REPO}/releases/latest) · [{("Website", "Site", "Sitio")[l]}]({SITE}{FOLDER[l]}) · [{("Boats and mods", "Barcos e mods", "Lanchas y mods")[l]}]({MODS}) · [{T["report"][l]}]({REPO}/issues)'
    return f'''# HydroThunderPORT: Hydro Thunder Hurricane {("on PC, Windows and Linux", "no PC, Windows e Linux", "en PC, Windows y Linux")[l]}

{langs}

{LEDE[l]}

{links}

[![Get it on RecompLauncher](https://img.shields.io/badge/RecompLauncher-HydroThunderPORT-ffc91f?labelColor=06263b)]({RECOMP})

<p align="center">
  <img src="{IMG}race-on.jpg" width="100%" alt="{OFFON[1][l]}">
</p>

> {OWN[l]}

## {FIX[0][l]}

{chr(10).join("- " + x[l] for x in FIX[1])}

## {NOW[0][l]}

{chr(10).join("- " + x[l] for x in NOW[1])}

## {T["new"][l]}

{news(l)}

## {T["photos"][l]}

| {OFFON[0][l]} | {OFFON[1][l]} |
| --- | --- |
| ![{OFFON[0][l]}]({IMG}race-off.jpg) | ![{OFFON[1][l]}]({IMG}race-on.jpg) |

{pics(["stadium", "paris"], l, 49)}
{pics(["area51", "lake-powell"], l, 49)}
{pics(["superwide"], l, 99)}
{pics(["ultrawide"], l, 99)}
{pics(["main-menu", "garage", "upgrades"], l, 32)}
{pics(["launcher-home", "launcher-mods", "launcher-save"], l, 32)}

## {T["boats"][l]}

{BOATS[l]} [{MODS.split("//")[1].rstrip("/")}]({MODS})

<p align="center">
{chr(10).join(f'  <img src="{IMG}boats/{f}.jpg" width="32%" alt="{n}">' for f, n in FLEET)}
</p>

## {T["perf"][l]}

![{T["perf"][l]}]({IMG}ally{["", ".pt-BR", ".es"][l]}.svg)

{PERF[l]}

{PGO[l]}

## {T["req"][l]}

{table(REQ, l)}

## {T["start"][l]}

{steps(l)}

{UPG[l]}

{UPG13[l]}

## {T["recomp"][l]}

{RL[l]}

## {T["limits"][l]}

{chr(10).join("- " + x[l] for x in LIMITS)}

## {ONLINE[0][l]}

{ONLINE[1][l]}

## {T["history"][l]}

{table([((v,) * 3, d) for v, d in HISTORY], l)}

## {T["build"][l]}

{BUILD[l]}

## {T["report"][l]}

{REPORT[l]}

## {T["sponsor"][l]}

{SPONSOR[l]}

## {T["credits"][l]}

{CRED[l].replace("(LIC)", "(licenses/)")}

{credits(l)}

{LEGAL[l]}
'''

HIGH = [
 ('**New Vulkan renderer**, made for this game: the 3D scene at the resolution of your screen, 16:10, 21:9 and 32:9.', '**Renderizador Vulkan novo**, feito para este jogo: a cena 3D na resolução da sua tela, em 16:10, 21:9 e 32:9.', '**Renderizador Vulkan nuevo**, hecho para este juego: la escena 3D a la resolución de tu pantalla, en 16:10, 21:9 y 32:9.'),
 ('**Graphics effects**: water with reflections, soft shadows, sun shafts, fog and more, all optional and off at first.', '**Efeitos gráficos**: água com reflexos, sombras suaves, raios de sol, névoa e mais, todos opcionais e desligados de início.', '**Efectos gráficos**: agua con reflejos, sombras suaves, rayos de sol, niebla y más, todos opcionales y apagados al inicio.'),
 ('**Reworked mode**, with its own save: garage, upgrades, paints, statistics, photo mode and Insane difficulty. The Original stays as it was.', '**Modo Reworked**, com save próprio: garagem, melhorias, pinturas, estatísticas, modo fotografia e dificuldade Insana. O Original continua como era.', '**Modo Reworked**, con partida propia: garaje, mejoras, pinturas, estadísticas, modo fotografía y dificultad Demencial. El Original sigue como era.'),
 ('**Boats made by players**, installed from inside the game, with skins, parts and turbo of their own.', '**Barcos feitos por jogadores**, instalados de dentro do jogo, com skins, peças e turbo próprios.', '**Lanchas hechas por jugadores**, instaladas desde el juego, con skins, piezas y turbo propios.'),
 ('**Optional HD textures**, installed by the launcher.', '**Texturas HD opcionais**, instaladas pelo launcher.', '**Texturas HD opcionales**, instaladas por el launcher.'),
 ('**ROG Ally at 1080p and 20 W: 113.6 FPS on average** over the 11 tracks with effects off, with a limit of 120.', '**ROG Ally em 1080p e 20 W: 113,6 FPS de média** nas 11 pistas, com os efeitos desligados e limite de 120.', '**ROG Ally a 1080p y 20 W: 113,6 FPS de media** en las 11 pistas, con los efectos apagados y límite de 120.'),
 ('**13 languages** in the text of the game, chosen by your system, and a new launcher that works with just the controller.', '**13 idiomas** no texto do jogo, escolhidos pelo seu sistema, e um launcher novo que funciona só com o controle.', '**13 idiomas** en el texto del juego, elegidos por tu sistema, y un launcher nuevo que funciona solo con el mando.')]
ALERT = '''> **EN:** the one alert on the AppImage is from Microsoft only. We believe it is a false positive, possibly from a recent change in its detection. We are studying the cause and will fix it in the next builds, or replace the file of this same version.
>
> **PT:** o único alerta no AppImage é só da Microsoft. Acreditamos ser um falso positivo, talvez por uma mudança recente na detecção dela. Estamos estudando a causa e vamos corrigir nas próximas builds, ou trocar o arquivo desta mesma versão.
>
> **ES:** la única alerta en el AppImage es solo de Microsoft. Creemos que es un falso positivo, quizá por un cambio reciente en su detección. Estamos estudiando la causa y lo corregiremos en las próximas builds, o cambiaremos el archivo de esta misma versión.'''
def virustotal():  # from the VIRUSTOTAL.txt that VIRUSTOTAL.ps1 leaves beside the packages
    t = (pkg_dir / 'VIRUSTOTAL.txt').read_text(encoding='utf-8-sig')
    n = {x: re.search(re.escape(x) + r'\s+(\d+) de (\d+)', t).groups() for x in (WIN, LIN)}
    alone = n[WIN][0] == '0' and n[LIN][0] == '1' and re.search(r'Microsoft: ', t)
    return f'VirusTotal, {DATE}: Windows {n[WIN][0]} of {n[WIN][1]}, Linux {n[LIN][0]} of {n[LIN][1]}.' + ('\n\n' + ALERT if alone else '')
def release():
    sums = '\n'.join(f'{p["sha256"]}  {n}' for n, p in pkg['packages'].items())
    raw = 'https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/' + IMG
    # Only what this version brings; the rest is in the notes of 2.0.0 and in the README
    part = lambda l: f'''### {FIX[0][l]}

{SMALL[l]}

{chr(10).join("- " + x[l] for x in FIX[1])}

### {("Install", "Instalar", "Instalar")[l]}

{steps(l)}

{UPG[l]}

{OWN[l]}

{(f"Everything else (renderer, effects, Reworked mode, requirements and measurements) is in the [notes of 2.0.0]({REPO}/releases/tag/v2.0.0). Limits and credits are in the [README]({REPO}#readme).", f"Todo o resto (renderizador, efeitos, modo Reworked, requisitos e medições) está nas [notas da 2.0.0]({REPO}/releases/tag/v2.0.0). Limites e créditos estão no [README]({REPO}/blob/main/README.pt-BR.md).", f"Todo lo demás (renderizador, efectos, modo Reworked, requisitos y mediciones) está en las [notas de la 2.0.0]({REPO}/releases/tag/v2.0.0). Límites y créditos están en el [README]({REPO}/blob/main/README.es.md).")[l]}'''
    return f'''# HydroThunderPORT {V} REWORKED

![HydroThunderPORT {V}]({raw}main-menu.jpg)

## Download

| Windows | Linux |
| --- | --- |
| [`{WIN}`]({REPO}/releases/download/v{V}/{WIN}) | [`{LIN}`]({REPO}/releases/download/v{V}/{LIN}) |
| [VirusTotal]({VT}{pkg["packages"][WIN]["sha256"]}) | [VirusTotal]({VT}{pkg["packages"][LIN]["sha256"]}) |

{virustotal()}

## Release notes · Notas da versão · Notas de la versión

Click your language to open · Clique no idioma para abrir · Haz clic en tu idioma para abrir

''' + '\n\n'.join(f'<details>\n<summary><h3>{NAME[l]}</h3></summary>\n\n{part(l)}\n\n</details>' for l in range(3)) + f'''

Boats and mods · Barcos e mods · Lanchas y mods: [{MODS.split("//")[1].rstrip("/")}]({MODS})

## SHA-256

```text
{sums}
```
'''

# A changed file has another address: a browser never shows the page with the style it had kept.
SEEN = {f: hashlib.sha256((out / 'assets' / f).read_bytes().replace(b'\r\n', b'\n')).hexdigest()[:8] for f in ('site.css', 'site.js')}
md = lambda s: re.sub(r'\[([^]]+)\]\(([^)]+)\)', r'<a href="\2">\1</a>', re.sub(r'`([^`]+)`', r'<code>\1</code>', s))
def rich(t): return md(re.sub(r'`(.+?)`', r'<code>\1</code>', re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', t)))
def site(l):
    up = '' if l == 0 else '../'; A = up + 'assets/'; I = up + IMG; e = html.escape
    nav = ''.join(f'<a href="#{k}">{("What’s new", "Novidades", "Novedades")[l] if k == "new" else T[k][l]}</a>' for k in ('look', 'boats', 'new', 'perf', 'start', 'credits'))
    langs = ''.join(f'<a href="{up + FOLDER[k] or "./"}" hreflang="{LANG[k]}" lang="{LANG[k]}"{" aria-current=page" if k == l else ""}>{LANG[k][:2].upper()}</a>' for k in range(3))
    alt = ''.join(f'<link rel="alternate" hreflang="{LANG[k]}" href="{SITE}{FOLDER[k]}">' for k in range(3)) + f'<link rel="alternate" hreflang="x-default" href="{SITE}">'
    pic = lambda n, c='': f'<figure{c}><img src="{I}{n}.jpg" width="1600" height="{1000 if n.startswith("launcher") else {"ultrawide": 674, "superwide": 449}.get(n, 900)}" loading="lazy" alt="{dict(SHOTS)[n][l]}"><figcaption>{dict(SHOTS)[n][l]}</figcaption></figure>'
    dl = ('Download for', 'Baixar para', 'Descargar para')[l]
    title = ('Hydro Thunder Hurricane on PC', 'Hydro Thunder Hurricane no PC', 'Hydro Thunder Hurricane en PC')[l]
    return f'''<!doctype html>
<html lang="{LANG[l]}">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="google-site-verification" content="D5-ePWcz3QdCoNH3leFyx7PPYgbJDDStfl1tdADNlRs">
<title>HydroThunderPORT: {title} (Windows, Linux)</title>
<meta name="description" content="{e(LEDE[l][:155].rsplit(' ', 1)[0])}…">
<meta name="theme-color" content="#06263b"><link rel="canonical" href="{SITE}{FOLDER[l]}">{alt}
<meta property="og:type" content="website"><meta property="og:url" content="{SITE}{FOLDER[l]}"><meta property="og:title" content="HydroThunderPORT: {title}"><meta property="og:description" content="{e(LEDE[l])}"><meta property="og:image" content="{SITE}{IMG}race-on.jpg"><meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="{A}mark.svg" type="image/svg+xml"><link rel="preload" href="{A}fonts/anybody.woff2" as="font" type="font/woff2" crossorigin><link rel="stylesheet" href="{A}site.css?{SEEN["site.css"]}">
</head>
<body>
<a class="skip" href="#look">{("Skip to content", "Ir para o conteúdo", "Ir al contenido")[l]}</a>
<header><a class="mark" href="#top" translate="no"><img src="{A}mark.svg" width="40" height="26" alt=""><span>HYDROTHUNDER<b>PORT</b></span></a><nav aria-label="{("Sections", "Seções", "Secciones")[l]}">{nav}</nav><div class="lang">{langs}</div></header>
<main>
<section id="top"><img class="bg" src="{I}hero.jpg" width="1920" height="1080" alt="" fetchpriority="high"><div class="in">
<h1>{title}</h1><p class="lede">{LEDE[l]}</p>
<div class="row"><a class="cta" data-os="windows" href="{REPO}/releases/latest">{dl} Windows</a><a class="cta" data-os="linux" href="{REPO}/releases/latest">{dl} Linux</a><a class="line" href="{REPO}">GitHub</a></div>
<p class="own">{V} · {OWN[l]}</p></div></section>
<section id="look"><div class="in"><h2>{T["look"][l]}</h2><p class="sub">{SLIDE[l]}</p>
<div class="cmp" style="--x:50%"><img src="{I}race-off.jpg" width="1600" height="900" alt="{OFFON[0][l]}"><img class="on" src="{I}race-on.jpg" width="1600" height="900" alt="{OFFON[1][l]}"><span class="a">{OFFON[0][l]}</span><span class="b">{OFFON[1][l]}</span><input type="range" min="0" max="100" value="50" aria-label="{SLIDE[l]}"></div>
<div class="two"><ul>{"".join(f"<li>{i[l]}</li>" for i in NEW[0][1])}</ul><ul>{"".join(f"<li>{i[l]}</li>" for i in NEW[1][1])}</ul></div>
<div class="shots">{pic("stadium")}{pic("paris")}{pic("area51")}{pic("lake-powell")}</div></div></section>
<section id="boats" class="light"><div class="in"><h2>{T["boats"][l]}</h2><p class="sub">{BOATS[l]}</p>
<ul class="fleet">{"".join(f'<li><a href="{MODS}#comunidade"><img src="{I}boats/{f}.jpg" width="640" height="360" loading="lazy" alt=""><b translate="no">{n}</b></a></li>' for f, n in FLEET)}</ul>
<a class="cta" href="{MODS}">{("Open the mods site", "Abrir o site de mods", "Abrir el sitio de mods")[l]}</a></div></section>
<section id="now"><div class="in"><h2>{FIX[0][l]}</h2><ul>{"".join(f"<li>{rich(x[l])}</li>" for x in FIX[1])}</ul><h2>{NOW[0][l]}</h2><div class="two"><ul>{"".join(f"<li>{rich(x[l])}</li>" for x in NOW[1])}</ul><div><h3>{ONLINE[0][l]}</h3><p>{ONLINE[1][l]}</p></div></div></div></section>
<section id="new"><div class="in"><h2>{T["new"][l]}</h2><div class="cols">{"".join(f"<div><h3>{t[l]}</h3><ul>{''.join(f'<li>{i[l]}</li>' for i in items)}</ul></div>" for t, items in NEW[2:])}</div>
<div class="shots three">{pic("main-menu")}{pic("garage")}{pic("upgrades")}{pic("launcher-home")}{pic("launcher-mods")}{pic("launcher-save")}{pic("effects-menu")}</div>
<div class="wide">{pic("superwide")}{pic("ultrawide")}</div></div></section>
<section id="perf"><div class="in two"><div><h2>{T["perf"][l]}</h2><p>{PERF[l]}</p><p>{PGO[l]}</p></div><div class="chart">{chart(l)}</div></div></section>
<section id="start" class="light"><div class="in"><h2>{T["start"][l]}</h2><div class="two"><div><ol><li><b>Windows:</b> {START["win"][0][l]}<br><b>Linux:</b> {START["lin"][0][l]}</li>{"".join(f"<li>{s[l]}</li>" for s in START["both"])}</ol><p>{UPG[l]}</p><p><a href="{RECOMP}">RecompLauncher</a>: {RL[l]}</p></div>
<div><h3>{T["req"][l]}</h3><dl>{"".join(f"<dt>{a[l]}</dt><dd>{b[l]}</dd>" for a, b in REQ)}</dl><h3>{T["limits"][l]}</h3><ul>{"".join(f"<li>{x[l]}</li>" for x in LIMITS)}</ul></div></div></div></section>
<section id="credits"><div class="in"><h2>{T["credits"][l]}</h2><p class="sub">{md(CRED[l]).replace('"LIC"', f'"{REPO}/tree/main/licenses"')}</p><div class="cols">{"".join(f"<div><h3>{t[l]}</h3><ul>{''.join(f'<li>{md(credit(c, l))}</li>' for c in items)}</ul></div>" for t, items in CREDITS)}</div></div></section>
</main>
<footer><div class="in"><p>{LEGAL[l]}</p><p><a href="{REPO}/issues">{T["report"][l]}</a></p></div></footer>
<script src="{A}site.js?{SEEN["site.js"]}" defer></script>
</body></html>
'''

for l in range(3):
    write(README[l], readme(l)); write(FOLDER[l] + 'index.html', site(l)); write(IMG + f'ally{["", ".pt-BR", ".es"][l]}.svg', chart(l)); write(IMG + f'ally{["", ".pt-BR", ".es"][l]}.light.svg', chart(l, True))
write(f'docs/GITHUB-RELEASE-{V}.md', release())
print('ok')
