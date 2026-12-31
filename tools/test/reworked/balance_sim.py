"""How long the economy of Reworked takes for players who buy in different orders. The same sums as ht_wallet.h and
ht_upgrades.h (economy_test.cpp checks those). python balance_sim.py"""
import math,re,itertools,os
rows=[(k,n,int(l)) for k,n,l in re.findall(r'\{"(\w+)", "([^"]+)", (\d+)\}',open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'levels.inc')).read())]
race={n:l for k,n,l in rows if k=='Race'}
def base(l): return 0 if l<=0 else max(100,int(6*math.sqrt(l)/50+.5)*50)
def price(k,n,l):
    if l<=0: return 0
    part=40 if k=='TimeTrial' else {'C':30,'B':40,'A':50}[n[-1]] if k=='Slalom' else 0
    return base(l) if not part else max(100,(max(200,base(race[n.split(':')[0]]))*part//100+25)//50*50)
SEC={"Area51":140.7,"Asgard":140.6,"Babylon":126.2,"City":98.0,"Hydroelectric":136.4,"Sewers":172.2,"Stadium":146.0,"Tropical":203.3}
PAY={'Novato':(300,225,150),'Profissional':(450,350,225),'Especialista':(650,500,325)}
def pay(level,place,track): return max(25,int(PAY[level][place]*min(1.45,max(.65,SEC[track]/145))/25+.5)*25)
COST=[25,50,50,75,100,100,150,200,225,275]; BOAT=sum(sum(COST[:n]) for n in (10,10,5,3,6))  # the limits: 100, 100, 75, 65, nitro 80
items=[(k,n,price(k,n,l),l) for k,n,l in rows if l>0]
def total(kind): return sum(p for k,n,p,l in items if k in kind)
def run(level,place,order):
    """order: function that sorts what is still to buy; races on the owned tracks in turn"""
    left=order(items); owned=['Hydroelectric']; money=races=secs=0; first=None; wait=longest=0; marks={}
    turn=0
    while left:
        t=owned[turn%len(owned)]; turn+=1
        money+=pay(level,place,t); races+=1; secs+=SEC[t]; wait+=1
        while left and money>=left[0][2]:
            k,n,p,l=left.pop(0); money-=p; first=first or races; longest=max(longest,wait); wait=0
            if k=='Race': owned.append(n)
            for m,kinds in (('mapas',('Race',)),('barcos',('Body',)),('tudo',None)):
                if m not in marks and not any(kinds is None or i[0] in kinds for i in left): marks[m]=races
    return first,longest,marks,secs/3600
key=lambda i:(i[2],i[3])
ORD={'mapas primeiro':lambda it:sorted(it,key=lambda i:({'Race':0,'Body':1}.get(i[0],2),)+key(i)),
     'barcos primeiro':lambda it:sorted(it,key=lambda i:({'Body':0,'Race':1}.get(i[0],2),)+key(i)),
     'o mais barato':lambda it:sorted(it,key=key)}
if __name__=='__main__':
    for k,n,p,l in sorted(items): print(f'{k:12s} {n:24s} {base(l):5d} -> {p}')
    print('total',sum(i[2] for i in items),'mapas (so corrida)',total(('Race',)),'modos',total(('Slalom','TimeTrial')),'barcos',total(('Body',)),'campeonatos',total(('Championship',)))
    for t in race: print(t,'mapa inteiro',sum(p for k,n,p,l in items if n.split(':')[0]==t),'ouro N/P/E',[pay(L,0,t) for L in PAY],'por minuto (Prof.)',round(pay('Profissional',0,t)/SEC[t]*60))
    for L in PAY:
        for place in (0,2):
            for o,f in ORD.items(): r=run(L,place,f); print(f'{L:12s} lugar {place+1} {o:16s} 1a compra {r[0]}, maior espera {r[1]}, {r[2]}, {r[3]:.1f} h na agua')
    print('um barco completo',BOAT,'=',[round(BOAT/PAY[L][0],1) for L in PAY],'vitorias')
