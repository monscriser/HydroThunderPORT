# HydroThunderPORT 2.1.0 REWORKED

![HydroThunderPORT 2.1.0](https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/lake-powell.jpg)

## Download

| Windows | Linux |
| --- | --- |
| [`HydroThunderPORT-2.1.0-windows-x64.zip`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.1.0/HydroThunderPORT-2.1.0-windows-x64.zip) | [`HydroThunderPORT-2.1.0-linux-x64.AppImage`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.1.0/HydroThunderPORT-2.1.0-linux-x64.AppImage) |
| [VirusTotal](https://www.virustotal.com/gui/file/f33377064d3db098a621be543c421a8980dc142d328c536ab7a5e134a215895c) | [VirusTotal](https://www.virustotal.com/gui/file/fa140a0117734e4967fa2a2325e09db99400257858489caf990ac5132e3c82b5) |

VirusTotal, January 1, 2027: Windows 0 of 68, Linux 1 of 65. The one alert on Linux is from Microsoft (`Wacatac`, a name ending in "ml", an automatic guess). We believe it is a false alarm: Microsoft Defender, updated the same day, finds nothing in the package or in the files inside it. The source code is in this repository.


## Release notes · Notas da versão · Notas de la versión

Click your language to open · Clique no idioma para abrir · Haz clic en tu idioma para abrir

<details>
<summary><h3>English</h3></summary>

### New in 2.1.0

- **Races over the local network** in Original: in Multiplayer, search for a match, create one or join by address, also over a VPN, with a lobby code if you want. Tested with two games, Windows with Windows and Windows with Linux, on one computer; a VPN, more than two players and two separate devices are not tested yet. Work by Xarishark.
- **The five Xbox LIVE skins open offline**: Cutthroat, Razorback, Rad Hazard, Whiplash and Psyclone ask for Gold alone or in split screen, on the same track and with the same boat. If you already had that Gold, win the race once more. Cutthroat and Razorback were tested in the game; the other three use the same path.
- **Linux with Wayland**: a guard against the picture that froze in full screen. It was tested in a simulation; we still need to hear from players who had the problem.
- **RecompLauncher**: HD textures can be downloaded during setup, and mods, textures and save copies stay in the library it uses. If you put mods in `data\MODS` or beside your ISO, move them by hand to `recompdata\library\MODS`. Work by Xarishark.

### Online play

This version has no online matches over the internet, only the local network and VPN. We looked into it seriously and it can be done, but it needs a server running all the time, which brings monthly costs that grow with the number of players. I cannot take on that cost now, so online is on hold, with no date promised.

### Install

1. **Windows:** Extract the ZIP to a folder of its own and open `Launcher-Config.exe`.<br>**Linux:** Allow the AppImage to run (`chmod +x HydroThunderPORT*.AppImage`) and open it.
2. Choose your game, the update 0.0.2.1 and the DLC. The launcher prepares a copy and does not change the originals.
3. Pick Original or Reworked and press Play. Settings can create a Steam shortcut.

Coming from an older version? Extract the new one to another folder. The launcher remembers where the game and the saves are.

The game is not included. You need your own copy, its update 0.0.2.1 and, if you have it, the DLC.

Everything else (renderer, effects, Reworked mode, requirements and measurements) is in the [notes of 2.0.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.0.0). Limits and credits are in the [README](https://github.com/monscriser/HydroThunderPORT#readme).

</details>

<details>
<summary><h3>Português (Brasil)</h3></summary>

### Novo na 2.1.0

- **Corrida em rede local** no Original: em Multijogador, procure, crie ou entre numa partida pelo endereço, também por VPN, com código de sala se quiser. Testada com dois jogos, Windows com Windows e Windows com Linux, num computador só; VPN, mais de dois jogadores e dois aparelhos separados ainda não foram testados. Trabalho de Xarishark.
- **As cinco skins da Xbox LIVE abrem offline**: Cutthroat, Razorback, Rad Hazard, Whiplash e Psyclone pedem Ouro sozinho ou em tela dividida, na mesma pista e com o mesmo barco. Se você já tinha esse Ouro, vença a corrida mais uma vez. Cutthroat e Razorback foram testadas no jogo; as outras três usam o mesmo caminho.
- **Linux com Wayland**: proteção contra a imagem que congelava em tela cheia. Foi testada numa simulação; ainda falta a confirmação de quem tinha o problema.
- **RecompLauncher**: as texturas HD podem ser baixadas na instalação, e mods, texturas e cópias dos saves ficam na pasta que ele usa. Se você pôs mods em `data\MODS` ou ao lado da ISO, mova os arquivos à mão para `recompdata\library\MODS`. Trabalho de Xarishark.

### Jogo online

Esta versão não tem partidas online pela internet, só rede local e VPN. O online foi estudado a sério e dá para fazer, mas precisa de um servidor sempre ligado, o que traz custos mensais que crescem com o número de jogadores. Não posso assumir esse custo agora, então o online fica para depois, sem data prometida.

### Instalar

1. **Windows:** Extraia o ZIP numa pasta só dele e abra o `Launcher-Config.exe`.<br>**Linux:** Permita que o AppImage rode (`chmod +x HydroThunderPORT*.AppImage`) e abra.
2. Escolha o seu jogo, a atualização 0.0.2.1 e a DLC. O launcher prepara uma cópia e não muda os originais.
3. Escolha Original ou Reworked e aperte Jogar. Em Configurações dá para criar o atalho da Steam.

Vindo de uma versão antiga? Extraia a nova em outra pasta. O launcher lembra onde estão o jogo e os saves.

O jogo não vem junto. Você precisa da sua própria cópia, da atualização 0.0.2.1 e, se tiver, da DLC.

Todo o resto (renderizador, efeitos, modo Reworked, requisitos e medições) está nas [notas da 2.0.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.0.0). Limites e créditos estão no [README](https://github.com/monscriser/HydroThunderPORT/blob/main/README.pt-BR.md).

</details>

<details>
<summary><h3>Español</h3></summary>

### Nuevo en la 2.1.0

- **Carreras en red local** en el Original: en Multijugador, busca una partida, créala o entra por dirección, también por VPN, con código de sala si quieres. Probadas con dos juegos, Windows con Windows y Windows con Linux, en un solo ordenador; una VPN, más de dos jugadores y dos equipos separados aún no se han probado. Trabajo de Xarishark.
- **Las cinco skins de Xbox LIVE se abren sin conexión**: Cutthroat, Razorback, Rad Hazard, Whiplash y Psyclone piden Oro en solitario o en pantalla dividida, en la misma pista y con la misma lancha. Si ya tenías ese Oro, gana la carrera una vez más. Cutthroat y Razorback se probaron en el juego; las otras tres usan el mismo camino.
- **Linux con Wayland**: protección contra la imagen que se congelaba en pantalla completa. Se probó en una simulación; aún falta la confirmación de quienes tenían el problema.
- **RecompLauncher**: las texturas HD se pueden descargar en la instalación, y los mods, texturas y copias de las partidas quedan en la carpeta que usa. Si pusiste mods en `data\MODS` o junto a tu ISO, mueve los archivos a mano a `recompdata\library\MODS`. Trabajo de Xarishark.

### Juego en línea

Esta versión no tiene partidas en línea por internet, solo red local y VPN. El juego en línea se estudió en serio y se puede hacer, pero necesita un servidor siempre encendido, lo que trae costes mensuales que crecen con el número de jugadores. No puedo asumir ese coste ahora, así que queda para más adelante, sin fecha prometida.

### Instalar

1. **Windows:** Extrae el ZIP en una carpeta propia y abre `Launcher-Config.exe`.<br>**Linux:** Permite que la AppImage se ejecute (`chmod +x HydroThunderPORT*.AppImage`) y ábrela.
2. Elige tu juego, la actualización 0.0.2.1 y el DLC. El launcher prepara una copia y no cambia los originales.
3. Elige Original o Reworked y pulsa Jugar. En Ajustes puedes crear el acceso directo de Steam.

¿Vienes de una versión anterior? Extrae la nueva en otra carpeta. El launcher recuerda dónde están el juego y las partidas.

El juego no está incluido. Necesitas tu propia copia, su actualización 0.0.2.1 y, si lo tienes, el DLC.

Todo lo demás (renderizador, efectos, modo Reworked, requisitos y mediciones) está en las [notas de la 2.0.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.0.0). Límites y créditos están en el [README](https://github.com/monscriser/HydroThunderPORT/blob/main/README.es.md).

</details>

Boats and mods · Barcos e mods · Lanchas y mods: [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)

## SHA-256

```text
f33377064d3db098a621be543c421a8980dc142d328c536ab7a5e134a215895c  HydroThunderPORT-2.1.0-windows-x64.zip
fa140a0117734e4967fa2a2325e09db99400257858489caf990ac5132e3c82b5  HydroThunderPORT-2.1.0-linux-x64.AppImage
```
