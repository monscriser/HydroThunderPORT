# HydroThunderPORT 2.2.1 REWORKED

![HydroThunderPORT 2.2.1](https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/main-menu.jpg)

> [!IMPORTANT]
> **EN:** this is the corrected 2.2.1. The first one was withdrawn on January 2, 2027, after a report that the game and the launcher would not start. If you downloaded it before, download it again: the number is the same, so the game does not warn you. We could not reproduce the problem, so its cause is not confirmed. This version handles a blocked start better and records it in `%APPDATA%\HydroThunderRecompiled\start-log.txt`. If it does not open, please [tell us](https://github.com/monscriser/HydroThunderPORT/issues/21) and use [2.2.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.2.0) meanwhile.
>
> **PT:** esta é a 2.2.1 corrigida. A primeira foi retirada em 2 de janeiro de 2027, depois de um relato de que o jogo e o launcher não iniciavam. Se você baixou antes, baixe de novo: o número é o mesmo e o jogo não avisa. Não conseguimos repetir o problema, então a causa não está confirmada. Esta versão lida melhor com um início bloqueado e o registra em `%APPDATA%\HydroThunderRecompiled\start-log.txt`. Se não abrir, [conte para nós](https://github.com/monscriser/HydroThunderPORT/issues/21) e use a [2.2.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.2.0) enquanto isso.
>
> **ES:** esta es la 2.2.1 corregida. La primera fue retirada el 2 de enero de 2027, tras un reporte de que el juego y el launcher no iniciaban. Si la descargaste antes, descárgala de nuevo: el número es el mismo y el juego no avisa. No pudimos reproducir el problema, así que la causa no está confirmada. Esta versión maneja mejor un inicio bloqueado y lo registra en `%APPDATA%\HydroThunderRecompiled\start-log.txt`. Si no abre, [cuéntanos](https://github.com/monscriser/HydroThunderPORT/issues/21) y usa la [2.2.0](https://github.com/monscriser/HydroThunderPORT/releases/tag/v2.2.0) mientras tanto.

## Download

| Windows | Linux |
| --- | --- |
| [`HydroThunderPORT-2.2.1-windows-x64.zip`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.2.1/HydroThunderPORT-2.2.1-windows-x64.zip) | [`HydroThunderPORT-2.2.1-linux-x64.AppImage`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.2.1/HydroThunderPORT-2.2.1-linux-x64.AppImage) |
| [VirusTotal](https://www.virustotal.com/gui/file/5594a8219640bd92f0bbaa992c9c51eb82933be1870c91a15241060dc58c3415) | [VirusTotal](https://www.virustotal.com/gui/file/f31e02917e4bb012fa2d666e1d561e0bc4ed15720861f73978d3a596e10eab73) |

VirusTotal, January 2, 2027: Windows 0 of 62, Linux 1 of 61.

> **EN:** the one alert on the AppImage is from Microsoft only. We believe it is a false positive, possibly from a recent change in its detection. We are studying the cause and will fix it in the next builds, or replace the file of this same version.
>
> **PT:** o único alerta no AppImage é só da Microsoft. Acreditamos ser um falso positivo, talvez por uma mudança recente na detecção dela. Estamos estudando a causa e vamos corrigir nas próximas builds, ou trocar o arquivo desta mesma versão.
>
> **ES:** la única alerta en el AppImage es solo de Microsoft. Creemos que es un falso positivo, quizá por un cambio reciente en su detección. Estamos estudiando la causa y lo corregiremos en las próximas builds, o cambiaremos el archivo de esta misma versión.

## Release notes · Notas da versão · Notas de la versión

Click your language to open · Clique no idioma para abrir · Haz clic en tu idioma para abrir

<details>
<summary><h3>English</h3></summary>

### Fixed in 2.2.1

A small update with fixes only. Thank you to everyone who plays, tests and reports.

- **Opening**: if something holds or blocks the start, such as an antivirus, repeated clicks no longer pile up and the program says what happened.
- **Mod boats**: the smoke of the exhausts now shows in the race when the boost blows, as in Brutus V8.
- **DLC tracks**: the sounds of the scenery are back for those who imported the DLC from a package. No need to import it again. Thank you to [Koufu765](https://github.com/Koufu765) for the report and the log.
- **Ultrawide monitors**: exclusive full screen no longer opens in 16:9 with black bars, and the tutorial fills the whole screen. Thank you to [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) for the report.
- **RecompLauncher**: the choice between Reworked and Original is at the top of the options.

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

### Corrigido na 2.2.1

Uma atualização pequena, só com correções. Obrigado a todo mundo que joga, testa e relata.

- **Abertura**: se algo segurar ou bloquear o início, como um antivírus, cliques repetidos não se acumulam mais e o programa diz o que aconteceu.
- **Barcos de mod**: a fumaça dos escapamentos agora aparece na corrida quando o nitro sopra, como no Brutus V8.
- **Pistas da DLC**: os sons do cenário voltam para quem importou a DLC por pacote. Não precisa importar de novo. Obrigado a [Koufu765](https://github.com/Koufu765) pelo relato e pelo registro.
- **Monitores ultrawide**: a tela cheia exclusiva não abre mais em 16:9 com faixas pretas, e o tutorial ocupa a tela inteira. Obrigado a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) pelo relato.
- **RecompLauncher**: a escolha entre Reworked e Original fica no topo das opções.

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

### Corregido en la 2.2.1

Una actualización pequeña, solo con correcciones. Gracias a todos los que juegan, prueban y reportan.

- **Inicio**: si algo retiene o bloquea la apertura, como un antivirus, los clics repetidos ya no se acumulan y el programa dice qué pasó.
- **Lanchas de mod**: el humo de los escapes ahora se ve en la carrera cuando sopla el nitro, como en Brutus V8.
- **Pistas del DLC**: vuelven los sonidos del escenario para quien importó el DLC desde un paquete. No hace falta importarlo de nuevo. Gracias a [Koufu765](https://github.com/Koufu765) por el reporte y el registro.
- **Monitores ultrawide**: la pantalla completa exclusiva ya no se abre en 16:9 con franjas negras, y el tutorial ocupa toda la pantalla. Gracias a [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) por el reporte.
- **RecompLauncher**: la elección entre Reworked y Original está arriba de las opciones.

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
5594a8219640bd92f0bbaa992c9c51eb82933be1870c91a15241060dc58c3415  HydroThunderPORT-2.2.1-windows-x64.zip
f31e02917e4bb012fa2d666e1d561e0bc4ed15720861f73978d3a596e10eab73  HydroThunderPORT-2.2.1-linux-x64.AppImage
```
