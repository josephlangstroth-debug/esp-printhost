import sys, collections
def kv(l):
    p=l.split(); return p[0], dict(x.split('=',1) for x in p[1:])
def classify(L, nC=45):
    ep={}
    for l in L[nC:]:
        n,a=kv(l)
        if n=='endstop_home' and a['trsync_oid']!='0': ep[a['oid']]=a['trsync_oid']
    out=collections.OrderedDict()
    for i,l in enumerate(L):
        n,a=kv(l)
        if i<nC: c='C'
        elif n in('queue_step','set_next_step_dir','reset_step_clock'): c='S'
        elif n in('trsync_start','trsync_set_timeout','trsync_trigger'): c='T'+a['oid']
        elif n=='stepper_stop_on_trigger': c='T'+a['trsync_oid']
        elif n=='endstop_home': c='T'+ep.get(a['oid'],'?')
        else: c='D'+a['oid']
        out.setdefault(c,[]).append(l)
    return out
def load(f): return [l.rstrip('\n') for l in open(f)]
def cmp(fa,fb):
    a=classify(load(fa)); b=classify(load(fb))
    tot=0; det=[]
    for k in sorted(set(a)|set(b)):
        x=a.get(k,[]); y=b.get(k,[])
        d=sum(1 for i in range(min(len(x),len(y))) if x[i]!=y[i])+abs(len(x)-len(y)); tot+=d
        if d: det.append((k,len(x),len(y),d))
    return tot,det
if __name__=='__main__':
    t,d=cmp(sys.argv[1],sys.argv[2]); print(sys.argv[1].split('/')[-1],'vs',sys.argv[2].split('/')[-1],'class-line differences',t,d)
