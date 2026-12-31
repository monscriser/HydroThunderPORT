"""make_texts.py <game Strings folder>: writes translations/reworked-<locale>.txt, the texts of the game that change in
Reworked: the boat no longer sets the difficulty, and credits are spent. The rest of each text is kept from the game."""
import re,sys,os,html
here=os.path.dirname(os.path.abspath(__file__)); out=os.path.join(here,'..','..','translations'); src=sys.argv[1]
# row, "level" of a championship, novice/pro/expert, how-to (boats, difficulty), tip 7, tip 8, Vector, Dam, Cutthroat, unlock Thresher, unlock Cutthroat
T={
'en-us':('DIFFICULTY','Level: {}. Any boat.',('Novice','Pro','Expert'),
 'BOATS.  Every boat has its own acceleration, top speed, handling and air control.  Any boat can enter any event.',
 'DIFFICULTY.  Pick the level right below the boat: Novice, Pro or Expert.  It sets how fast your rivals are and how many credits you can win.  Having a hard time finishing a Race?  Try a lower level with the same boat.',
 "Pro Tip:\nHaving trouble finishing a Race or Gauntlet event?  Try the Novice level.  You'll earn fewer credits, but it's easier to win.",
 'Pro Tip:\nThe Pro and Expert levels earn you more credits, but the competition is more challenging.',
 'A solid choice for getting your feet wet, this V-hull is quick off the line and very stable, but its air controls leave something to be desired.',
 'A well balanced hydroplane with a unique twin-hulled design.  It gets sideways in turns but makes up for it on the straights.',
 'Great grip and impressive stats make Cutthroat one of the most approachable fast boats.',
 'Thresher is now available.\nThe Pro level is harder but earns more credits.','Cutthroat is now available.\nThe Expert level is hard but offers big rewards!'),
'pt-pt':('DIFICULDADE','Nível: {}. Qualquer barco.',('Novato','Profissional','Especialista'),
 'BARCOS. Cada barco tem sua própria aceleração, velocidade máxima, dirigibilidade e controle no ar. Qualquer barco pode participar de qualquer evento.',
 'DIFICULDADE. Escolha o nível logo abaixo do barco: Novato, Profissional ou Especialista. Ele define a velocidade dos rivais e quantos créditos você pode ganhar. Está com dificuldade para terminar uma Corrida? Experimente um nível menor com o mesmo barco.',
 'Dica de Profissional:\nEstá com dificuldade para terminar uma Corrida ou um Desafio? Experimente o nível Novato. Você ganha menos créditos, mas fica mais fácil vencer.',
 'Dica de Profissional:\nNos níveis Profissional e Especialista você ganha mais créditos, mas a competição fica mais difícil.',
 'Uma boa escolha para começar: este casco em V arranca rápido e é muito estável, mas o controle no ar deixa a desejar.',
 'Um hidroplano bem equilibrado, com um casco duplo único. Sai de lado nas curvas, mas compensa nas retas.',
 'Ótima dirigibilidade e números impressionantes fazem do Cutthroat um dos barcos velozes mais fáceis de pilotar.',
 'O Thresher já está disponível.\nO nível Profissional é mais difícil, mas você ganha mais créditos.','O Cutthroat já está disponível.\nO nível Especialista é difícil, mas oferece grandes recompensas!'),
'es-es':('DIFICULTAD','Nivel: {}. Cualquier nave.',('Novato','Profesional','Experto'),
 'NAVES. Cada nave tiene su propia aceleración, velocidad máxima, manejo y control aéreo. Cualquier nave puede participar en cualquier evento.',
 'DIFICULTAD. Elige el nivel justo debajo de la nave: Novato, Profesional o Experto. Determina la velocidad de los rivales y los créditos que puedes ganar. ¿Te cuesta terminar una carrera? Prueba un nivel inferior con la misma nave.',
 'Sugerencia para profesionales:\n¿Tienes problemas para terminar un evento de Carrera o Desafío? Prueba el nivel Novato. Conseguirás menos créditos, pero ganar resultará más fácil.',
 'Sugerencia para profesionales:\nLos niveles Profesional y Experto te proporcionan más créditos, pero la competición resulta más complicada.',
 'Una buena elección para empezar: este casco en V arranca rápido y es muy estable, aunque su control aéreo deja que desear.',
 'Un hidroplano bien equilibrado con un diseño único de doble casco. Se va de lado en las curvas, pero lo compensa en las rectas.',
 'Su gran agarre y sus impresionantes estadísticas hacen de Cutthroat una de las naves rápidas más accesibles.',
 'La Thresher ya está disponible.\nEl nivel Profesional es más difícil, pero proporciona más créditos.','La Cutthroat ya está disponible.\n¡El nivel Experto es difícil, pero tiene grandes recompensas!'),
'fr-fr':('DIFFICULTÉ','Niveau : {}. Tous les bateaux.',('Novice','Pro','Expert'),
 "BATEAUX. Chaque bateau a sa propre accélération, sa vitesse maximale, sa maniabilité et son contrôle aérien. Tous les bateaux peuvent participer à toutes les épreuves.",
 "DIFFICULTÉ. Choisissez le niveau juste sous le bateau : Novice, Pro ou Expert. Il détermine la vitesse de vos rivaux et les crédits à gagner. Vous avez du mal à terminer une course ? Essayez un niveau inférieur avec le même bateau.",
 "Conseil de pro :\nVous avez du mal à terminer une épreuve ? Essayez le niveau Novice. Vous gagnerez moins de crédits mais la victoire sera plus aisée.",
 "Conseil de pro :\nLes niveaux Pro et Expert vous donnent plus de crédits, mais la concurrence est plus âpre.",
 "Un bon choix pour débuter : cette coque en V démarre vite et reste très stable, mais son contrôle aérien laisse à désirer.",
 "Un hydroplane bien équilibré à la double coque unique. Il part en travers dans les virages mais se rattrape en ligne droite.",
 "Une excellente adhérence et des statistiques impressionnantes font du Cutthroat l'un des bateaux rapides les plus accessibles.",
 "Le Thresher est maintenant disponible.\nLe niveau Pro est plus difficile mais donne plus de crédits.","Le Cutthroat est maintenant disponible.\nLe niveau Expert est difficile mais offre d'importantes récompenses !"),
'it-it':('DIFFICOLTÀ','Livello: {}. Qualsiasi imbarcazione.',('Esordiente','Pro','Esperto'),
 "IMBARCAZIONI. Ogni imbarcazione ha accelerazione, velocità massima, manovrabilità e controllo in aria propri. Ogni imbarcazione può partecipare a qualsiasi evento.",
 "DIFFICOLTÀ. Scegli il livello subito sotto l'imbarcazione: Esordiente, Pro o Esperto. Determina la velocità dei rivali e i crediti che puoi vincere. Hai difficoltà a finire una Gara? Prova un livello inferiore con la stessa imbarcazione.",
 "Trucco da pro:\nHai problemi a finire un evento Gara o Sfida? Prova il livello Esordiente. Guadagnerai meno crediti, ma ti sarà più semplice vincere.",
 "Trucco da pro:\nI livelli Pro ed Esperto ti fanno guadagnare più crediti, ma la competizione è più agguerrita.",
 "Una buona scelta per iniziare: questo scafo a V parte veloce ed è molto stabile, ma il controllo in aria lascia a desiderare.",
 "Un idroplano ben equilibrato con un esclusivo doppio scafo. Va di traverso in curva, ma si rifà sui rettilinei.",
 "L'ottima tenuta e le statistiche impressionanti fanno di Cutthroat una delle imbarcazioni veloci più accessibili.",
 "La Thresher è ora disponibile.\nIl livello Pro è più difficile ma fa guadagnare più crediti.","La Cutthroat è ora disponibile.\nIl livello Esperto è difficile ma molto remunerativo!"),
'de-de':('SCHWIERIGKEIT','Stufe: {}. Alle Boote.',('Anfänger','Profi','Experte'),
 "BOOTE. Jedes Boot hat eigene Werte für Beschleunigung, Höchstgeschwindigkeit, Handling und Luftkontrolle. Jedes Boot darf an jedem Wettkampf teilnehmen.",
 "SCHWIERIGKEITSGRAD. Wähle die Stufe direkt unter dem Boot: Anfänger, Profi oder Experte. Sie bestimmt, wie schnell deine Gegner sind und wie viele Credits du gewinnen kannst. Fällt dir ein Wettrennen schwer, versuch eine niedrigere Stufe mit demselben Boot.",
 "Profitipp:\nSiehst du bei Wett- oder Hindernisrennen kein Land? Die Stufe Anfänger gibt weniger Credits, ist aber leichter zu gewinnen.",
 "Profitipp:\nDie Stufen Profi und Experte geben mehr Credits, aber die Konkurrenz ist härter.",
 "Eine gute Wahl für den Einstieg: Dieser V-Rumpf startet schnell und liegt sehr stabil, nur die Luftkontrolle lässt zu wünschen übrig.",
 "Ein ausgewogenes Gleitboot mit einzigartigem Doppelrumpf. In Kurven bricht es aus, auf Geraden macht es das wieder wett.",
 "Dank toller Haftung und beeindruckender Werte ist die Cutthroat eines der zugänglichsten schnellen Boote.",
 "Die Thresher ist jetzt verfügbar.\nDie Stufe Profi ist schwerer, bringt aber mehr Credits.","Die Cutthroat ist jetzt verfügbar.\nDie Stufe Experte ist schwer, bringt aber hohe Belohnungen!"),
'ja-jp':('難易度','難易度 : {}。全ボート参加可',('アマチュア','プロ','エキスパート'),
 'ボート : 加速、最高速度、操縦性、空中制御はボートごとに異なります。どのボートでもすべてのイベントに参加できます',
 '難易度 : ボートのすぐ下で「アマチュア」「プロ」「エキスパート」から選択します。ライバルの速さと獲得できるクレジットが変わります。完走が難しい場合は、同じボートのまま難易度を下げてみましょう',
 'プロからのアドバイス :\nレースやタイムアタックのイベントで完走するのが難しい場合は、難易度をアマチュアにしてみましょう。獲得できるクレジットは少なくなりますが、勝ちやすくなります',
 'プロからのアドバイス :\nプロやエキスパートの難易度では、獲得できるクレジットが多くなりますが、厳しい勝負を覚悟しなければなりません',
 '最初の一台に最適な V 型ボートです。出足が速く安定していますが、空中制御はやや苦手です',
 '独特な双胴デザインのバランスのとれたボートです。コーナーでは横にすべりますが、直線で取り返せます',
 '優れたグリップと高い性能を備えた、扱いやすい高速ボートです',
 'スレシャーが使えるようになりました。\nプロの難易度は手ごわいですが、クレジットを多く獲得できます','カットスロートが使えるようになりました。\nエキスパートの難易度で高報酬を獲得しましょう!'),
'ko-kr':('난이도','난이도: {}. 모든 보트 사용 가능.',('루키','프로','베테랑'),
 '보트. 보트마다 가속, 최고 속도, 조종, 공중 제어가 다릅니다. 어떤 보트든 모든 이벤트에 참가할 수 있습니다.',
 '난이도. 보트 바로 아래에서 루키, 프로, 베테랑 중 하나를 선택하십시오. 상대의 속도와 얻을 수 있는 크레딧이 달라집니다. 레이스를 완주하기가 힘드신가요? 같은 보트로 더 낮은 난이도를 선택해 보십시오.',
 '고급 팁:\n레이스나 타임 어택 이벤트를 완주하기가 어려우신가요? 루키 난이도를 선택하십시오. 얻을 수 있는 크레딧은 적지만 승리하기는 쉽습니다.',
 '고급 팁:\n프로와 베테랑 난이도에서는 경쟁이 더 치열하지만 더 많은 크레딧을 얻을 수 있습니다.',
 '처음 시작하기에 좋은 V형 선체 보트입니다. 출발이 빠르고 안정적이지만 공중 제어는 아쉽습니다.',
 '독특한 쌍동선 디자인의 균형 잡힌 보트입니다. 코너에서는 옆으로 미끄러지지만 직선에서 만회합니다.',
 '뛰어난 접지력과 인상적인 성능을 갖춘, 다루기 쉬운 고속 보트입니다.',
 '샤크를 사용할 수 있습니다.\n프로 난이도는 더 어렵지만 더 많은 크레딧이 주어집니다.','컷스로트를 사용할 수 있습니다.\n베테랑 난이도는 어렵지만 보상도 엄청납니다!'),
'zh-cht':('難度','難度：{}。所有快艇皆可參加。',('新手級','職業級','專家級'),
 '快艇：每艘快艇都有自己的加速、極速、操控性與空中控制。任何快艇都能參加任何賽事。',
 '難易度：在快艇下方選擇新手級、職業級或專家級。難度會決定對手的速度與您可獲得的點數。覺得某場競速賽太難了嗎？用同一艘快艇試試較低的難度吧。',
 '職業高手提示：\n覺得競速賽或技術挑戰賽很困難嗎？不妨選擇新手級難度，雖然獲得的點數較少，但比較容易獲勝。',
 '職業高手提示：\n職業級與專家級難度會獲得較多點數，但競賽也會更具挑戰性。',
 '適合入門的 V 型船身快艇，起步快又穩定，但空中控制稍嫌不足。',
 '平衡良好的快艇，擁有獨特的雙船身設計。過彎時會側滑，但可在直線追回。',
 '出色的抓地力與亮眼的性能，讓惡煞號成為最容易上手的高速快艇之一。',
 '長尾鮫號現在可以使用了。\n職業級難度較為困難，但可獲得較多的點數。','惡煞號現在可以使用了。\n專家級難度較為困難，但獎勵豐厚！'),
}
# Credits: what they are for, how to earn them, risk; the last sentence of Race in "how to play"; tip 11
C={
'en-us':("CREDITS.  Credits are money.  Choose a locked boat, track or championship and press the accept button to buy it; the price is on the lock and your balance is in the lower left corner.  Nothing unlocks by itself, so you decide what comes first.  The game's own special skins come from special feats; some mod boats sell theirs.",
 "EARNING CREDITS.  Only the top 3 of a Race are paid.  Ring Master, Gauntlet and Championship events pay for trophies.  Events you have already won pay again, so play any way you want, in any order.",
 "MORE RISK, MORE REWARD.  The Pro and Expert levels pay more.  But they are harder.  So, you know, tradeoffs.",
 "Trophies and credits go to the top 3.",
 "Pro Tip:\nCredits are yours to spend.  Choose a locked boat or track to see its price and buy it.  Events you have already won pay again."),
'pt-pt':("CRÉDITOS. Os créditos são o seu dinheiro. Escolha um barco, uma pista ou um campeonato bloqueado e aperte o botão de aceitar para comprar; o preço aparece no cadeado e o seu saldo fica no canto inferior esquerdo. Nada é liberado sozinho: você decide o que vem primeiro. As skins especiais do jogo vêm de conquistas especiais; alguns barcos de mods vendem as suas.",
 "GANHAR CRÉDITOS. Na Corrida, só os 3 primeiros recebem. Mestre dos Anéis, Desafio e Campeonato pagam pelos troféus. Eventos que você já venceu pagam de novo, então jogue do jeito que quiser, na ordem que quiser.",
 "MAIS RISCO, MAIS RECOMPENSA. Os níveis Profissional e Especialista pagam mais. Mas são mais difíceis. Então, você sabe, faça suas escolhas.",
 "As taças e os créditos são para os 3 primeiros.",
 "Dica de Profissional:\nOs créditos são para gastar. Escolha um barco ou uma pista bloqueada para ver o preço e comprar. Eventos que você já venceu pagam de novo."),
'es-es':("CRÉDITOS. Los créditos son tu dinero. Elige una nave, una pista o un campeonato bloqueado y pulsa el botón de aceptar para comprarlo; el precio aparece en el candado y tu saldo, en la esquina inferior izquierda. Nada se desbloquea solo: tú decides qué va primero. Los diseños especiales del juego se consiguen con hazañas especiales; algunas naves de mods venden los suyos.",
 "GANAR CRÉDITOS. En las Carreras solo cobran los 3 primeros. Los demás eventos y los campeonatos pagan por los trofeos. Los eventos que ya ganaste vuelven a pagar, así que juega como quieras y en el orden que quieras.",
 "MÁS RIESGO, MÁS RECOMPENSA. Los niveles Profesional y Experto pagan más, pero son más difíciles. Tú eliges.",
 "Los trofeos y los créditos son para los 3 primeros.",
 "Sugerencia para profesionales:\nLos créditos son para gastarlos. Elige una nave o una pista bloqueada para ver su precio y comprarla. Los eventos que ya ganaste vuelven a pagar."),
'fr-fr':("CRÉDITS. Les crédits sont votre argent. Choisissez un bateau, un circuit ou un championnat verrouillé et appuyez sur le bouton de validation pour l'acheter ; le prix figure sur le cadenas et votre solde en bas à gauche de l'écran. Rien ne se déverrouille tout seul : c'est vous qui décidez. Les apparences spéciales du jeu récompensent des exploits ; certains bateaux de mods vendent les leurs.",
 "GAGNER DES CRÉDITS. En course, seuls les 3 premiers sont payés. Les autres épreuves et les championnats rapportent selon le trophée. Une épreuve déjà gagnée rapporte à nouveau : jouez comme bon vous semble, dans l'ordre que vous voulez.",
 "PRISE DE RISQUE = RÉCOMPENSE. Les niveaux Pro et Expert rapportent plus. Évidemment, c'est plus dur. On n'a rien sans rien.",
 "Les trophées et les crédits vont aux 3 premiers.",
 "Conseil de pro :\nLes crédits sont faits pour être dépensés. Choisissez un bateau ou un circuit verrouillé pour voir son prix et l'acheter. Une épreuve déjà gagnée rapporte à nouveau."),
'it-it':("CREDITI. I crediti sono il tuo denaro. Scegli un'imbarcazione, un tracciato o un campionato bloccato e premi il pulsante di conferma per acquistarlo; il prezzo è sul lucchetto e il tuo saldo nell'angolo inferiore sinistro. Niente si sblocca da solo: decidi tu cosa viene prima. Le skin speciali del gioco si ottengono con prove speciali; alcune imbarcazioni dei mod vendono le loro.",
 "GUADAGNARE CREDITI. Nelle Gare solo i primi 3 ricevono crediti. Gli altri eventi e i campionati pagano in base ai trofei. Gli eventi già vinti pagano di nuovo: gioca come preferisci, nell'ordine che preferisci.",
 "PIÙ RISCHI, PIÙ GUADAGNI. I livelli Pro ed Esperto pagano di più, ma sono più difficili. Ma si sa, bisogna trovare un compromesso.",
 "I trofei e i crediti vanno ai primi 3.",
 "Trucco da pro:\nI crediti sono fatti per essere spesi. Scegli un'imbarcazione o un tracciato bloccato per vedere il prezzo e acquistarlo. Gli eventi già vinti pagano di nuovo."),
'de-de':("CREDITS. Credits sind dein Geld. Wähle ein gesperrtes Boot, eine Strecke oder eine Meisterschaft und drücke die Bestätigungstaste, um zu kaufen. Der Preis steht auf dem Schloss, dein Guthaben unten links. Nichts wird von selbst freigeschaltet: Du entscheidest, was zuerst kommt. Die besonderen Designs des Spiels bekommst du für besondere Ziele; manche Mod-Boote verkaufen ihre.",
 "CREDITS VERDIENEN. Im Wettrennen bekommen nur die ersten 3 Credits. Die anderen Wettkämpfe und Meisterschaften zahlen für Trophäen. Schon gewonnene Wettkämpfe zahlen erneut. Spiel also, wie und in welcher Reihenfolge du willst.",
 "MEHR RISIKO, MEHR CREDITS. Die Stufen Profi und Experte zahlen mehr, sind aber auch schwieriger. Von nichts kommt nichts.",
 "Trophäen und Credits gibt es für die ersten 3.",
 "Profitipp:\nCredits sind zum Ausgeben da. Wähle ein gesperrtes Boot oder eine Strecke, um den Preis zu sehen und zu kaufen. Schon gewonnene Wettkämpfe zahlen erneut."),
'ja-jp':("クレジット : クレジットはお金です。ロックされたボート、コース、チャンピオンシップを選び、決定ボタンを押すと購入できます。価格は錠前に、残高は画面の左下に表示されます。自動でロックが解除されることはありません。何から買うかはあなた次第です。ゲーム本来の特別なスキンは特別な条件を満たすと手に入ります。一部のMODボートのスキンは購入できます",
 "クレジットの獲得 : レースでは上位 3 名だけに支払われます。その他のイベントとチャンピオンシップはトロフィーに応じて支払われます。勝利済みのイベントでも再び獲得できるので、好きな順番で自由にプレイできます",
 "ハイリスク ハイリターン : プロとエキスパートの難易度は獲得額が多くなりますが、そのぶん難しくなります",
 "トロフィーとクレジットは上位 3 名に与えられます",
 "プロからのアドバイス :\nクレジットは使うためのものです。ロックされたボートやコースを選ぶと、価格を確認して購入できます。勝利済みのイベントでも再び獲得できます"),
'ko-kr':("크레딧. 크레딧은 돈입니다. 잠긴 보트, 트랙, 챔피언십을 선택하고 확인 버튼을 누르면 구입할 수 있습니다. 가격은 자물쇠에, 잔액은 화면 왼쪽 아래에 표시됩니다. 저절로 잠금 해제되는 것은 없으니 무엇을 먼저 살지 직접 결정하십시오. 게임의 특별 스킨은 특별한 목표를 달성하면 얻을 수 있으며, 일부 모드 보트의 스킨은 구매할 수 있습니다.",
 "크레딧 획득. 레이스에서는 상위 3명만 크레딧을 받습니다. 다른 이벤트와 챔피언십은 트로피에 따라 받습니다. 이미 우승한 이벤트에서도 다시 받을 수 있으니 원하는 순서로 자유롭게 플레이하십시오.",
 "위험이 클수록 보상도 큽니다. 프로와 베테랑 난이도는 더 많이 주지만 그만큼 어렵습니다.",
 "트로피와 크레딧은 상위 3명에게 주어집니다.",
 "고급 팁:\n크레딧은 쓰라고 있는 것입니다. 잠긴 보트나 트랙을 선택하면 가격을 보고 구입할 수 있습니다. 이미 우승한 이벤트에서도 다시 받을 수 있습니다."),
'zh-cht':("點數：點數就是您的錢。選擇鎖定的快艇、賽道或錦標賽，再按下確認按鈕即可取得；價格顯示在鎖頭上，餘額則在畫面左下角。沒有任何項目會自動解除鎖定，先取得什麼由您決定。遊戲的特殊外觀必須達成特殊目標；部分模組快艇的外觀可用點數取得。",
 "賺取點數：競速賽只有前 3 名能獲得點數。其他賽事與錦標賽則依獎盃給予點數。已經贏過的賽事也能再次獲得點數，您可以依照喜歡的方式與順序遊玩。",
 "風險越高，報酬越高：職業級與專家級難度給的點數較多，但也更困難。",
 "獎盃與點數頒給前 3 名。",
 "職業高手提示：\n點數是用來花的。選擇鎖定的快艇或賽道，即可查看價格並取得。已經贏過的賽事也能再次獲得點數。"),
}
INSANE={  # the fourth level: its name, and a line for the page about difficulty
'en-us':('Insane', '  Insane has the rivals of Expert, but your boat blows up if it touches a wall.'),
'pt-pt':('Insana', ' A Insana tem os rivais do Especialista, mas seu barco explode se encostar em uma parede.'),
'es-es':('Demencial', ' Demencial tiene los rivales de Experto, pero tu nave explota si toca una pared.'),
'fr-fr':('Dément', ' Dément reprend les rivaux du niveau Expert, mais votre bateau explose au moindre contact avec un mur.'),
'it-it':('Folle', ' Folle ha i rivali di Esperto, ma la tua imbarcazione esplode se tocca una parete.'),
'de-de':('Wahnsinn', ' Wahnsinn hat die Gegner von Experte, aber dein Boot explodiert, sobald es eine Wand berührt.'),
'ja-jp':('クレイジー', 'クレイジーのライバルはエキスパートと同じですが、壁に触れるとボートが爆発します。'),
'ko-kr':('광란', ' 광란은 베테랑과 같은 상대와 겨루지만, 벽에 닿으면 보트가 폭발합니다.'),
'zh-cht':('瘋狂', '瘋狂級的對手與專家級相同，但您的快艇一撞壁就會爆炸。'),
}
# What Reworked brings together, said once to each save (ht_native_menu.h): the heading, then one text per box. A box
# holds 5 lines of about 36 letters (6 of 46 in French and Portuguese; 6 of 24 in Japanese); more than that is cut off.
# The Chinese font of the game lacks some letters (碰牆購買質弊): those are silently left out.
W={
'en-us':('Reworked Mode',
 'Your progress is separate from Original and starts from zero. Win the achievements again.\nOnly the podium earns credits. Spend them on boats, tracks and upgrades.',
 'In the Garage, paint your boats, name them and upgrade each up to its limits.\nThe Rubber Ducky races too. Get boats made by the community in the launcher.',
 'On Insane, walls blow up your boat. Photo mode is in the pause menu.\nGraphics, controls and cheats: under Reworked. HD textures: in the launcher.'),
'pt-pt':('Modo Reworked',
 'Aqui seu progresso é separado do Original e começa do zero. As conquistas podem ser ganhas de novo.\nSó o pódio paga créditos. Gaste em barcos, pistas, campeonatos e melhorias.',
 'Na Garagem você pinta os barcos, escreve um nome no casco e melhora cada um até o limite dele.\nO Patinho de Borracha também corre. No launcher há mais barcos, feitos pela comunidade.',
 'Na dificuldade Insana, o barco explode ao encostar na parede. O modo fotografia fica na pausa.\nGráficos, controles e trapaças ficam em Reworked. As texturas em HD são baixadas no launcher.'),
'es-es':('Modo Reworked',
 'Tu progreso es aparte del Original y empieza de cero. Los logros se ganan de nuevo.\nSolo el podio da créditos para naves, pistas y mejoras.',
 'En el Garaje pintas las naves, les das nombre y las mejoras, cada una hasta su límite.\nEl patito de goma también corre. En el launcher hay naves de la comunidad.',
 'En Demencial, la nave explota al tocar una pared. En la pausa está el modo fotografía.\nGráficos, controles y trucos: en Reworked. Texturas HD: en el launcher.'),
'fr-fr':('Mode Reworked',
 "Votre progression est séparée du mode Original et repart de zéro, succès compris.\nSeul le podium rapporte des crédits. Dépensez-les en bateaux, circuits, championnats et améliorations.",
 "Dans le garage, peignez vos bateaux, nommez-les et améliorez chacun jusqu'à sa limite.\nLe Coin-Coin court aussi. Le launcher propose des bateaux de la communauté.",
 "En Dément, toucher un mur fait exploser le bateau. Le mode photo est dans le menu pause.\nGraphismes, commandes et triches : dans Reworked. Textures HD : dans le launcher."),
'it-it':('Modalità Reworked',
 "Progressi separati da Original e da zero, obiettivi compresi.\nSolo il podio dà crediti per tracciati, imbarcazioni e potenziamenti.",
 "Nel garage dipingi le imbarcazioni, dai loro un nome e le potenzi fino al limite.\nGareggia anche l'anatra di gomma. Nel launcher: imbarcazioni della comunità.",
 "Con Folle, toccare una parete fa esplodere l'imbarcazione. Modalità foto: nel menu di pausa.\nGrafica, comandi e trucchi: in Reworked. Texture HD: nel launcher."),
'de-de':('Reworked-Modus',
 "Dein Fortschritt ist von Original getrennt und beginnt bei null. Hol dir die Erfolge neu.\nNur das Podium bringt Credits für Boote, Strecken und Upgrades.",
 "In der Garage kannst du Boote lackieren, benennen und bis zu ihrem Limit verbessern.\nAuch die Gummiente fährt mit. Community-Boote gibt es im Launcher.",
 "Stufe Wahnsinn: Wände lassen dein Boot explodieren. Fotomodus: im Pausemenü.\nGrafik, Steuerung und Cheats: unter Reworked. HD-Texturen: im Launcher."),
'ja-jp':('Reworked モード',
 'オリジナルとは別に、実績も含めてゼロから始まります。\nクレジットは上位 3 名だけが獲得でき、ボート、コース、強化に使えます。',
 'ガレージでは、ボートの色や名前を変え、上限まで強化できます。\nラバー ダックもレースに参加できます。コミュニティ製のボートはランチャーにあります。',
 'クレイジーでは、壁に触れるとボートが爆発します。フォトモードはポーズ中に使えます。\n画質、操作、チートは Reworked に、HD テクスチャはランチャーにあります。'),
'ko-kr':('Reworked 모드',
 '진행 상황은 오리지널과 별개이며 도전 과제도 처음부터 시작합니다.\n크레딧은 상위 3명만 받으며 보트, 트랙, 업그레이드에 사용합니다.',
 '차고에서 보트를 칠하고, 이름을 쓰고, 한도까지 업그레이드할 수 있습니다.\n오리 보트도 레이스에 나갑니다. 커뮤니티가 만든 보트는 런처에 있습니다.',
 '광란에서는 벽에 닿으면 보트가 폭발합니다. 사진 모드는 일시 중지 메뉴에 있습니다.\n그래픽, 조작, 치트는 Reworked에, HD 텍스처는 런처에 있습니다.'),
'zh-cht':('Reworked 模式',
 '這裡的進度與原版分開，一切從零開始，成就也要重新取得。\n只有前 3 名能獲得點數，可用來取得快艇、賽道與升級。',
 '在車庫可以為快艇上色、寫上名字，並將每艘快艇升級到各自的上限。\n橡皮鴨也能參賽。啟動器裡還有社群製作的快艇。',
 '在瘋狂級難度，快艇一撞壁就會爆炸。拍照模式在暫停選單中。\n畫面、操控與秘技選項在 Reworked 中。HD 圖像可在啟動器下載。'),
}
def ending(text,last):  # the last sentence of the first paragraph says who is paid
    first,gap,rest=re.fullmatch(r'(.*?)(\n\s*\n)(.*)',text,re.S).groups()
    parts=re.split(r'((?<=[。！])\s*|(?<=\.)\s+)',first.rstrip())
    while parts and not parts[-1].strip(): parts.pop()
    cut=-1
    if re.search(r'\d\.$',''.join(parts[:-1]).rstrip()): cut=-3  # "3. er": the same sentence
    assert len(parts)>=3,first
    return ''.join(parts[:cut])+last+gap+rest
