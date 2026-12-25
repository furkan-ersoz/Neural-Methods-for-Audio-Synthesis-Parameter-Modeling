import numpy as np, subprocess, librosa
sr=44100
def pm(y):
    S=librosa.feature.melspectrogram(y=y,sr=sr,n_mels=128,n_fft=2048,hop_length=512)
    return (librosa.power_to_db(S,ref=1.0,top_db=80)+80)/80
t=np.arange(sr)/sr
rng=np.random.default_rng(0)
sig={'sinus 1000Hz':.5*np.sin(2*np.pi*1000*t),'saw 261Hz':.4*(2*((261.63*t)%1)-1),'gurultu':.2*rng.standard_normal(sr)}
c=librosa.mel_frequencies(130,fmin=0,fmax=22050)[1:-1]
for k,y in sig.items():
    y=y.astype(np.float32); y.tofile('x.f32')
    a=pm(y)
    for b in ['t3','t3fix']:
        subprocess.run(['./'+b,'x.f32','o.f32'],check=True,capture_output=True)
        o=np.fromfile('o.f32',np.float32).reshape(128,-1)
        T=min(o.shape[1],a.shape[1])
        d=abs(o[:,:T]-a[:,:T])
        print(f"{k:14s} {b:6s} ort.mutlak fark={d.mean():.4f} max={d.max():.4f} | tepe mel: python {c[a[:,40].argmax()]:.0f} Hz, C++ {c[o[:,40].argmax()]:.0f} Hz")
