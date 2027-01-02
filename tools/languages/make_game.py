"""make_game.py <Strings folder of the untouched game> <Strings folder of the DLC>: writes translations/game-<locale>.txt and
reworked-<locale>.txt and port-<locale>.txt of the languages the game never had, from game.txt, voices.txt, reworked.txt and port.txt."""
import html,pathlib,re,sys
here=pathlib.Path(__file__).parent; out=here.parent.parent/'translations'
LOCALES=('ru-ru','pl-pl','tr-tr','zh-chs')
def read(p):
    t=pathlib.Path(p).read_text(encoding='utf-8-sig')
    return {k:html.unescape(x).replace('\r','').replace('\t','\\t').replace('\n','\\n') for k,x in re.findall(r'(?s)<data name="([^"]*)".*?<value>(.*?)</value>',t)}
def rows(name): return [l.split('|') for l in (here/name).read_text(encoding='utf-8').splitlines() if l and l[0]!='#']
names=[l.split('\t') for l in (here/'game_letters.txt').read_text(encoding='utf-8').splitlines() if l[0]!='#']
def port():  # also alone: make_game.py port
    for i,locale in enumerate(LOCALES+('de-de','fr-fr','it-it','ja-jp','ko-kr','zh-cht')):
        lines=[f'{r[0]}\t{r[i+1]}' for r in rows('port.txt')]
        lines=[f'# {c}' for l,c in names+[('zh-chs',''.join(sorted({c for c in (out/'game-zh-chs.txt').read_text(encoding='utf-8') if ord(c)>=0x2000})))] if l==locale]+lines  # read only as letters, by the fonts of the launcher
        (out/f'port-{locale}.txt').write_text('# Menus of the port: English<TAB>text. Made by tools/languages/make_game.py.\n'+'\n'.join(lines)+'\n',encoding='utf-8',newline='\n')
