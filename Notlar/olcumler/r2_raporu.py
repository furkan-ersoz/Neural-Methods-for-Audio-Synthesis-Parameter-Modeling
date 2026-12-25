import numpy as np, json, os
z=np.load('res.npz'); G,A,off=z['G'],z['A'],z['off']; names=z['names']
rep=json.load(open(os.path.expanduser('~/mnt/SS/synths/SynthV3/Experiments/Exp017/logs/eval_results.json')))['frames']
K=['oracle','oracle_pad','nohint','plugin_fix','plugin_ship']
print(f"{'param':22s} n   var    rapor  | R2: rapor  "+'  '.join(k[:11] for k in K)); agg={k:[] for k in ['rep']+K}
for i in range(12):
    f=names[off[i]].rsplit('_',1)[0]
    for k in range(off[i],off[i+1]):
        m=A[:,i]; g=G[m,k]; v=g.var(); nm=str(names[k]); r=next(d['mse_per_param'][nm] for d in rep.values() if nm in d['mse_per_param'])
        if v<1e-9: print(f"{nm:22s} {m.sum():3d} SABIT  {r:.4f}"); continue
        ys=[1-((z[q][m,k]-g)**2).mean()/v for q in K]; agg['rep'].append(1-r/v)
        for q,y in zip(K,ys): agg[q].append(y)
        print(f"{nm:22s} {m.sum():3d} {v:.4f} {r:.4f} | {1-r/v:+.2f}      "+'      '.join(f'{y:+.2f}' for y in ys))
for k,v in agg.items(): print(k,'ortalama R2',round(np.mean(v),3),'medyan',round(np.median(v),3),'R2>0.5:',sum(np.array(v)>.5),'R2<0.1:',sum(np.array(v)<.1),'/',len(v))
B=z['B']; t=B[:,[0,1,2,7,8]]; c=4-B[:,3:7].sum(1)
for l,a,b in [('mel dogru',z['db'],z['dl']),('plugin (hatali mel)',z['dbb'],z['dlb'])]:
    print(l,'door acc',(a==t).mean(0).round(3),'lfo',(b==c).mean().round(3),'| cogunluk',np.maximum(t.mean(0),1-t.mean(0)).round(3),'lfo',(np.bincount(c)/len(c)).max().round(3))
L=G[:,[43,47,51,55]]; act=~B[:,3:7]; hz=.05*400**L[act]
print('aktif LFO orani: <0.1Hz %.2f, <0.25Hz %.2f, >1Hz %.2f; klip ort %.2f s; klipte >=1 tam tur %.2f'%((hz<.1).mean(),(hz<.25).mean(),(hz>1).mean(),z['N'][:,0].mean()/44100,((.05*400**L)*(z['N'][:,:1]/44100)>=1)[act].mean()))
for k in range(1,5): m=c>=k; print(f'lfo{k} egitim satirlarinda LFO gercekten aktif: %.2f'%act[m,k-1].mean())
at=.002*1500**G[:,29]; print('attack<5ms %.2f, delay_time<20ms %.2f'%((at<.005).mean(),(.01*300**G[:,65]<.02).mean()),'note-off dosya disinda: %.3f'%(z['N'][:,1]>=z['N'][:,0]).mean())
