import sys,csv;sys.path[:0]=['.','auditoria']
from pairs import sheet
if __name__=='__main__':
    m=set(open('deck/geral.txt').read().split())|{l.split()[0] for l in open('deck/list-deck.txt') if l.strip()};s=set();V=[]
    for r in csv.reader(open('auditoria/jogo.csv',newline='')):
        if r[5]=='1' and r[1] in('bc1','bc3','argb') and r[0] not in m and r[4] not in s:s.add(r[4]);V.append((r[0],r[1],r[4]))
    V.sort();print(len(V));c=112
    for i in range(0,len(V),c):sheet(V[i:i+c],f'deck/v{i//c}.png',130,7,'pack-v2')