port()
if sys.argv[1:]==['port']: sys.exit()
english={**read(pathlib.Path(sys.argv[1])/'en-us.resx'),**read(pathlib.Path(sys.argv[2])/'en-us.resx')}
game={r[0]:r[1:] for r in rows('game.txt')}
same={english[k]:v for k,v in game.items() if k in english}  # another key with the same words
norm=lambda s:' '.join(s.split())
voices={norm(e):r[1:] for r in rows('voices.txt') for e in r[0].split(';;')}
RACE=('Гонка','Wyścig','Yarış','竞速'); RING=('Мастер ворот','Mistrz bramek','Kapı Ustası','过门大师'); GAUNT=('Полоса препятствий','Tor przeszkód','Engel Parkuru','障碍挑战')
MODE={'Race':RACE,'Ring Master':RING,'Gauntlet':GAUNT}
LEVEL={'Novice':('новичок','nowicjusz','Acemi','新手'),'Pro':('профи','zawodowiec','Profesyonel','专业'),'Expert':('эксперт','ekspert','Uzman','专家')}
T=[ # pattern, texts; {0} {1} {2} are its groups, a mode or a level is translated
 (r'Congratulations, you have completed the (.+) Championship[!.]','Поздравляем, вы прошли чемпионат {0}!|Gratulacje, ukończyłeś Mistrzostwa {0}!|Tebrikler, {0} Şampiyonasını tamamladınız!|恭喜，您已完成 {0} 锦标赛！'),
 (r'Round (\d+/\d+)\\n(.+)\\n(Race|Ring Master|Gauntlet)','Этап {0}\\n{1}\\n{2}|Runda {0}\\n{1}\\n{2}|Tur {0}\\n{1}\\n{2}|第 {0} 轮\\n{1}\\n{2}'),
 (r'Earn ([\d,]+) credits to unlock this (?:boat|Race event|Gauntlet event|Ring Master Course|Championship)\.','Заработайте кредитов: {0}, чтобы открыть.|Zdobądź kredyty: {0}, aby odblokować.|Açmak için {0} kredi kazanın.|赚取 {0} 点数即可解锁。'),
 (r'([\d,]+)\\nCREDITS\.?','{0}\\nКРЕДИТОВ|{0}\\nKREDYTÓW|{0}\\nKREDİ|{0}\\n点数'),
 (r'SPECIAL','ОСОБАЯ|SPECJALNE|ÖZEL|特别'),
 (r'You unlocked a new boat skin for\\n(.+)!','Открыта новая раскраска для\\n{0}!|Nowe malowanie dla\\n{0}!|{0} için\\nyeni bir boya açtınız!|您解锁了新的涂装：\\n{0}！'),
 (r'Earn Gold with this boat in the (.+?) (Novice|Pro|Expert) Ring Master event(?: event)? to unlock this skin\.','Возьмите золото на этой лодке: {0}, «Мастер ворот», уровень {1}.|Zdobądź złoto tą łodzią: {0}, Mistrz bramek, poziom {1}.|Bu tekneyle altın kazanın: {0}, Kapı Ustası, {1}.|使用此船在 {0} 过门大师（{1}）中赢得金牌即可解锁。'),
 (r'Earn Gold with this boat in the (.+?) (Race|Ring Master|Gauntlet) event to unlock this skin\.','Возьмите золото на этой лодке: {0}, «{1}».|Zdobądź złoto tą łodzią: {0}, {1}.|Bu tekneyle altın kazanın: {0}, {1}.|使用此船在 {0} {1}中赢得金牌即可解锁。'),
 (r'Earn Gold with this boat in an Xbox LIVE multiplayer Race in (.+) to unlock this skin\.','Возьмите золото на этой лодке в гонке: {0}.|Zdobądź złoto tą łodzią w wyścigu: {0}.|Bu tekneyle yarışta altın kazanın: {0}.|使用此船在 {0} 竞速中赢得金牌即可解锁。'),
 (r'Find all the hidden packages in (.+) to unlock this skin\.','Найдите все тайники на трассе {0}.|Znajdź wszystkie ukryte paczki na trasie {0}.|{0} parkurundaki tüm gizli paketleri bulun.|找到 {0} 的所有隐藏包裹即可解锁。'),
 (r'(.+?) (Novice|Pro|Expert) Course\\nis now available in Ring Master mode\.','{0} ({1})\\nоткрыта в режиме «Мастер ворот».|{0} ({1})\\ndostępna w trybie Mistrz bramek.|{0} ({1})\\nartık Kapı Ustası modunda.|{0}（{1}）\\n现已在过门大师模式中开放。'),
 (r'(.+)\\nis now available in (Race|Gauntlet) mode\.','{0}\\nоткрыта в режиме «{1}».|{0}\\ndostępna w trybie {1}.|{0}\\nartık {1} modunda.|{0}\\n现已在{1}模式中开放。'),
 (r'The (.+) Championship\\nis now available to play in Championship mode\.','Чемпионат {0}\\nоткрыт.|Mistrzostwa {0}\\nsą już dostępne.|{0} Şampiyonası\\nartık oynanabilir.|{0} 锦标赛\\n现已开放。'),
 (r'(.+?)(?: (Novice|Pro|Expert) Course)? -- exclusively for owners of the Tempest Pack full version!','{0}: только для владельцев полной версии Tempest Pack!|{0}: tylko dla posiadaczy pełnej wersji Tempest Pack!|{0}: yalnızca Tempest Pack tam sürüm sahipleri için!|{0}：仅限 Tempest Pack 完整版用户！'),
 (r'(\d+)(?:st|nd|rd|th)','{0}-й|{0}.|{0}.|第 {0}'),
 (r'(\d+)(?:st|nd|rd|th) Place!','{0}-е место!|{0}. miejsce!|{0}. sıra!|第 {0} 名！'),
 (r'This is a highly modified version of (.+)\.','Сильно переделанная версия {0}.|Mocno zmodyfikowana wersja {0}.|{0} teknesinin baştan aşağı değiştirilmiş hâli.|{0} 的深度改装版。'),
]
CLASS={'Novice':('Только лодки новичка.','Tylko łodzie nowicjuszy.','Yalnızca Acemi tekneleri.','仅限新手船只。'),'Pro':('Только лодки профи.','Tylko łodzie zawodowców.','Yalnızca Profesyonel tekneler.','仅限专业船只。'),'Expert':('Только лодки эксперта.','Tylko łodzie ekspertów.','Yalnızca Uzman tekneleri.','仅限专家船只。')}
ANY=('Уровень: {}. Любая лодка.','Poziom: {}. Dowolna łódź.','Düzey: {}. Her tekne.','级别：{}。任何船只。')
KIND={'':('','','',''),', all Races':(', все - гонки',', same wyścigi',', hepsi Yarış','，全部为竞速'),', all Ring Master':(', все - «Мастер ворот»',', same Mistrz bramek',', hepsi Kapı Ustası','，全部为过门大师'),', all Gauntlet':(', все - «Полоса препятствий»',', same Tory przeszkód',', hepsi Engel Parkuru','，全部为障碍挑战'),', all circuit tracks':(', все - кольцевые',', same pętle',', hepsi kapalı parkur','，全部为环形赛道'),', all point to point tracks':(', все - от точки до точки',', same trasy z punktu do punktu',', hepsi noktadan noktaya','，全部为点对点赛道')}
COUNT=('Заездов: {}{}.','Zawody: {}{}.','{} etkinlik{}.','共 {} 场赛事{}。')
def text(key,e,i):
    if key in game: return game[key][i]
    if key.startswith('Copilot') and norm(e) in voices: return voices[norm(e)][i]
    if m:=re.fullmatch(r'Open to (\w+) boats only\.  (\d+) events(.*)\. ?',e): return CLASS[m[1]][i]+('' if i==3 else ' ')+COUNT[i].format(m[2],KIND[m[3]][i])
    for pattern,texts in T:
        if m:=re.fullmatch(pattern,e.strip()):
            own=[(MODE.get(g) or LEVEL.get(g) or [g]*4)[i] if g else '' for g in m.groups()]
            return texts.split('|')[i].format(*own)