# Said once in Original: Reworked is there to try.
N={'en-us':('TRY REWORKED','Reworked is the new version of the game: garage, upgrades, paints and the Insane level.\nYour progress here stays as it is. To try it, choose Reworked in the launcher.'),
'pt-pt':('CONHEÇA O REWORKED','O Reworked é a nova versão do jogo: garagem, melhorias, pinturas e o nível Insano.\nSeu progresso aqui não muda. Para testar, escolha Reworked no launcher.'),
'es-es':('PRUEBA REWORKED','Reworked es la nueva versión del juego: garaje, mejoras, pinturas y el nivel Demencial.\nTu progreso aquí no cambia. Para probarla, elige Reworked en el launcher.'),
'fr-fr':('ESSAYEZ REWORKED','Reworked est la nouvelle version du jeu : garage, améliorations, peintures et niveau Dément.\nVotre progression ici ne change pas. Pour essayer, choisissez Reworked dans le launcher.'),
'it-it':('PROVA REWORKED','Reworked è la nuova versione del gioco: garage, potenziamenti, vernici e il livello Folle.\nI tuoi progressi qui non cambiano. Per provarla, scegli Reworked nel launcher.'),
'de-de':('TESTE REWORKED','Reworked ist die neue Version des Spiels: Garage, Upgrades, Lackierungen und die Stufe Wahnsinn.\nDein Fortschritt hier bleibt. Zum Testen im Launcher Reworked wählen.'),
'ja-jp':('Reworked モード','Reworked では、ガレージ、強化、ボートの色、クレイジーが使えます。\nオリジナルの進行はそのままです。ランチャーで Reworked を選択してください。'),
'ko-kr':('Reworked 모드','Reworked에서는 차고, 업그레이드, 보트 이름, 광란 난이도를 사용할 수 있습니다.\n오리지널의 진행 상황은 그대로입니다. 런처에서 Reworked를 선택하십시오.'),
'zh-cht':('Reworked 模式','Reworked 有車庫、快艇升級、上色與瘋狂級難度。\n原版的進度不會改變。請在啟動器選擇 Reworked。')}
# Split screen is of this machine: no Xbox LIVE and no console in the text.
S={'en-us':"SPLIT SCREEN.  Play with up to 4 players on the same screen, each with a controller.",
'pt-pt':"TELA DIVIDIDA. Jogue com até 4 jogadores na mesma tela, cada um com um controle.",
'es-es':"PANTALLA DIVIDIDA. Juega con hasta 4 jugadores en la misma pantalla, cada uno con un mando.",
'fr-fr':"ÉCRAN PARTAGÉ. Jouez jusqu'à 4 sur le même écran, chacun avec sa manette.",
'it-it':"SCHERMO SUDDIVISO. Fino a 4 giocatori possono giocare sullo stesso schermo, ognuno con un controller.",
'de-de':"SPLITSCREEN. Spiele mit bis zu 4 Spielern auf demselben Bildschirm, jeder mit einem Controller.",
'ja-jp':"分割画面 : 1 つの画面で最大 4 プレイヤーがプレイできます。各プレイヤーにコントローラーが必要です",
'ko-kr':"화면 분할. 한 화면에서 최대 4명까지 즐길 수 있습니다. 각자 컨트롤러가 필요합니다.",
'zh-cht':"分割畫面：最多 4 位玩家可以在同一個畫面進行遊戲，每位玩家需要一個控制器。"}
def local(text,split):  # up to 4 players, not 8
    first,gap,rest=re.fullmatch(r'(.*?)(\n\s*\n)(.*)',text.rstrip(),re.S).groups()
    assert first.count('8')==1,first
    return first.replace('8','4')+gap+re.split(r'\n\s*\n',rest)[0]+gap+split+'\n\t'
