import numpy as np, subprocess, time
z=np.load('res.npz'); G,B,N=z['G'],z['B'].astype(np.float32),z['N'].astype(np.float32); n=len(G)
rng=np.random.default_rng(1); M=np.arange(150)
def byp(d,l):
    o=np.ones((n,11),np.float32); o[:,0]=d[:,0];o[:,1]=d[:,1];o[:,2]=d[:,2];o[:,7]=d[:,3];o[:,8]=d[:,4];o[:,9]=0;o[:,10]=d[:,0]
    for k in range(4): o[:,3+k]=(l<k+1)
    return o
def go(p,b,idx,ev=0):
    x=np.concatenate([G[idx],B[idx],N[idx],np.nan_to_num(p[idx]),b[idx]],1).astype(np.float32); x.tofile('q.bin')
    t=time.time(); subprocess.run(['./ev','dist','q.bin','w.bin']+([str(ev)] if ev else []),check=True); r=np.fromfile('w.bin',np.float32).reshape(-1,3); return r,time.time()-t
perm=(np.arange(n)+211)%n
mean=np.tile(G.mean(0),(n,1)); mb=np.tile(np.array([0,1,1,1,1,1,1,1,1,0,0],np.float32),(n,1)); mb[:,0]=1; mb[:,10]=1
C={'ayni patch (olcum tabani)':(G,B),'plugin bugunku hali':(z['plugin_ship'],byp(z['dbb'],z['dlb'])),'mel hatasi duzeltilmis':(z['plugin_fix'],byp(z['db'],z['dl'])),'rastgele patch':(G[perm],B[perm]),'sabit ortalama patch':(mean,mb)}
for k,(p,b) in C.items():
    r,t=go(p,b,M); print(f"{k:28s} log-mel fark ort {r[:,0].mean():.2f} dB medyan {np.median(r[:,0]):.2f}  ({t:.0f}s)",flush=True)
I=np.arange(16)
for k in ['mel hatasi duzeltilmis','rastgele patch']:
    for ev in (100,400):
        r,t=go(*C[k],I,ev); print(f"arama {ev} deneme, baslangic={k}: {r[:,0].mean():.2f} -> {r[:,1].mean():.2f} dB ({t:.0f}s / 16 ses, 4 cekirdek)",flush=True)