escape=lambda s:s.replace('&','&amp;').replace('<','&lt;')
first=text
def text(key,e,i):
    t=first(key,e,i)
    return same[e][i] if t is None and e in same else t
missing=[k for k,e in english.items() if text(k,e,0) is None]
own={r[0]:r[1:] for r in rows('reworked.txt')}
base=dict(l.split('\t',1) for l in (out/'reworked-en-us.txt').read_text(encoding='utf-8').splitlines() if l and l[0]!='#')
for i,locale in enumerate(LOCALES):
    lines=[f'{k}\t{escape(t)}' for k,e in english.items() if (t:=text(k,e,i)) is not None]
    (out/f'game-{locale}.txt').write_text('# Texts of the game in a language it never had: key<TAB>value. Made by tools/languages/make_game.py.\n'+'\n'.join(lines)+'\n',encoding='utf-8',newline='\n')
    mine=[]
    for k,e in base.items():
        if k in own: mine.append(f'{k}\t{escape(own[k][i])}'); continue
        m=re.fullmatch(r'Level: (\w+)\. Any boat\. (\d+) events(.*)\.',e)
        if not m: print('no text',k); continue
        mine.append(f'{k}\t'+ANY[i].format(LEVEL[m[1]][i])+('' if i==3 else ' ')+COUNT[i].format(m[2],KIND[m[3]][i]))
    (out/f'reworked-{locale}.txt').write_text('# Texts of Reworked: key<TAB>value. Made by tools/languages/make_game.py.\n'+'\n'.join(mine)+'\n',encoding='utf-8',newline='\n')
    print(locale,len(lines),'of',len(english),'+',len(mine),'of',len(base))
if '-v' in sys.argv: print('\n'.join(f'{k}|{english[k]}' for k in missing))