def game(locale):
    x=open(os.path.join(src,locale+'.resx'),encoding='utf-8-sig').read()
    d={k:html.unescape(v).replace('\r','') for k,v in re.findall(r'<data name="([^"]+)"[^>]*>\s*<value>(.*?)</value>',x,re.S)}
    if locale=='pt-pt':  # the port shows Brazilian Portuguese there
        for l in open(os.path.join(out,'pt-br-base.txt'),encoding='utf8'):
            k,t,v=l.rstrip('\n').partition('\t')
            if t: d[k]=v.replace('\\n','\n').replace('\\t','\t')
    return d
for loc,(row,champ,levels,boats,level,tip7,tip8,vector,dam,cut,u1,u2) in T.items():
    g=game(loc); o={'Option_Difficulty':row,'Common_DifficultyI':INSANE[loc][0].upper()}
    for k,v in g.items():
        m=re.fullmatch(r'Option_Championship_Champ([ABC])\d+_Info',k)
        if m:
            rest=re.split(r'(?<=[.。，])\s*',v.strip(),maxsplit=1)[1]
            o[k]=champ.format(levels['CBA'.index(m[1])])+('' if champ[-1]=='。' else '。' if loc=='ja-jp' else ' ')+rest
    types=re.split(r'\n\s*\n|\n\t\n',g['HowToPlayBoats_001'].strip())[-1].strip()
    assert len(types)>60 and types!=g['HowToPlayBoats_001'].strip(),loc
    o['HowToPlayBoats_001']=boats+'\n\n'+level+INSANE[loc][1]+'\n\n'+types
    o.update(ProTip_007=tip7,ProTip_008=tip8,BoatBody_Vector_Info=vector,BoatBody_Dam_Info=dam,BoatBody_Cutthroat_Info=cut,Unlock_Thresher=u1,Unlock_Cutthroat=u2)
    buy,earn,risk,podium,tip11=C[loc]
    o.update(HowToPlayUnlocking_001='\n\t\n'.join((buy,earn,risk))+'\n\t',HowToPlaySP_001=ending(g['HowToPlaySP_001'],podium),
             HowToPlayMP_001=local(ending(g['HowToPlayMP_001'],podium),S[loc]),ProTip_011=tip11)
    duck=g['BoatBody_RubberDucky_Info']; line=next(x for x in (' online',' en línea',' en ligne','オンラインで','온라인에서 ','在線上多人遊戲中') if x in duck)
    o['BoatBody_RubberDucky_Info']=duck.replace(line,'')  # it races like the others here (ht_reworked.h)
    for i,text in enumerate(W[loc][1:],1): o[f'Reworked_Word_{i}_Title']=f'{W[loc][0]} ({i}/{len(W[loc])-1})'; o[f'Reworked_Word_{i}']=text
    old=set(''.join(g.values()))|set(''.join(o.values())); new=set(''.join(N[loc]))-old-set('\n'); assert not new,(loc,new)  # a letter its font may not have
    o['Reworked_Try_Title'],o['Reworked_Try']=N[loc]
    miss=[k for k in o if k not in g and k not in ('Option_Difficulty','Common_DifficultyI') and not k.startswith(('Reworked_Word_','Reworked_Try'))]; assert not miss,(loc,miss)
    if loc=='zh-cht': gone=set(''.join(o.values()))&set('碰牆購買質弊'); assert not gone,gone  # seen missing in its font
    with open(os.path.join(out,f'reworked-{loc}.txt'),'w',encoding='utf8',newline='\n') as f:
        f.write('# Texts of Reworked: key<TAB>value. Made by tools/reworked/make_texts.py.\n')
        for k,v in o.items(): f.write(k+'\t'+v.replace('\n','\\n').replace('\t','\\t')+'\n')
    print(loc,len(o),*(re.split(r'\n\s*\n',o[k])[0] for k in ('HowToPlaySP_001','HowToPlayMP_001')),sep='\n  ')
