#pragma once
// What the player reads for each code of the mods (ht_mod_store.h, ht_mod_build.h, ht_glb.h, ht_mod_catalog.h).
// tools/test/reworked/mod_words_check.py finds a code without a line here.
#include <string>
#include <string_view>

#include "ht_say.h"

namespace ht::mods {
inline constexpr const char* kVoteRefused[3] = {"O site não aceitou essa nota. Cada barco recebe uma nota por conexão, e ninguém avalia o próprio barco.", "The site did not take that rating. A boat gets one rating from each connection, and nobody rates their own boat.", "El sitio no aceptó esa nota. Cada barco recibe una nota por conexión y nadie valora su propio barco."};
struct Word { const char *code, *pt, *en, *es; };
inline constexpr Word kWords[] = {
    {"zip-damaged", "O ZIP está danificado ou incompleto. Baixe ou copie de novo.", "The ZIP is damaged or incomplete. Download or copy it again.", "El ZIP está dañado o incompleto. Descárgalo o cópialo de nuevo."},
    {"zip-too-big", "O ZIP é grande demais (máximo de 256 MB e 512 arquivos).", "The ZIP is too large (at most 256 MB and 512 files).", "El ZIP es demasiado grande (máximo 256 MB y 512 archivos)."},
    {"zip-path", "O ZIP tem caminhos que saem da própria pasta. Foi recusado por segurança.", "The ZIP has paths that leave its own folder. Refused for safety.", "El ZIP tiene rutas que salen de su propia carpeta. Rechazado por seguridad."},
    {"zip-link", "O ZIP tem atalhos no lugar de arquivos. Foi recusado por segurança.", "The ZIP has links instead of files. Refused for safety.", "El ZIP tiene enlaces en lugar de archivos. Rechazado por seguridad."},
    {"zip-twice", "O ZIP tem o mesmo arquivo duas vezes.", "The ZIP has the same file twice.", "El ZIP tiene el mismo archivo dos veces."},
    {"zip-program", "O ZIP tem programas ou scripts. Mods de barco só levam modelo e imagens.", "The ZIP has programs or scripts. Boat mods carry only a model and pictures.", "El ZIP tiene programas o scripts. Los mods de barco solo llevan modelo e imágenes."},
    {"paint-size", "O arquivo de pintura é grande demais ou não pôde ser lido.", "The paint file is too large or could not be read.", "El archivo de pintura es demasiado grande o no se pudo leer."},
    {"paint-damaged", "O arquivo de pintura está danificado ou tem algo que não é de uma pintura. Nada foi mudado.", "The paint file is damaged or has something that does not belong in a paint. Nothing was changed.", "El archivo de pintura está dañado o tiene algo que no es de una pintura. No se cambió nada."},
    {"paint-mode", "Pinturas funcionam só no modo Reworked. Troque o modo no launcher e solte o arquivo de novo.", "Paints only work in Reworked mode. Change the mode in the launcher and drop the file again.", "Las pinturas solo funcionan en el modo Reworked. Cambia el modo en el launcher y suelta el archivo otra vez."},
    {"paint-same", "Você já tem esta pintura.", "You already have this paint.", "Ya tienes esta pintura."},
    {"zip-no-model", "Não há modelo .glb dentro do ZIP.", "There is no .glb model in the ZIP.", "No hay un modelo .glb dentro del ZIP."},
    {"zip-blend", "O ZIP só tem um arquivo .blend. No Blender, exporte como glTF binário (.glb) e coloque no ZIP.", "The ZIP only has a .blend file. In Blender, export it as binary glTF (.glb) and put it in the ZIP.", "El ZIP solo tiene un archivo .blend. En Blender, expórtalo como glTF binario (.glb) y ponlo en el ZIP."},
    {"zip-many", "O ZIP tem mais de um modelo. Escolha qual usar.", "The ZIP has more than one model. Choose which one to use.", "El ZIP tiene más de un modelo. Elige cuál usar."},
    {"mod-many", "O ZIP tem mais de um mod.json. Cada ZIP leva um barco.", "The ZIP has more than one mod.json. Each ZIP carries one boat.", "El ZIP tiene más de un mod.json. Cada ZIP lleva un barco."},
    {"mod-json", "O mod.json não pôde ser lido.", "mod.json could not be read.", "No se pudo leer mod.json."},
    {"mod-version", "Este mod foi feito para uma versão mais nova do jogo.", "This mod was made for a newer version of the game.", "Este mod se hizo para una versión más nueva del juego."},
    {"mod-model", "O modelo citado no mod.json não está no ZIP.", "The model named in mod.json is not in the ZIP.", "El modelo citado en mod.json no está en el ZIP."},
    {"mod-id", "O código do barco no mod.json é inválido.", "The boat's id in mod.json is not valid.", "El código del barco en mod.json no es válido."},
    {"mod-axis", "O mod.json diz uma direção que o jogo não reconhece.", "mod.json gives a direction the game does not know.", "mod.json indica una dirección que el juego no reconoce."},
    {"mod-size", "O barco fica pequeno ou grande demais. O comprimento precisa ficar entre 2,5 e 20 metros.", "The boat is too small or too large. Its length has to be between 2.5 and 20 metres.", "El barco queda demasiado pequeño o grande. Su largo debe estar entre 2,5 y 20 metros."},
    {"mod-flat", "O modelo não tem volume.", "The model has no volume.", "El modelo no tiene volumen."},
    {"mod-other", "O ZIP é de outro barco ou de outra versão. Nada foi trocado.", "The ZIP is of another boat or another version. Nothing was replaced.", "El ZIP es de otro barco o de otra versión. No se cambió nada."},
    {"mod-memory", "O modelo pediu memória demais e não pôde ser analisado.", "The model asked for too much memory and could not be analysed.", "El modelo pidió demasiada memoria y no se pudo analizar."},
    {"mod-bones", "O modelo tem peças móveis demais (máximo de 55).", "The model has too many moving parts (at most 55).", "El modelo tiene demasiadas piezas móviles (máximo 55)."},
    {"mod-hull", "Não foi possível criar o casco para as colisões e a água.", "The hull for collisions and water could not be made.", "No se pudo crear el casco para las colisiones y el agua."},
    {"mod-sheet", "O modelo tem partes demais para a folha de pintura.", "The model has too many parts for the paint sheet.", "El modelo tiene demasiadas partes para la hoja de pintura."},
    {"mod-vertices", "O modelo tem detalhes demais e não pôde ser reduzido.", "The model has too much detail and could not be reduced.", "El modelo tiene demasiados detalles y no se pudo reducir."},
    {"mod-game-files", "Os arquivos do jogo não puderam ser lidos.", "The game files could not be read.", "No se pudieron leer los archivos del juego."},
    {"no-game", "Prepare o jogo primeiro, em Configurações > Jogo e DLC.", "Prepare the game first, in Settings > Game and DLC.", "Prepara el juego primero, en Configuración > Juego y DLC."},
    {"mod-full", "Você já tem 100 barcos instalados, o máximo ao mesmo tempo. Apague um para instalar outro.", "You already have 100 boats, the most at once. Remove one to install another.", "Ya tienes 100 barcos instalados, el máximo a la vez. Borra uno para instalar otro."},
    {"id-taken", "Outro mod já usa o código deste barco.", "Another mod already uses this boat's id.", "Otro mod ya usa el código de este barco."},
    {"folder-create", "Não foi possível criar a pasta MODS ao lado do jogo.", "The MODS folder beside the game could not be created.", "No se pudo crear la carpeta MODS junto al juego."},
    {"folder-write", "A pasta MODS ou a de configurações não permite gravação. Mova o jogo para uma pasta sua, como Documentos.", "The MODS folder or the settings folder cannot be written. Move the game to a folder of yours, such as Documents.", "La carpeta MODS o la de configuración no permite escritura. Mueve el juego a una carpeta tuya, como Documentos."},
    {"disk-full", "Não há espaço livre no disco para este barco.", "There is not enough free disk space for this boat.", "No hay espacio libre en el disco para este barco."},
    {"site-network", "O download não terminou. Confira a conexão e tente de novo.", "The download did not finish. Check the connection and try again.", "La descarga no terminó. Revisa la conexión e inténtalo de nuevo."},
    {"site-size", "O arquivo baixado não tem o tamanho informado pelo site. Nada foi instalado.", "The downloaded file is not the size the site says. Nothing was installed.", "El archivo descargado no tiene el tamaño indicado por el sitio. No se instaló nada."},
    {"site-hash", "O arquivo baixado não é igual ao publicado no site. Nada foi instalado.", "The downloaded file is not the one published on the site. Nothing was installed.", "El archivo descargado no es igual al publicado en el sitio. No se instaló nada."},
    {"site-offer", "O site não informou tudo o que é preciso para instalar este barco com segurança.", "The site did not give all that is needed to install this boat safely.", "El sitio no indicó todo lo necesario para instalar este barco con seguridad."},
    {"glb-damaged", "O modelo .glb está danificado.", "The .glb model is damaged.", "El modelo .glb está dañado."},
    {"glb-empty", "O modelo .glb está vazio.", "The .glb model is empty.", "El modelo .glb está vacío."},
    {"glb-too-big", "O modelo é pesado demais.", "The model is too heavy.", "El modelo es demasiado pesado."},
    {"glb-outside", "O modelo depende de arquivos de fora. Exporte tudo dentro de um único .glb.", "The model needs files from outside. Export everything inside a single .glb.", "El modelo depende de archivos externos. Exporta todo dentro de un único .glb."},
    {"glb-compressed", "O modelo usa compressão (Draco ou Meshopt). Exporte sem compressão.", "The model uses compression (Draco or Meshopt). Export it without compression.", "El modelo usa compresión (Draco o Meshopt). Expórtalo sin compresión."},
    {"glb-picture", "Uma textura do modelo não pôde ser lida. Use PNG ou JPEG.", "A texture of the model could not be read. Use PNG or JPEG.", "No se pudo leer una textura del modelo. Usa PNG o JPEG."},
    {"glb-skin", "O modelo usa esqueleto deformável. Anime as peças como objetos separados.", "The model uses a deforming skeleton. Animate the parts as separate objects.", "El modelo usa un esqueleto deformable. Anima las piezas como objetos separados."},
    {"glb-strips", "O modelo usa um tipo de malha que o jogo não lê. Exporte em triângulos.", "The model uses a kind of mesh the game does not read. Export it as triangles.", "El modelo usa un tipo de malla que el juego no lee. Expórtalo en triángulos."},
    {"glb-animation", "A animação do modelo está danificada.", "The model's animation is damaged.", "La animación del modelo está dañada."},
    // What to look at in a boat that works.
    {"jets-none", "Nenhum bocal de turbo encontrado. O impulso funciona, mas sem a chama do bocal.", "No turbo nozzle found. The boost works, but without the flame at the nozzle.", "No se encontró ninguna boquilla de turbo. El impulso funciona, pero sin la llama en la boquilla."},
    {"jets-guessed", "Os bocais foram deduzidos pela forma do barco. Confira se estão certos.", "The nozzles were guessed from the shape of the boat. Check that they are right.", "Las boquillas se dedujeron por la forma del barco. Comprueba que sean correctas."},
    {"jets-missing", "O pacote cita um bocal que não existe no modelo", "The package names a nozzle the model does not have", "El paquete cita una boquilla que no existe en el modelo"},
    {"jets-blocked", "Bocal com algo na frente, desligado", "Nozzle with something in front of it, turned off", "Boquilla con algo delante, desactivada"},
    {"jets-loose", "Marca de bocal longe do metal, desligada", "Nozzle mark away from the metal, turned off", "Marca de boquilla lejos del metal, desactivada"},
    {"jets-wake", "A marca da esteira na água não é um bocal, desligada", "The mark of the wake is not a nozzle, turned off", "La marca de la estela no es una boquilla, desactivada"},
    {"fixed-jets", "Uma marca de bocal do pacote estava errada. A posição foi corrigida pela forma do barco.", "A nozzle mark of the package was wrong. The place was corrected from the shape of the boat.", "Una marca de boquilla del paquete estaba mal. La posición se corrigió por la forma del barco."},
    {"jets-direction", "Bocal que não aponta para trás, desligado", "Nozzle that does not point astern, turned off", "Boquilla que no apunta hacia atrás, desactivada"},
    {"mod-skins", "As peças de cada skin não puderam ser separadas. Quem fez o mod precisa corrigir o modelo.", "The pieces of each skin could not be told apart. Whoever made the mod has to correct the model.", "No se pudieron separar las piezas de cada skin. Quien hizo el mod tiene que corregir el modelo."},
    {"skins-version", "As skins deste barco foram feitas para uma versão mais nova do jogo. Só a primeira aparece.", "The skins of this boat were made for a newer version of the game. Only the first is shown.", "Las skins de esta lancha son para una versión más nueva del juego. Solo aparece la primera."},
    {"skins-count", "A lista de skins do modelo não combina com as pinturas. Só a primeira aparece.", "The list of skins of the model does not match its paints. Only the first is shown.", "La lista de skins del modelo no coincide con las pinturas. Solo aparece la primera."},
    {"skins-key", "Duas skins do modelo têm o mesmo código, ou falta um. Só a primeira aparece.", "Two skins of the model have the same code, or one is missing. Only the first is shown.", "Dos skins del modelo tienen el mismo código, o falta uno. Solo aparece la primera."},
    {"skins-tier", "Uma skin do modelo tem uma raridade desconhecida. Só a primeira aparece.", "A skin of the model has an unknown rarity. Only the first is shown.", "Una skin del modelo tiene una rareza desconocida. Solo aparece la primera."},
    {"skins-turbo", "Falta uma animação de turbo de uma skin, ou há duas com o mesmo nome. Só a primeira aparece.", "A turbo animation of a skin is missing, or two have the same name. Only the first is shown.", "Falta una animación de turbo de una skin, o hay dos con el mismo nombre. Solo aparece la primera."},
    {"size-guessed", "O tamanho foi deduzido. Confira se está certo.", "The size was guessed. Check that it is right.", "El tamaño se dedujo. Comprueba que sea correcto."},
    {"paint-guessed", "As partes que recebem tinta foram escolhidas pela área de cada material.", "The parts that take paint were chosen by the area of each material.", "Las partes que reciben pintura se eligieron por el área de cada material."},
};
// lang: 0 Portuguese, 1 English, 2 Spanish. What comes after ":" in a code is a name of the file.
inline std::string Reason(const std::string& code, int lang) {
  const auto cut = code.find(':');
  const std::string_view key = std::string_view(code).substr(0, cut);
  for (const auto& w : kWords)
    if (key == w.code) return std::string(Say(w.pt, w.en, w.es, lang)) + (cut == code.npos ? "" : " (" + code.substr(cut + 1) + ").");
  return code;
}
inline std::string ShapeName(const std::string& shape, int lang) {
  if (shape == "DeepV") return Say("V profundo", "Deep V", "V profundo", lang);
  if (shape == "Catamaran") return Say("Catamarã", "Catamaran", "Catamarán", lang);
  if (shape == "Flatbottom") return Say("Fundo plano", "Flat bottom", "Fondo plano", lang);
  return shape;
}
// The hull of a boat of the site, which writes it in Portuguese.
inline std::string HullName(const std::string& hull, int lang) { return hull == "V profundo" ? ShapeName("DeepV", lang) : hull == "Catamarã" ? ShapeName("Catamaran", lang) : hull == "Fundo chato" || hull == "Fundo plano" ? ShapeName("Flatbottom", lang) : hull; }
// The rarity of a skin, in words: the colour alone does not say it.
inline std::string TierName(std::string_view tier, int lang) {
  if (tier == "common") return Say("Comum", "Common", "Común", lang);
  if (tier == "epic") return Say("Épica", "Epic", "Épica", lang);
  if (tier == "legendary") return Say("Lendária", "Legendary", "Legendaria", lang);
  return {};
}
}  // namespace ht::mods
