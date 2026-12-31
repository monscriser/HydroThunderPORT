import re
TOK=re.compile(r'//[^\n]*|/\*.*?\*/|(?P<n>\n)|(?P<t>"[^"\n]*"|\d+\.\d*(?:[eE][-+]?\d+)?[fFhH]?|\.\d+(?:[eE][-+]?\d+)?[fFhH]?|\d+[a-zA-Z0-9]*|[A-Za-z_]\w*|##|[-+*/%<>=!&|^]=|&&|\|\||\+\+|--|<<|>>|::|\S)',re.S)
def toks(line): return [m.group('t') for m in TOK.finditer(line) if m.group('t')]
def pre(src,defs):
    M={k:(None,toks(v)) for k,v in defs.items()}; out=[]; st=[]
    src=re.sub(r'/\*.*?\*/',' ',src.replace('\r',''),flags=re.S); src=re.sub(r'\\\n',' ',src)
    def ev(e):
        e=re.sub(r'defined\s*\(?\s*(\w+)\s*\)?',lambda m:str(int(m.group(1) in M)),e); e=re.sub(r'//.*','',e)
        e=e.replace('||',' or ').replace('&&',' and ').replace('!',' not '); return bool(eval(re.sub(r'[A-Za-z_]\w*',lambda m:m.group(0) if m.group(0) in('or','and','not') else '0',e)))
    def ex(ts,no=()):
        r=[];i=0
        while i<len(ts):
            t=ts[i]
            if t in M and t not in no and M[t][0] is None: r+=ex(M[t][1],no+(t,))
            else: r.append(t)
            i+=1
        return r
    for line in src.split('\n'):
        s=line.strip()
        if s.startswith('#'):
            m=re.match(r'#\s*(\w+)\s*(.*)',s); d,a=m.group(1),m.group(2); on=all(x[0] for x in st)
            if d in('ifdef','ifndef'): v=(a.split()[0] in M)==(d=='ifdef'); st.append([v,v])
            elif d=='if': v=on and ev(a); st.append([v,v])
            elif d=='elif': v=(not st[-1][1]) and ev(a); st[-1]=[v,v or st[-1][1]]
            elif d=='else': st[-1]=[not st[-1][1],True]
            elif d=='endif': st.pop()
            elif on and d=='define':
                m=re.match(r'(\w+)\s*(.*)',a); M[m.group(1)]=(None,toks(m.group(2)))
            elif on and d=='undef': M.pop(a.split()[0],None)
            continue
        if all(x[0] for x in st): out+=toks(line)
    out=ex(out); o='';dep=0;fresh=True
    par=0
    for t in out:
        par+=(t=='(')-(t==')')
        if t=='{':
            if fresh: o+='    '*dep
            o+='\n'+'    '*dep+'{\n'; dep+=1; fresh=True
        elif t=='}':
            dep-=1
            if not fresh:o+='\n'
            o+='    '*dep+'}\n'; fresh=True
        else:
            if fresh:o+='    '*dep
            fresh=False
            if t==';' and par==0: o+=';\n'; fresh=True
            else: o+=t+' '
    return o
