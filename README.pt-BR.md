# HydroThunderPORT: Hydro Thunder Hurricane no PC, Windows e Linux

[English](README.md) · **Português (Brasil)** · [Español](README.es.md)

Hydro Thunder Hurricane rodando como código nativo no Windows e no Linux, com um renderizador Vulkan feito para ele. Jogue o original como sempre foi ou o novo modo Reworked, com garagem, melhorias e barcos feitos por jogadores.

[**Baixar**](https://github.com/monscriser/HydroThunderPORT/releases/latest) · [Site](https://monscriser.github.io/HydroThunderPORT/pt-br/) · [Barcos e mods](https://hydrothunderport.pages.dev/) · [Relatar um problema](https://github.com/monscriser/HydroThunderPORT/issues)

[![Get it on RecompLauncher](https://img.shields.io/badge/RecompLauncher-HydroThunderPORT-ffc91f?labelColor=06263b)](https://recomplauncher.com/game/hydrothunderport)

<p align="center">
  <img src="docs/img/2.0/race-on.jpg" width="100%" alt="Efeitos ligados">
</p>

> O jogo não vem junto. Você precisa da sua própria cópia, da atualização 0.0.2.1 e, se tiver, da DLC.

## Corrigido na 2.2.1

- **Abertura**: se algo segurar ou bloquear o início, como um antivírus, cliques repetidos não se acumulam mais e o programa diz o que aconteceu.
- **Barcos de mod**: a fumaça dos escapamentos agora aparece na corrida quando o nitro sopra, como no Brutus V8.
- **Pistas da DLC**: os sons do cenário voltam para quem importou a DLC por pacote. Não precisa importar de novo. Obrigado a [Koufu765](https://github.com/Koufu765) pelo relato e pelo registro.
- **Monitores ultrawide**: a tela cheia exclusiva não abre mais em 16:9 com faixas pretas, e o tutorial ocupa a tela inteira. Obrigado a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) pelo relato.
- **RecompLauncher**: a escolha entre Reworked e Original fica no topo das opções.

## Novo na 2.2.0

- **Equilíbrio dos barcos**: no Profissional, no Especialista e na Insana, os barcos mais fracos, originais e de mod, recebem velocidade e aceleração para disputar. O Novato não muda. Vale no Original e no Reworked. Obrigado a [avidichard](https://github.com/avidichard) pela ideia.
- **Desafio do dia** no Reworked: são 365, pagos em créditos ou pontos de melhoria. Para desligar: Reworked > Jogo e trapaças > Avisos > Desafio do dia. O sinal dourado de barco novo também desliga ali, em Aviso de barco novo.
- **Mods**: lista que rola para baixo, mais baixados primeiro, com as barras de cada barco. Dê nota sem conta, no launcher e no jogo. Até 100 barcos instalados, com bem menos memória, e um sinal dourado quando há um novo.
- **13 idiomas** no launcher e no site de mods, escolhidos pelo seu sistema.

## O que mudou desde a FINAL BUILD

### Renderizador

- Renderizador Vulkan novo, que lê os comandos de desenho do próprio jogo no lugar do chip gráfico emulado do Xbox 360.
- A cena 3D é desenhada na resolução da sua tela, ou acima dela. MSAA 2x/4x, SMAA e FXAA.
- AMD FSR 3.1 nos dois sistemas, NVIDIA DLSS (placas RTX) e Intel XeSS no Windows. Geração de quadros com AMD FSR 3.1 ou NVIDIA DLSS (Windows, RTX 40+): o jogo roda na metade dos Hz da sua tela e a outra metade é gerada (experimental).
- Imagens em 16:10, 21:9 e 32:9 mostram mais da pista dos lados ou em cima, sem esticar nada.
- O que está escondido atrás das paredes não é desenhado, e desenhos iguais seguidos são juntados. A distância de visão tem três níveis.
- Texturas HD opcionais (511), baixadas e removidas pelo launcher. Ficam prontas antes da largada e saem da memória quando a pista muda.

### Efeitos gráficos

- Sombras suaves, oclusão de ambiente, água nova com reflexos, cáusticas, névoa, raios de sol, Bloom, tons, exposição e desfoque de movimento.
- Todos vêm desligados, e então a imagem é a original. Há seis perfis prontos, escolha por pista e o custo de cada efeito na tela.
- Valem nos dois modos e podem ser trocados durante a corrida.

### Modo Reworked

- Save próprio. O modo Original e o save dele continuam como estavam.
- Os créditos são gastos em pistas, barcos, campeonatos e melhorias, com prêmios e preços refeitos.
- Garagem: cinco melhorias por barco, cores, adesivos, letras, bandeiras, nome do barco e estatísticas. Todo save começa com 5 pontos grátis de melhoria.
- Cada conquista paga créditos, e as mais difíceis também dão pontos de melhoria. Dá para desligar.
- Dificuldade Insana: os rivais do Especialista, e o seu barco explode ao tocar nas paredes.
- Modo fotografia com câmera livre e fotos de até 8K.

### Nos dois modos

- Qualquer barco em qualquer dificuldade. O nível muda os rivais, não o seu barco.
- Barcos feitos por jogadores: ache por categoria ou nota, veja em 3D e instale sem sair do jogo, só com o controle. O launcher também faz isso.
- Um barco pode trazer até 8 skins, cada uma com peças, turbo e raridade próprios (comum, épica ou lendária).
- Opções dentro do jogo: quase todos os gráficos mudam na hora, até no meio da corrida. Os ícones dos botões seguem o seu controle (Xbox, PlayStation, Nintendo) ou o teclado.
- 13 idiomas, no texto do jogo inteiro: ele abre no idioma do seu sistema e troca na hora pelas opções, até durante a corrida. Russo, polonês, turco e chinês simplificado são novos. As vozes continuam nos idiomas que o jogo já tinha.
- As conquistas ficam no seu computador e aparecem no jogo e no launcher. A que pedia vitórias online agora vale com vitórias em tela dividida.
- Tela dividida para 2 a 4 jogadores no mesmo computador, nos dois modos.

### Launcher

- Visual novo, que funciona só com o controle. A primeira instalação é guiada.
- Cópias automáticas do save com restauração, editor de save e pinturas em ZIP para compartilhar.
- Analisador de desempenho: mede as suas corridas e gera uma página com gráficos, quedas e a causa provável. Vem desligado.
- No Linux, o jogo fecha direito quando a Steam o encerra. A integração com o Lossless Scaling saiu.

### Corrigido

- As fitas de vento ao lado do barco em queda não começam mais com um corte seco: surgem aos poucos.
- A lata de boost que passava rente à câmera era fatiada e deixava uma listra azul na tela por um instante. Sumiu.
- A nave da Área 51 termina a descida em vez de pular para o fim dela.
- As texturas HD não aparecem mais atrasadas no fim da corrida nem nas placas pequenas.
- A água não cobre mais parte do convés, e os reflexos surgem e somem aos poucos em vez de aparecer de repente.
- As sombras ficam paradas quando a câmera anda.
- As texturas não se perdem mais depois da primeira corrida com 4 jogadores, e sessões longas, de 11 pistas seguidas, mantêm a memória no lugar.
- Com os efeitos ligados, a primeira corrida de uma pista já tem todo o cenário desde o começo.
- Instalar e jogar funciona em pastas com nomes em russo, chinês ou com acentos.

## Fotos

| Efeitos desligados | Efeitos ligados |
| --- | --- |
| ![Efeitos desligados](docs/img/2.0/race-off.jpg) | ![Efeitos ligados](docs/img/2.0/race-on.jpg) |

<p align="center">
  <img src="docs/img/2.0/stadium.jpg" width="49%" alt="Taça Tsunami">
  <img src="docs/img/2.0/paris.jpg" width="49%" alt="Rio Sena">
</p>
<p align="center">
  <img src="docs/img/2.0/area51.jpg" width="49%" alt="Área 51">
  <img src="docs/img/2.0/lake-powell.jpg" width="49%" alt="Lago Powell">
</p>
<p align="center">
  <img src="docs/img/2.0/superwide.jpg" width="99%" alt="Imagem em 32:9">
</p>
<p align="center">
  <img src="docs/img/2.0/ultrawide.jpg" width="99%" alt="Imagem em 21:9">
</p>
<p align="center">
  <img src="docs/img/2.0/main-menu.jpg" width="32%" alt="Menu principal">
  <img src="docs/img/2.0/garage.jpg" width="32%" alt="Garagem">
  <img src="docs/img/2.0/upgrades.jpg" width="32%" alt="Melhorias">
</p>
<p align="center">
  <img src="docs/img/2.0/launcher-home.jpg" width="32%" alt="Launcher">
  <img src="docs/img/2.0/launcher-mods.jpg" width="32%" alt="Mods">
  <img src="docs/img/2.0/launcher-save.jpg" width="32%" alt="Editor de save">
</p>

## Barcos

Jogadores modelam barcos no Blender e publicam no site de mods, com até 8 skins cada. Eles aparecem na hora no jogo e no launcher, para você baixar, correr e dar de 1 a 5 estrelas. O site tem um guia e um kit para criar um barco com a ajuda de uma IA. [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)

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

## Desempenho

![Desempenho](docs/img/2.0/ally.pt-BR.svg)

Corridas reais num ROG Ally Z1 Extreme com CachyOS, limite de 120 FPS, com a distância de visão no máximo, texturas HD, SMAA e filtro 16x. Média das 11 pistas em 1080p: 113,6 FPS a 20 W com os efeitos desligados (29/12/2026; de 102,9 a 119,9) e 87,8 FPS a 25 W com o perfil Cinemático, o mais pesado (31/12/2026; de 79,0 a 109,3). O gráfico é da Área 51, uma das pistas pesadas: as barras sem efeitos são de 28/12. A 1.3.0 FINAL BUILD não teve média anotada: a barra é o menor FPS relatado na época nesta pista, onde a 1.2 caía a 55.

Os dois pacotes são PGO: o código do jogo é compilado com um perfil gravado em corridas reais, e por isso roda mais rápido.

## Requisitos

| | |
| --- | --- |
| **Sistema** | Windows 10/11 de 64 bits, ou Linux com glibc 2.38 ou mais nova |
| **Mínimo: 720p, 60 FPS, efeitos desligados (estimativa)** | Processador de 4 núcleos e 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Placa de vídeo com Vulkan 1.3 e 2 GB (GeForce GTX 1050, Radeon RX 560) ou Radeon 660M integrada. |
| **Recomendado: 4K, 120 FPS, efeitos no Cinemático (estimativa)** | Processador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Placa de vídeo com 12 GB ou mais, do nível de uma GeForce RTX 5070 Ti ou Radeon RX 9070 XT. |
| **Disco** | 2 GB, e mais 4,5 GB para as texturas HD opcionais |
| **De onde vêm as estimativas** | Medidas em duas máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS em 720p com 20 W, com 2,3 GB de memória em uso, e até 4,6 GB no Cinemático em 1080p. PC com Ryzen 7 5700X, 32 GB e GeForce RTX 5060 Ti (Windows): em 4K a placa leva cerca de 8 ms por quadro sem efeitos, o bastante para 125 FPS, e de 8 a 13 ms no Cinemático, o bastante para 75 a 125 FPS. Os outros modelos citados aqui não foram testados. |
| **Controles** | Controle ou teclado, até 4 jogadores locais |

## Instalar

1. **Windows:** Extraia o ZIP numa pasta só dele e abra o `Launcher-Config.exe`.<br>**Linux:** Permita que o AppImage rode (`chmod +x HydroThunderPORT*.AppImage`) e abra.
2. Escolha o seu jogo, a atualização 0.0.2.1 e a DLC. O launcher prepara uma cópia e não muda os originais.
3. Escolha Original ou Reworked e aperte Jogar. Em Configurações dá para criar o atalho da Steam.

Vindo de uma versão antiga? Extraia a nova em outra pasta. O launcher lembra onde estão o jogo e os saves.

Da 1.3.0 para o RecompLauncher: os saves não são movidos sozinhos. A 1.3.0 os guardava numa pasta `user_data` junto do seu jogo (dentro da pasta que você escolheu como jogo, ou ao lado da ISO ou do pacote que você escolheu), a não ser que você tenha escolhido outro lugar. A cópia do launcher lê `recompdata\library\user_data` (Linux: `recompdata/library/user_data`), dentro da pasta onde o jogo está instalado: copie para lá o que houver na antiga, com o jogo fechado. Do mesmo jeito, os mods que você pôs em `data\MODS` ou ao lado da sua ISO vão para `recompdata\library\MODS`.

## RecompLauncher

O pacote traz o arquivo de integração do RecompLauncher: instalação guiada, direto para o jogo, configurações, saves na nuvem, conferência da sua cópia e a pasta de mods.

## Limitações conhecidas

- A geração de quadros é experimental: ainda não foi confirmada num portátil, e a espuma pode ficar mais suave nos quadros criados.
- O FSR 3.1 e o XeSS podem deixar rastros na espuma. O NVIDIA DLSS precisa de Windows e placa RTX (RTX 40 ou mais nova para geração de quadros).
- 21:9 e 32:9 foram testados em janelas desse formato, ainda não numa tela ultrawide de verdade.
- Com os efeitos ligados, a primeira abertura de cada pista demora alguns segundos a mais.
- Não há Xbox LIVE. No Original, o Multijogador também corre pela rede local, ou por uma VPN como a Radmin VPN, onde também dá para entrar pelo endereço de quem criou a partida. Uma sala pode ter um código: ele deixa de fora quem não foi convidado, mas não é uma senha forte, pois nada é criptografado. Todos precisam da mesma versão e, se quem criou a partida tem a DLC, da DLC também, e o firewall de cada computador tem de liberar as portas UDP 36000 a 36016 (o Windows pergunta na primeira partida). Não recomendamos abrir portas no roteador. O Reworked tem só a tela dividida.

## Jogo online

Esta versão não tem partidas online pela internet, só rede local e VPN. O online foi estudado a sério e dá para fazer, mas precisa de um servidor sempre ligado, o que traz custos mensais que crescem com o número de jogadores. Não posso assumir esse custo agora, então o online fica para depois, sem data prometida.

## Versões

| | |
| --- | --- |
| **2.2.1 REWORKED** | Correções: sons das pistas da DLC, monitores ultrawide, opções do RecompLauncher, fumaça dos barcos de mod |
| **2.2.0 REWORKED** | Equilíbrio dos barcos por dificuldade, desafio do dia, lista de mods melhor, notas sem conta, 13 idiomas |
| **2.1.0 REWORKED** | Corrida em rede local no Original, as skins da Xbox LIVE abrem offline, proteção contra o travamento em tela cheia no Wayland, texturas HD no RecompLauncher |
| **2.0.0 REWORKED** | Renderizador Vulkan nativo, modo Reworked, efeitos gráficos, barcos feitos por jogadores, launcher novo |
| **1.3.0 FINAL BUILD** | Shaders de todas as pistas preparados antes do menu |
| **1.2.0 BETA** | Menos trabalho do driver por desenho; a thread de áudio parou de girar à toa no Linux |
| **1.1.0 BETA** | Editor de save, jogadores 3 e 4, filtro anisotrópico |
| **1.0.0 BETA** | Compilação PGO e escolha da pasta dos saves |

## Compilar

Tudo o que foi escrito para este projeto compila a partir do repositório, sem nenhum arquivo do jogo: launcher, importador, renderizador e runtime, para Windows e Linux. O [GitHub Actions](.github/workflows/build.yml) faz isso a cada mudança. O código recompilado do jogo não está aqui: você o gera da sua própria cópia. Siga o [docs/BUILDING.md](docs/BUILDING.md) (em inglês).

## Relatar um problema

Abra uma [issue](https://github.com/monscriser/HydroThunderPORT/issues) com a versão, o sistema, a placa de vídeo e o driver, a pista e o que você fez antes do problema. Nunca anexe arquivos do jogo.

## Apoie o meu trabalho

Se quiser apoiar o meu trabalho como desenvolvedor independente, use o [Patreon](https://www.patreon.com/monscriser). O apoio é opcional: toda versão continua grátis e igual para todos, e nenhum arquivo do jogo é oferecido.

## Créditos

Obrigado a cada pessoa e projeto abaixo. As licenças estão em [`licenses/`](licenses/).

**O jogo**

- [Vector Unit](https://www.vectorunit.com/): fez o Hydro Thunder Hurricane; a Microsoft Game Studios publicou
- Midway: fez o primeiro Hydro Thunder

**Base do projeto**

- [htrecomp](https://github.com/visibou/htrecomp), de visibou: o começo deste port e as anotações do formato do save
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), de Tom Clay e colaboradores: transforma o código do Xbox 360 em código nativo
- [Xenia](https://github.com/xenia-project/xenia), de Ben Vanik e colaboradores: o emulador de onde vem o ReXGlue
- [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), de Gustavo Garcia (ElGuslml): a base do renderizador novo
- [DiligentCore](https://github.com/DiligentGraphics/DiligentCore), da Diligent Graphics: a camada Vulkan do renderizador
- [XexTool-RE](https://github.com/mrtitanic777/XexTool-RE), de Logan Greer e colaboradores: lê a sua cópia do jogo

**Ideias e referências**

- [Xenia Canary](https://github.com/xenia-canary/xenia-canary): formas de gastar menos processador nos desenhos
- [Xenia Edge](https://github.com/has207/xenia-edge), de has207: envio mais rápido de texturas e constantes
- [peerloomllc/xenia-canary](https://github.com/peerloomllc/xenia-canary): buffers de constantes dinâmicos
- [King Kong Recompiled](https://github.com/TekRantGaming/king-kong-recompiled), de TekRantGaming e colaboradores: como achar a câmera da cena (código adaptado)
- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp): a ideia de renderizador nativo que o NativeXRenderer segue
- [Hell's Gate](https://github.com/florinp93/hells-gate-recomp), de florinp93: essa ideia no ReXGlue com o DiligentCore
- [PiratesAtWorldsEndRecomp](https://github.com/ElGuslml/PiratesAtWorldsEndRecomp) e [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: o NativeXRenderer em outros jogos
- [UFC3ReX](https://github.com/360recomper/UFC3ReX) e [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): projetos estudados no planejamento
- [UFC3MONS](https://github.com/monscriser/UFC3MONS): projeto irmão: launcher e desempenho
- [Lossless Scaling](https://store.steampowered.com/app/993090/): [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, e o [plugin do Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): geração de quadros nas versões anteriores

**Imagem**

- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK): FSR 3.1 e geração de quadros, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) e [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)
- [NVIDIA DLSS](https://github.com/NVIDIA/DLSS) e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)
- [Intel XeSS](https://github.com/intel/xess): ampliação de imagem no Windows
- [SMAA](https://github.com/iryoku/smaa), de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro e Diego Gutierrez
- [hdtext](https://github.com/hdtext/hdtexthydrothunder): as texturas HD opcionais

**Bibliotecas e ferramentas**

- [Dear ImGui](https://github.com/ocornut/imgui), de Omar Cornut: o launcher e os painéis
- [SDL](https://github.com/libsdl-org/SDL) e [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): controles
- [FFmpeg](https://ffmpeg.org/): som do jogo
- [LLVM](https://llvm.org/) e [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: o compilador
- [Khronos](https://github.com/KhronosGroup): Vulkan Headers e Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers e glslang
- [volk](https://github.com/zeux/volk), Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap e aes_128
- [three.js](https://github.com/mrdoob/three.js) e [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): o site de mods
- [RecompLauncher](https://github.com/elripalda/RecompLauncher), de elripalda: o formato da integração

**Artes e letras**

- [SteamGridDB](https://www.steamgriddb.com/game/34946): artes para a Steam de CriticalComposer, JayTYo, mickeya42 e Monscriser
- [Barlow](https://github.com/jpt/barlow), Anybody, Roboto, Karla e Noto Sans SC: as fontes

**Comunidade**

- [Xarishark](https://github.com/Xarishark): o suporte ao RecompLauncher e a corrida em rede local
- [avidichard](https://github.com/avidichard): a ideia do equilíbrio dos barcos por dificuldade e das barras de cada mod
- [undecuple](https://github.com/undecuple): o limite de FPS que não ficava salvo
- [Relatos](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI e game713
- [Barcos](https://hydrothunderport.pages.dev/): todos que criam, dão nota e correm com eles

Projeto não oficial da comunidade, sem ligação com Microsoft, Xbox ou Vector Unit. Nomes e artes do jogo são dos seus donos. Nenhum arquivo do jogo é distribuído.
