# order.py OUT "LOG=BUILD".. : functions by how much of each core's time they take, from the logs' samples (where 0/1/2 and in step), the console's counted ten times.  The graphics side's
# first (the core that is full), then the drawing's, then the game's
import re,sys,bisect,collections
tot=[collections.Counter() for _ in range(3)]; size={}
def syms(b):
    S=[]
    for l in open('nm_%s.txt'%b):
        p=l.split()
        if len(p)==4 and p[2] in 'tT': S.append((int(p[0],16),int(p[1],16),p[3]))
    S.sort(); return S,[s[0] for s in S]
C={}
for a in sys.argv[2:]:
    log,b=a.rsplit('=',1); f=1
    if b[-1]=='!': b=b[:-1]; f=10
    if b not in C: C[b]=syms(b)
    S,A=C[b]; c=[collections.Counter() for _ in range(3)]; room='?'
    for l in open(log,errors='replace'):
        if 'the log ends here' in l: break
        m=re.search(r'where (\d): (\d+) looks, \d+ lost: (.*)',l)
        if not m: continue
        for x,y,n in re.findall(r'([0-9a-f]+)<([0-9a-f]+):(\d+)',m[3]):
            for v,w in ((x,1),(y,.3)):   # (the caller runs on after the call)
                i=bisect.bisect_right(A,int(v,16))-1
                if i>=0 and int(v,16)<S[i][0]+S[i][1]: c[int(m[1])][S[i][2]]+=int(n)*w; size[S[i][2]]=S[i][1]
    for k in range(3):
        t=sum(c[k].values()) or 1
        for n,v in c[k].items(): tot[k][n]+=f*v/t
seen=set(); out=[]; 
for k in (1,2,0):
    T=sum(tot[k].values()); acc=0; z=0; m=0
    for n,v in tot[k].most_common():
        if n in seen: continue
        if v/T<2e-5: break
        seen.add(n); out.append(n); acc+=v; z+=size[n]; m+=1
    print('core',k,m,'functions',z>>10,'KiB, %.1f %% of its time'%(100*acc/T))
open(sys.argv[1],'w').write('\n'.join(out)+'\n')
