import json, sys, collections
def load(f): return [json.loads(l) for l in open(f)]
def classify(msgs, nC=45):
    ep={}
    for m in msgs[nC:]:
        if m['name']=='endstop_home' and m['params']['trsync_oid']!=0: ep[m['params']['oid']]=m['params']['trsync_oid']
    out=collections.OrderedDict()
    for i,m in enumerate(msgs):
        n=m['name']; p=m['params']
        if i<nC: c='C'
        elif n in('queue_step','set_next_step_dir','reset_step_clock'): c='S'
        elif n in('trsync_start','trsync_set_timeout','trsync_trigger'): c='T%d'%p['oid']
        elif n=='stepper_stop_on_trigger': c='T%d'%p['trsync_oid']
        elif n=='endstop_home': c='T%d'%ep[p['oid']]
        else: c='D%d'%p['oid']
        out.setdefault(c,[]).append(m['raw'])
    return out
a=classify(load(sys.argv[1])); b=classify(load(sys.argv[2]))
print(sys.argv[1],sys.argv[2],'classes',len(a),len(b),'total',sum(map(len,a.values())),sum(map(len,b.values())))
bad=0
for k in sorted(set(a)|set(b)):
    x=a.get(k,[]); y=b.get(k,[])
    d=sum(1 for i in range(min(len(x),len(y))) if x[i]!=y[i])+abs(len(x)-len(y))
    if d: bad+=1; print(' DIFF',k,len(x),len(y),d)
print(' classes differing:',bad, ' sizes', {k:len(v) for k,v in a.items()})
