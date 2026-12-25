import numpy as np, onnxruntime as ort, yaml, os, json, sys
E=os.path.expanduser('~/mnt/SS/synths/SynthV3/Experiments/Exp017/')
cfg=yaml.safe_load(open(E+'config.yaml')); frames=cfg['frames']; names=[p for f in frames for p in f['params']]
assert len(names)==70
so=ort.SessionOptions(); so.intra_op_num_threads=4; so.log_severity_level=3
S={f['name']:ort.InferenceSession(E+f"exports/model011_{f['name']}.onnx",so,providers=['CPUExecutionProvider']) for f in frames}
D=ort.InferenceSession(E+'exports/model012_door.onnx',so,providers=['CPUExecutionProvider'])
raw=open('d.bin','rb').read(); o=0; R=[]
while o<len(raw):
    p=np.frombuffer(raw,np.float32,81,o); o+=324; h=np.frombuffer(raw,np.int32,4,o); o+=16; T=h[2]
    def rd():
        global o
        a=np.frombuffer(raw,np.float32,128*T,o).reshape(128,T); o+=512*T; return a
    r=dict(p=p[:70],b=p[70:]>.5,n=h[0],on=h[1],mel=rd(),bug=rd(),fr={})
    for k in range(12):
        if h[3]>>k&1: r['fr'][k]=rd()
    R.append(r)
print('ornek',len(R))
def act(r,i):
    n=frames[i]['name']; b=r['b']; c=4-b[3:7].sum()
    return {'osc_a':1,'env1':1,'osc_b':not b[0],'env2':not b[0],'noise':not b[1],'filter':not b[2],'reverb':not b[7],'delay':not b[8]}.get(n, None) if not n.startswith('lfo') else c>=int(n[3])
off=np.cumsum([0]+[len(f['params']) for f in frames])
def run(i,m,h,pp):
    x={'mel_full':m[None,None],'mel_prev':h[None,None]}
    if i: x['prev_params']=pp[None,:off[i]].astype(np.float32)
    return S[frames[i]['name']].run(None,x)[0][0]
def pad(a,T): return np.pad(a,((0,0),(0,T-a.shape[1]))) if T>a.shape[1] else a
rng=np.random.default_rng(0)
P={k:np.full((len(R),70),np.nan) for k in ['oracle','oracle_pad','nohint','plugin_fix','plugin_ship']}
G=np.array([r['p'] for r in R]); A=np.array([[bool(act(r,i)) for i in range(12)] for r in R])
door={}
for key in ['mel','bug']:
    bp=[];lc=[]
    for r in R:
        a,l=D.run(None,{'mel_full':r[key][None]}); bp.append(a[0]>.5); lc.append(l[0].argmax())
    door[key]=(np.array(bp),np.array(lc))
Tb=max(r['mel'].shape[1] for r in R)
for j,r in enumerate(R):
    gp=np.concatenate([r['p'][off[i]:off[i+1]]*A[j,i] for i in range(12)])
    Z=np.zeros_like(r['mel'])
    for i in range(12):
        if not A[j,i]: continue
        s=slice(off[i],off[i+1]); h=r['fr'].get(i,Z)
        P['oracle'][j,s]=run(i,r['mel'],h,gp); P['nohint'][j,s]=run(i,r['mel'],Z,gp)
        P['oracle_pad'][j,s]=run(i,pad(r['mel'],Tb),pad(h,Tb),gp)
    for key,out in [('mel','plugin_fix'),('bug','plugin_ship')]:
        b,l=door[key][0][j],door[key][1][j]; pp=np.zeros(70); m=r[key]
        da=[1,not b[0],not b[1],not b[2],1,not b[0]]+[l>=k for k in(1,2,3,4)]+[not b[3],not b[4]]
        for i in range(12):
            s=slice(off[i],off[i+1]); y=run(i,m,Z,pp); P[out][j,s]=y
            if da[i]: pp[s]=y
        # env2 pluginde her zaman calisiyor
np.savez('res.npz',G=G,A=A,off=off,names=names,**P,B=np.array([r['b'] for r in R]),N=np.array([[r['n'],r['on']] for r in R]),db=door['mel'][0],dl=door['mel'][1],dbb=door['bug'][0],dlb=door['bug'][1])
