// "Novidades" (What's new) page of the launcher.
//
// EDIT HERE: this is the only place with the release notes shown in the launcher.
// - Each version is one NewsEntry in kNews (newest first).
// - Each line is {"português", "English", "español"}. Plain UTF-8; accents are fine
//   (Barlow has them). Avoid symbols outside Latin-1 (no emoji, no long dashes).
// - The first entry is shown highlighted (it is the version being released).
#pragma once
#include <cstddef>
#include <iterator>

namespace ht::news {

struct Text { const char* pt; const char* en; const char* es; };
struct Entry {
  Text title;        // e.g. "Próxima versão" or "1.1.0 BETA"
  Text date;         // free text, may be empty ("")
  const Text* items;
  std::size_t count;
};

// ---- 2.2.1 REWORKED ----
inline constexpr Text k221Items[] = {
  {"Abertura: se algo segurar ou bloquear o início, como um antivírus, cliques repetidos não se acumulam mais e o programa diz o que aconteceu.",
   "Opening: if something holds or blocks the start, such as an antivirus, repeated clicks no longer pile up and the program says what happened.",
   "Inicio: si algo retiene o bloquea la apertura, como un antivirus, los clics repetidos ya no se acumulan y el programa dice qué pasó."},
  {"Barcos de mod: a fumaça dos escapamentos agora aparece na corrida quando o nitro sopra, como no Brutus V8.",
   "Mod boats: the smoke of the exhausts now shows in the race when the boost blows, as in Brutus V8.",
   "Lanchas de mod: el humo de los escapes ahora se ve en la carrera cuando sopla el nitro, como en Brutus V8."},
  {"Pistas da DLC: os sons do cenário voltam para quem importou a DLC por pacote. Não precisa importar de novo.",
   "DLC tracks: the sounds of the scenery are back for those who imported the DLC from a package. No need to import it again.",
   "Pistas del DLC: vuelven los sonidos del escenario para quien importó el DLC desde un paquete. No hace falta importarlo de nuevo."},
  {"Monitor ultrawide: a tela cheia exclusiva não abre mais em 16:9 com faixas pretas.",
   "Ultrawide monitors: exclusive full screen no longer opens in 16:9 with black bars.",
   "Monitores ultrawide: la pantalla completa exclusiva ya no se abre en 16:9 con franjas negras."},
  {"RecompLauncher: a escolha entre Reworked e Original fica no topo das opções.",
   "RecompLauncher: the choice between Reworked and Original is at the top of the options.",
   "RecompLauncher: la elección entre Reworked y Original está arriba de las opciones."},
};

// ---- 2.2.0 REWORKED ----
inline constexpr Text k220Items[] = {
  {"Equilíbrio dos barcos: no Profissional, no Especialista e na Insana, os barcos mais fracos, originais e de mod, recebem velocidade e aceleração para disputar de verdade. No Novato nada muda. Vale no Original e no Reworked.",
   "Boat balance: on Pro, Expert and Insane, the weaker boats, original and mods, get speed and acceleration to really compete. Nothing changes on Novice. In Original and in Reworked.",
   "Equilibrio de las lanchas: en Profesional, Experto y Demencial, las lanchas más débiles, originales y de mod, reciben velocidad y aceleración para competir de verdad. En Novato nada cambia. En Original y en Reworked."},
  {"Na escolha do barco, as barras mostram em laranja o que a dificuldade acrescentou. O que você comprou na garagem continua em verde e soma por cima.",
   "When you pick the boat, the bars show in orange what the difficulty added. What you bought in the garage stays green and adds on top.",
   "Al elegir la lancha, las barras muestran en naranja lo que añadió la dificultad. Lo que compraste en el garaje sigue en verde y se suma encima."},
  {"Mods dentro do jogo: a lista agora rola para baixo, com dez barcos por vez e as barras de cada um.",
   "Mods in the game: the list now goes down, ten boats at a time, with the bars of each one.",
   "Mods dentro del juego: la lista ahora baja, con diez lanchas a la vez y las barras de cada una."},
  {"Os barcos mais baixados aparecem primeiro, no launcher e no jogo, com o número de downloads.",
   "The most downloaded boats come first, in the launcher and in the game, with the number of downloads.",
   "Las lanchas más descargadas aparecen primero, en el launcher y en el juego, con el número de descargas."},
  {"Launcher nos 13 idiomas do jogo, pelo idioma do sistema. Ainda dá para trocar na mão, e os menus do jogo não misturam mais inglês.",
   "Launcher in the 13 languages of the game, by the language of the system. It can still be changed by hand, and the menus of the game no longer mix English.",
   "Launcher en los 13 idiomas del juego, según el idioma del sistema. Aún se puede cambiar a mano, y los menús del juego ya no mezclan inglés."},
  {"Botão Pedidos de barcos na aba Mods do jogo: abre os pedidos do site.",
   "Boat requests button in the Mods tab of the game: it opens the requests of the site.",
   "Botón Pedidos de lanchas en la pestaña Mods del juego: abre los pedidos del sitio."},
  {"Até 100 barcos instalados ao mesmo tempo, e o jogo usa bem menos memória com muitos deles. Também não fecha mais no começo com muitos barcos.",
   "Up to 100 boats installed at once, and the game uses much less memory with many of them. It also no longer closes at the start with many boats.",
   "Hasta 100 lanchas instaladas a la vez, y el juego usa mucha menos memoria con muchas. Tampoco se cierra ya al empezar con muchas lanchas."},
  {"Desafio do dia no Reworked: um por dia, 365 diferentes, com prêmio em créditos ou pontos de melhoria. Sete formam uma rodada, cada um mais difícil que o anterior. Dá para desligar em Jogo e trapaças.",
   "Daily challenge in Reworked: one each day, 365 different ones, with credits or upgrade points. Seven make a round, each harder than the last. It can be turned off in Game and cheats.",
   "Reto del día en Reworked: uno por día, 365 diferentes, con créditos o puntos de mejora. Siete forman una ronda, cada uno más difícil que el anterior. Se puede apagar en Juego y trucos."},
  {"Avalie os barcos do site sem conta, no launcher e agora também dentro do jogo.",
   "Rate the boats of the site without an account, in the launcher and now also inside the game.",
   "Valora las lanchas del sitio sin cuenta, en el launcher y ahora también dentro del juego."},
  {"Um sinal dourado no botão Reworked avisa quando o site tem um barco novo, até você ir ver. Dá para desligar.",
   "A gold mark on the Reworked button tells when the site has a new boat, until you see it. It can be turned off.",
   "Una señal dorada en el botón Reworked avisa cuando el sitio tiene una lancha nueva, hasta que la veas. Se puede apagar."},
};

// ---- 2.1.0 REWORKED ----
inline constexpr Text k210Items[] = {
  {"Corrida em rede local no modo Original: em Multijogador, procure, crie ou entre numa partida pelo endereço, com código de sala se quiser. Trabalho de Xarishark.",
   "Races over the local network in Original: in Multiplayer, search for a match, create one or join by address, with a lobby code if you want. Work by Xarishark.",
   "Carreras en red local en el modo Original: en Multijugador, busca una partida, créala o entra por dirección, con código de sala si quieres. Trabajo de Xarishark."},
  {"As cinco skins que pediam Ouro numa corrida da Xbox LIVE agora abrem com Ouro sozinho ou em tela dividida, na mesma pista e com o mesmo barco: Cutthroat, Razorback, Rad Hazard, Whiplash e Psyclone.",
   "The five skins that asked for Gold in an Xbox LIVE race now open with Gold alone or in split screen, on the same track and with the same boat: Cutthroat, Razorback, Rad Hazard, Whiplash and Psyclone.",
   "Las cinco skins que pedían Oro en una carrera de Xbox LIVE ahora se abren con Oro en solitario o en pantalla dividida, en la misma pista y con la misma lancha: Cutthroat, Razorback, Rad Hazard, Whiplash y Psyclone."},
  {"Linux com Wayland: proteção contra a imagem parada em tela cheia. O jogo refaz a saída de vídeo em vez de esperar para sempre.",
   "Linux with Wayland: protection against a frozen picture in full screen. The game makes its video output again instead of waiting forever.",
   "Linux con Wayland: protección contra la imagen detenida en pantalla completa. El juego rehace la salida de vídeo en vez de esperar para siempre."},
  {"RecompLauncher: as texturas HD podem ser baixadas na instalação, e mods, texturas e cópias dos saves ficam na pasta do jogo que ele usa. Trabalho de Xarishark.",
   "RecompLauncher: the HD textures can be downloaded during setup, and mods, textures and save copies stay in the library it uses. Work by Xarishark.",
   "RecompLauncher: las texturas HD se pueden descargar en la instalación, y mods, texturas y copias de las partidas quedan en la carpeta del juego que usa. Trabajo de Xarishark."},
  {"RecompLauncher: os idiomas russo, polonês, turco e chinês simplificado aparecem na lista, e o idioma escolhido antes da primeira abertura é mantido.",
   "RecompLauncher: Russian, Polish, Turkish and simplified Chinese are in the list, and a language picked before the first start is kept.",
   "RecompLauncher: ruso, polaco, turco y chino simplificado aparecen en la lista, y se mantiene el idioma elegido antes del primer inicio."},
};

// ---- 2.0.0 REWORKED ----
inline constexpr Text k200Items[] = {
  {"Modo Reworked, com save separado. O Original continua igual, com o save de sempre.",
   "Reworked mode, with its own save. Original stays the same, with the save you had.",
   "Modo Reworked, con partida propia. El Original sigue igual, con la partida de siempre."},
  {"Escolha qualquer barco em qualquer dificuldade. O nível muda os adversários, não o seu barco. Vale também no Original.",
   "Pick any boat at any difficulty. The level changes the opponents, not your boat. Original has it too.",
   "Elige cualquier barco en cualquier dificultad. El nivel cambia a los rivales, no tu barco. También en el Original."},
  {"Os créditos agora são gastos: pistas, barcos, campeonatos e melhorias, com prêmios e preços refeitos.",
   "Credits are now spent: tracks, boats, championships and upgrades, with new prizes and prices.",
   "Los créditos ahora se gastan: pistas, barcos, campeonatos y mejoras, con premios y precios nuevos."},
  {"No Reworked, cada conquista dá um prêmio: créditos e, nas mais difíceis, pontos de melhoria. Dá para desligar na aba Conquistas. A que pedia vitórias online agora vale em tela dividida.",
   "In Reworked each achievement gives a prize: credits and, for the hardest, upgrade points. Turn it off in the Achievements tab. The one that asked for online wins now counts split screen.",
   "En Reworked cada logro da un premio: créditos y, en los más difíciles, puntos de mejora. Se desactiva en la pestaña Logros. El que pedía victorias en línea ahora cuenta la pantalla dividida."},
  {"Garagem: melhorias, cores, adesivos, letras, bandeiras, nome do barco e estatísticas.",
   "Garage: upgrades, colours, stickers, letters, flags, boat name and statistics.",
   "Garaje: mejoras, colores, pegatinas, letras, banderas, nombre del barco y estadísticas."},
  {"Barcos de mod na aba Mods: baixe do site ou instale um ZIP com modelo GLB.",
   "Mod boats in the Mods tab: download from the site or install a ZIP with a GLB model.",
   "Barcos de mod en la pestaña Mods: descarga del sitio o instala un ZIP con modelo GLB."},
  {"Um barco de mod pode trazer até 8 skins no mesmo arquivo. Troque na linha Skin, ao escolher o barco. O autor decide se elas são grátis ou custam créditos.",
   "A mod boat can bring up to 8 skins in the same file. Change it in the Skin row when you pick the boat. The author decides if they are free or cost credits.",
   "Un barco de mod puede traer hasta 8 skins en el mismo archivo. Cámbiala en la línea Skin al elegir el barco. El autor decide si son gratis o cuestan créditos."},
  {"Telas 16:10, 21:9 e 32:9 sem esticar a imagem, e distância de visão ajustável em Vídeo.",
   "16:10, 21:9 and 32:9 screens without stretching the picture, and an adjustable draw distance in Video.",
   "Pantallas 16:10, 21:9 y 32:9 sin estirar la imagen, y distancia de visión ajustable en Vídeo."},
  {"Barcos da comunidade aparecem no launcher assim que são publicados. Dê de 1 a 5 estrelas sem sair dele; os mais bem avaliados ficam no topo.",
   "Boats of the community show up in the launcher as soon as they are published. Give 1 to 5 stars without leaving it; the best rated are at the top.",
   "Los barcos de la comunidad aparecen en el launcher en cuanto se publican. Da de 1 a 5 estrellas sin salir de él; los mejor valorados quedan arriba."},
  {"Os modelos dos barcos também podem usar texturas JPEG.",
   "Boat models can use JPEG textures too.",
   "Los modelos de los barcos también pueden usar texturas JPEG."},
  {"Dificuldade Insana, no Reworked: os rivais do Especialista, e o seu barco explode ao tocar nas paredes.",
   "Insane difficulty, in Reworked: the opponents of Expert, and your boat blows up when it touches a wall.",
   "Dificultad Demencial, en Reworked: los rivales de Experto, y tu barco explota al tocar las paredes."},
  {"Dê um nome aos 4 jogadores sem sair do jogo: Reworked, Jogo e trapaças.",
   "Name the 4 players without leaving the game: Reworked, Game and cheats.",
   "Pon nombre a los 4 jugadores sin salir del juego: Reworked, Juego y trucos."},
  {"Launcher com visual novo, que funciona também só com o controle ou com o dedo na tela.",
   "New look for the launcher, which also works with just the controller or a touch screen.",
   "Launcher con aspecto nuevo, que también funciona solo con el mando o con la pantalla táctil."},
  {"Texturas HD v2: 511 revisadas, entre elas o deck, as placas e os números. Baixe pelo launcher.",
   "HD textures v2: 511 revised, among them the deck, the signs and the numbers. Download them in the launcher.",
   "Texturas HD v2: 511 revisadas, entre ellas la cubierta, los carteles y los números. Descárgalas en el launcher."},
  {"Analisador de desempenho em Diagnóstico: mede as corridas e gera uma página com gráficos, quedas, a causa provável e comparação entre sessões. Vem desligado.",
   "Performance analyzer in Diagnostics: measures the races and makes a page with charts, drops, the likely cause and a comparison between sessions. It starts off.",
   "Analizador de rendimiento en Diagnóstico: mide las carreras y crea una página con gráficos, caídas, la causa probable y comparación entre sesiones. Viene apagado."},
  {"Efeitos gráficos opcionais, no Original e no Reworked: sombras suaves, oclusão, água, cáusticas, névoa, raios de sol, Bloom e mais. Todos vêm desligados, com perfis prontos, custo na tela e perfil por pista.",
   "Optional graphics effects, in Original and in Reworked: soft shadows, occlusion, water, caustics, fog, sun shafts, Bloom and more. All start off, with ready presets, their cost on screen and a preset per track.",
   "Efectos gráficos opcionales, en el Original y en el Reworked: sombras suaves, oclusión, agua, cáusticas, niebla, rayos de sol, Bloom y más. Todos vienen apagados, con perfiles listos, su coste en pantalla y perfil por pista."},
  {"Na água alta, montanhas, prédios e barcos aparecem refletidos, e à noite as lâmpadas deixam trilhas. O reflexo fica preso à superfície, também nos saltos.",
   "With high water, mountains, buildings and boats show on it, and lamps leave streaks at night. The reflection stays on the surface, in the jumps too.",
   "Con el agua alta se reflejan montañas, edificios y lanchas, y de noche las lámparas dejan estelas. El reflejo queda en la superficie, también en los saltos."},
  {"Barcos de mods podem ter uma animação enquanto há nitro no tanque (Turbo_Loop), mais rápida ao soprar.",
   "Mod boats can have an animation while there is nitro in the tank (Turbo_Loop), faster while boosting.",
   "Las lanchas de mods pueden tener una animación mientras hay nitro en el tanque (Turbo_Loop), más rápida al soplar."},
  {"5 pontos grátis de melhoria por save, para gastar em qualquer barco. O que você já melhorou continua.",
   "5 free upgrade points per save, for any boat. What you already improved stays.",
   "5 puntos de mejora gratis por partida, para cualquier lancha. Lo que ya mejoraste se queda."},
  {"Modo fotografia na pausa, com câmera livre e fotos de até 8K.",
   "Photo mode in the pause menu, with a free camera and pictures up to 8K.",
   "Modo fotografía en la pausa, con cámara libre y fotos de hasta 8K."},
  {"Compartilhe pinturas em ZIP e edite o save do Reworked pelo launcher, com cópia antes de cada mudança.",
   "Share paints as ZIP files and edit the Reworked save in the launcher, with a copy before each change.",
   "Comparte pinturas en ZIP y edita la partida del Reworked en el launcher, con copia antes de cada cambio."},
  {"Bem menos memória: os shaders são preparados uma vez e soltos em seguida.",
   "Much less memory: shaders are prepared once and then let go.",
   "Mucha menos memoria: los shaders se preparan una vez y luego se liberan."},
  {"Menos trabalho para a placa de vídeo nas sombras, com a mesma imagem.",
   "Less work for the graphics card in the shadows, with the same image.",
   "Menos trabajo para la tarjeta gráfica en las sombras, con la misma imagen."},
  {"Renderizador novo (Vulkan Native): imagem na resolução da tela, MSAA, SMAA, FXAA, AMD FSR 3.1, NVIDIA DLSS (Windows, placas RTX), Intel XeSS (Windows), sombras ajustáveis e menos trabalho para a placa de vídeo.",
   "New renderer (Vulkan Native): image at your screen's resolution, MSAA, SMAA, FXAA, AMD FSR 3.1, NVIDIA DLSS (Windows, RTX cards), Intel XeSS (Windows), adjustable shadows and less work for the graphics card.",
   "Renderizador nuevo (Vulkan Native): imagen a la resolución de la pantalla, MSAA, SMAA, FXAA, AMD FSR 3.1, NVIDIA DLSS (Windows, tarjetas RTX), Intel XeSS (Windows), sombras ajustables y menos trabajo para la tarjeta gráfica."},
  {"Launcher novo, com a primeira instalação guiada, conquistas e gravação automática das opções.",
   "New launcher, with a guided first installation, achievements and options saved automatically.",
   "Launcher nuevo, con primera instalación guiada, logros y opciones guardadas automáticamente."},
  {"Opções dentro do jogo, no botão Reworked do menu e da pausa, nos dois modos: imagem, som, controles e trapaças com o visual do próprio jogo.",
   "Options inside the game, in the Reworked button of the menu and of the pause, in both modes: image, sound, controls and cheats with the look of the game itself.",
   "Opciones dentro del juego, en el botón Reworked del menú y de la pausa, en los dos modos: imagen, sonido, controles y trucos con el aspecto del propio juego."},
  {"Som e idiomas, nas opções do jogo: o idioma do jogo inteiro troca na hora, até na pausa da corrida. Na primeira vez, o jogo abre no idioma do seu sistema.",
   "Sound and languages, in the options of the game: the language of the whole game changes at once, even in the pause of a race. The first time, the game opens in the language of your system.",
   "Sonido e idiomas, en las opciones del juego: el idioma de todo el juego cambia al momento, incluso en la pausa de la carrera. La primera vez, el juego se abre en el idioma de tu sistema."},
  {"Quatro idiomas novos nos textos do jogo: russo, polonês, turco e chinês simplificado. As vozes continuam nos idiomas que o jogo já tinha.",
   "Four new languages in the text of the game: Russian, Polish, Turkish and Simplified Chinese. Voices stay in the languages the game already had.",
   "Cuatro idiomas nuevos en los textos del juego: ruso, polaco, turco y chino simplificado. Las voces siguen en los idiomas que el juego ya tenía."},
  {"O jogo instala e abre em pastas com nomes em russo, chinês ou com acentos.",
   "The game installs and opens in folders with Russian, Chinese or accented names.",
   "El juego se instala y se abre en carpetas con nombres en ruso, chino o con acentos."},
  {"Corrigidos: as fitas de vento que começavam com um corte seco, a listra azul da lata de boost cortada pela câmera, a nave da Área 51 que não terminava a descida e as texturas HD que apareciam atrasadas.",
   "Fixed: the wind trails that started with a dry cut, the blue line of a boost can cut by the camera, the ship of Area 51 that did not finish its landing and the HD textures that showed up late.",
   "Corregido: las estelas de viento que empezaban con un corte seco, la línea azul de la lata de turbo cortada por la cámara, la nave del Área 51 que no terminaba su descenso y las texturas HD que aparecían tarde."},
  {"Ícones dos botões do seu controle (Xbox, PlayStation, Nintendo) ou do teclado, no launcher e no jogo.",
   "Button icons for your controller (Xbox, PlayStation, Nintendo) or keyboard, in the launcher and in the game.",
   "Iconos de los botones de tu mando (Xbox, PlayStation, Nintendo) o del teclado, en el launcher y en el juego."},
  {"Cópias automáticas do save, com restauração pelo launcher.",
   "Automatic save backups, restored from the launcher.",
   "Copias automáticas de la partida, con restauración desde el launcher."},
  {"Texturas em HD opcionais, baixadas pelo próprio launcher em Gráficos.",
   "Optional HD textures, downloaded by the launcher itself in Graphics.",
   "Texturas en HD opcionales, descargadas por el propio launcher en Gráficos."},
  {"Geração de quadros dentro do jogo (AMD FSR 3.1 ou NVIDIA DLSS em placas RTX 40+ no Windows), no lugar do Lossless Scaling. A tela precisa ter o dobro do limite de quadros: 60 FPS pedem 120 Hz.",
   "Frame generation inside the game (AMD FSR 3.1 or NVIDIA DLSS on RTX 40+ cards on Windows), instead of Lossless Scaling. The display must run at twice the FPS limit: 60 FPS need 120 Hz.",
   "Generación de cuadros dentro del juego (AMD FSR 3.1 o NVIDIA DLSS en tarjetas RTX 40+ en Windows), en lugar de Lossless Scaling. La pantalla debe tener el doble del límite de cuadros: 60 FPS piden 120 Hz."},
  {"Trapaças no launcher: nitro sempre cheio e todas as pinturas dos barcos.",
   "Cheats in the launcher: boost always full and every boat paint.",
   "Trucos en el launcher: nitro siempre lleno y todas las pinturas de los barcos."},
  {"No Linux, o jogo fecha direito quando é encerrado pela Steam.",
   "On Linux, the game closes cleanly when Steam ends it.",
   "En Linux, el juego se cierra bien cuando Steam lo termina."},
};

// ---- FINAL BUILD ----
inline constexpr Text kFinalItems[] = {
  {"Versão final do projeto. Obrigado a todos pelo carinho e pelo apoio!",
   "The project's final release. Thank you all for the love and support!",
   "Versión final del proyecto. ¡Gracias a todos por el cariño y el apoyo!"},
  {"Pré-compilação dos shaders de todas as 11 pistas para a sua placa de vídeo, antes do menu, com barra de progresso: as corridas não engasgam mais compilando shaders.",
   "Shaders of all 11 tracks are pre-compiled for your graphics card before the menu, with a progress bar: races no longer hitch while compiling shaders.",
   "Precompilación de los shaders de las 11 pistas para tu tarjeta gráfica antes del menú, con barra de progreso: las carreras ya no dan tirones compilando shaders."},
  {"Opção para gravar ou não os registros (logs), em Saves e registros.",
   "Option to write log files or not, in Saves and logs.",
   "Opción para guardar o no los registros (logs), en Partidas y registros."},
};

// ---- 1.2.0 BETA ----
inline constexpr Text kNextItems[] = {
  {"Novo launcher: menu lateral com ícones, textos que se ajustam ao tamanho da janela (pequena, tela cheia, Steam Deck e ROG Ally) e esta página de novidades.",
   "New launcher: side menu with icons, text that adapts to the window size (small window, fullscreen, Steam Deck and ROG Ally) and this What's new page.",
   "Nuevo launcher: menú lateral con iconos, textos que se ajustan al tamaño de la ventana (pequeña, pantalla completa, Steam Deck y ROG Ally) y esta página de novedades."},
  {"Corrigido o texto \"Capturing Vulkan / F12\" que ficava preso no canto da tela no Steam Deck / SteamOS.",
   "Fixed the \"Capturing Vulkan / F12\" text stuck in the corner of the screen on Steam Deck / SteamOS.",
   "Corregido el texto \"Capturing Vulkan / F12\" que quedaba fijo en la esquina de la pantalla en Steam Deck / SteamOS."},
  {"Menos uso de CPU no Linux: a thread de áudio gastava 77% de um núcleo girando à toa enquanto esperava; agora dorme de verdade (sobra energia para o jogo em portáteis de 20 W).",
   "Lower CPU use on Linux: the audio thread used 77% of a core spinning while it waited; it now really sleeps (more power left for the game on 20 W handhelds).",
   "Menos uso de CPU en Linux: el hilo de audio gastaba el 77% de un núcleo girando mientras esperaba; ahora duerme de verdad (queda más energía para el juego en portátiles de 20 W)."},
  {"Menos trabalho do driver por desenho: cerca de 96% das texturas de cada desenho deixam de ser reenviadas ao driver (era o que mais pesava nas pistas pesadas, como a Área 51, no ROG Ally).",
   "Less driver work per draw: about 96% of each draw's texture bindings are no longer re-sent to the driver (the biggest cost on heavy tracks like Area 51 on the ROG Ally).",
   "Menos trabajo del driver por dibujo: cerca del 96% de las texturas de cada dibujo dejan de reenviarse al driver (lo que más pesaba en pistas pesadas como Área 51 en la ROG Ally)."},
};

// ---- 1.1.0 BETA ----
inline constexpr Text k110Items[] = {
  {"Editor de save na aba Saves: nomes dos jogadores 1 a 4 e créditos (com cópia de segurança antes de salvar).",
   "Save editor in the Saves tab: names of players 1 to 4 and credits (with a backup before saving).",
   "Editor de partida en la pestaña Partidas: nombres de los jugadores 1 a 4 y créditos (con copia de seguridad antes de guardar)."},
  {"Perfis para os jogadores 3 e 4 na tela dividida.",
   "Profiles for players 3 and 4 in split screen.",
   "Perfiles para los jugadores 3 y 4 en pantalla dividida."},
  {"Filtro anisotrópico escolhível (do jogo, 2x a 16x); padrão 16x, sem custo medido.",
   "Selectable anisotropic filtering (game default, 2x to 16x); 16x by default, no measured cost.",
   "Filtro anisotrópico seleccionable (del juego, 2x a 16x); 16x por defecto, sin costo medido."},
};

// ---- 1.0.0 BETA ----
inline constexpr Text k100Items[] = {
  {"Launcher novo com abas, arte da Steam e seletor de idioma.",
   "New launcher with tabs, Steam art and language selector.",
   "Launcher nuevo con pestañas, arte de Steam y selector de idioma."},
  {"Pasta de dados (user_data) escolhível e importação de saves do Xenia.",
   "Selectable data folder (user_data) and save import from Xenia.",
   "Carpeta de datos (user_data) seleccionable e importación de partidas de Xenia."},
  {"Versão PGO: código do jogo otimizado pelo perfil de uso (até 9% mais FPS no PC de teste).",
   "PGO build: game code optimized from a usage profile (up to 9% more FPS on the test PC).",
   "Versión PGO: código del juego optimizado por perfil de uso (hasta 9% más FPS en el PC de prueba)."},
};

inline constexpr Entry kNews[] = {
  {{"2.2.1 REWORKED", "2.2.1 REWORKED", "2.2.1 REWORKED"}, {"", "", ""}, k221Items, std::size(k221Items)},
  {{"2.2.0 REWORKED", "2.2.0 REWORKED", "2.2.0 REWORKED"}, {"", "", ""}, k220Items, std::size(k220Items)},
  {{"2.1.0 REWORKED", "2.1.0 REWORKED", "2.1.0 REWORKED"}, {"", "", ""}, k210Items, std::size(k210Items)},
  {{"2.0.0 REWORKED", "2.0.0 REWORKED", "2.0.0 REWORKED"}, {"", "", ""}, k200Items, std::size(k200Items)},
  {{"FINAL BUILD", "FINAL BUILD", "FINAL BUILD"}, {"12/11/2026", "2026-11-12", "12/11/2026"},
   kFinalItems, std::size(kFinalItems)},
  {{"1.2.0 BETA", "1.2.0 BETA", "1.2.0 BETA"}, {"11/11/2026", "2026-11-11", "11/11/2026"},
   kNextItems, std::size(kNextItems)},
  {{"1.1.0 BETA", "1.1.0 BETA", "1.1.0 BETA"}, {"05/11/2026", "2026-11-05", "05/11/2026"},
   k110Items, std::size(k110Items)},
  {{"1.0.0 BETA", "1.0.0 BETA", "1.0.0 BETA"}, {"04/11/2026", "2026-11-04", "04/11/2026"},
   k100Items, std::size(k100Items)},
};

}  // namespace ht::news
