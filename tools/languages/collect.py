"""collect.py [name]: the English of every text of the port that goes through Tr, TR, Say, In, T or GameText, by file, and of the
tables {"pt", "en", "es"}. What has no line in port.txt is shown in English in the languages added to the three first."""
import re,glob,sys
S=r'((?:"(?:[^"\\]|\\.)*"\s*)+)'
def text(m): return ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"',m))
def collect(root='app/src'):
    out={}
    for f in sorted(glob.glob(root+'/*.h')+glob.glob(root+'/*.cpp')):
        t=open(f,encoding='utf8').read(); name=f.replace('\\','/').split('/')[-1]
        for m in re.finditer(r'(?:\b(?:Tr|TR|Say|say|In|T|tr|ui|Text|text)\(|\{)\s*(?:"[a-zA-Z0-9_./-]*",\s*)?'+S+r',\s*'+S+r',\s*'+S,t):
            e=text(m[2]).split('###')[0].split('##')[0].strip()
            if re.search('[A-Za-z]{2}',e): out.setdefault(e,name)
    return out
if __name__=='__main__':
    have={l.split('|')[0].rstrip('\n') for l in open('tools/languages/port.txt',encoding='utf8')}
    by={}
    for e,f in collect().items(): by.setdefault(f,[]).append(e)
    for f,l in by.items():
        new=[e for e in l if e not in have]
        print(f,len(l),'texts,',len(new),'without a line,',sum(map(len,new)),'letters')
        if len(sys.argv)>1 and sys.argv[1] in f: print('\n'.join(new))
