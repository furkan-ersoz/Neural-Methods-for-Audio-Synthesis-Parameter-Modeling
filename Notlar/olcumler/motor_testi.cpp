#include "SynthEngineV3.h"
#include "ParamCodec.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <complex>
using namespace SynthV3;
constexpr double SR=44100;
using P=SynthParameters; using V=std::vector<float>;
BypassFlags off(){BypassFlags b;b.osc_b=b.noise=b.filter=b.lfo1=b.lfo2=b.lfo3=b.lfo4=b.reverb=b.delay=true;return b;}
struct R{V l,r;};
R render(P p,BypassFlags b,float f,double on,double tot,double sr=SR,SynthEngine*ext=nullptr){
  auto own=std::make_unique<SynthEngine>(); SynthEngine&e=ext?*ext:*own;
  e.prepare(sr,512);e.setParameters(p);e.setBypass(b);e.reset();
  int n=tot*sr,no=on*sr;R o;o.l.resize(n);o.r.resize(n);
  for(int i=0;i<n;i+=64){int s=std::min(64,n-i);e.processStereo(&o.l[i],&o.r[i],s,i<no,f);}
  return o;}
double rms(const V&x,int a,int b){double s=0;for(int i=a;i<b;i++)s+=x[i]*x[i];return sqrt(s/(b-a));}
double db(double x){return 20*log10(x+1e-12);}
V mag(const V&x,int a,int order=15){int N=1<<order;juce::dsp::FFT f(order);V d(2*N);for(int i=0;i<N;i++)d[i]=x[a+i]*(.5-.5*cos(2*M_PI*i/N));f.performFrequencyOnlyForwardTransform(d.data());d.resize(N/2);return d;}
double at(const V&m,double f,double sr=SR){int N=m.size()*2,k=lround(f*N/sr);double s=0;for(int i=std::max(0,k-3);i<=k+3&&i<(int)m.size();i++)s+=m[i]*m[i];return sqrt(s);}
double centroid(const V&m){double a=0,b=0;for(size_t i=1;i<m.size();i++){double e=m[i]*m[i];a+=e*i;b+=e;}return a/b*SR/(2*m.size());}
int main(){
  const float C4=midiToHz(60);P d;
  puts("--1 varsayilan patch: filtre acik, env_amt varsayilan(0.0) vs 0.5(notr)");
  {auto b=off();b.filter=false;P p=d;for(float a:{0.f,.5f}){p.filterEnvAmt=a;auto o=render(p,b,C4,2,2);printf(" env_amt=%.1f sustain RMS=%.1f dB centroid=%.0f Hz\n",a,db(rms(o.l,40000,80000)),centroid(mag(o.l,40000)));}}
  puts("--2 fold warp, miktar=0");
  for(float w:{0.f,.5f,1.f}){P p=d;p.oscAWaveform=w;p.oscABlend=0;auto n=render(p,off(),C4,1,1);p.oscAWarpType=1/3.f;auto m=render(p,off(),C4,1,1);p.oscAWarpType=2/3.f;auto f=render(p,off(),C4,1,1);printf(" waveform=%.1f  sync %.1f | mirror %.1f | fold %.1f dB RMS\n",w,db(rms(n.l,20000,40000)),db(rms(m.l,20000,40000)),db(rms(f.l,20000,40000)));}
  puts("--3 sync warp: en dusuk guclu bilesen (temel frekans)");
  for(float a:{0.f,.25f,.5f,1.f}){P p=d;p.oscABlend=0;p.oscAWarpAmt=a;auto m=mag(render(p,off(),C4,2,2).l,20000);float mx=0;for(float x:m)mx=std::max(mx,x);int k=10;while(m[k]<mx*.3)k++;while(m[k+1]>m[k])k++;printf(" amt=%.2f temel=%.1f Hz (beklenen 261.6) = %+.1f yarim ton\n",a,k*SR/65536*2,12*log2(k*SR/32768/C4));}
  puts("--4 OSC seviyeleri karisiyor mu: A=C4 sin, B=+12 sin");
  {auto b=off();b.osc_b=false;P p=d;p.oscAWaveform=p.oscBWaveform=0;p.oscABlend=p.oscBBlend=0;p.oscBPitchCoarse=36/48.f;
   for(auto lv:{std::pair<float,float>{1,0},{0,1},{.9f,.3f},{.3f,.9f}}){p.oscALevel=lv.first;p.oscBLevel=lv.second;auto m=mag(render(p,b,C4,2,2).l,20000);printf(" A_level=%.1f B_level=%.1f -> A(261Hz)=%.1f dB  B(523Hz)=%.1f dB\n",lv.first,lv.second,db(at(m,C4)),db(at(m,2*C4)));}
   p.oscALevel=.9;p.oscBLevel=.3;auto x=render(p,b,C4,2,2);std::swap(p.oscALevel,p.oscBLevel);auto y=render(p,b,C4,2,2);double mx=0;for(size_t i=0;i<x.l.size();i++)mx=std::max(mx,(double)fabs(x.l[i]-y.l[i]));printf(" (.9,.3) ile (.3,.9) ses farki max=%.2g\n",mx);}
  puts("--5 noise_stereo zarf disinda");
  {auto b=off();b.noise=false;P p=d;p.noiseLevel=.3;p.noiseStereo=.5;p.env1Attack=.8;p.env1Release=0;auto o=render(p,b,C4,1.5,2.5);V s(o.l.size());for(size_t i=0;i<s.size();i++)s[i]=.5*(o.l[i]-o.r[i]);V m(s.size());for(size_t i=0;i<s.size();i++)m[i]=.5*(o.l[i]+o.r[i]);printf(" ilk 20ms: mid %.1f, side %.1f dB | note-off+0.5s: mid %.1f, side %.1f dB\n",db(rms(m,0,882)),db(rms(s,0,882)),db(rms(m,88200,100000)),db(rms(s,88200,100000)));}
  puts("--6 release sonu kesigi");
  for(float r:{.3f,.6f,.8f}){P p=d;p.env1Sustain=1;p.env1Release=r;p.oscAWaveform=0;auto own=std::make_unique<SynthEngine>();own->prepare(SR,1);own->setParameters(p);own->setBypass(off());float l,rr,last=0,env=0;int i=0;for(;i<SR*30;i++){own->processStereo(&l,&rr,1,i<44100,C4);float e=own->getEnvelope();if(i>44200&&e==0){last=env;break;}env=e;}printf(" release=%.1f (tau=%.0f ms) zarf %.3f (%.1f dB) seviyesinden 0'a atliyor, note-off+%.0f ms\n",r,5*pow(600,r),last,db(last),(i-44100)/44.1);}
  puts("--7 uzun delay: yanki gelmeden voice bosta mi?");
  for(float t:{.7f,.8f,.88f}){P p=d;p.delayTimeL=p.delayTimeR=t;p.delayMix=1;p.delayFeedback=.5;p.env1Sustain=0;p.env1Decay=.4;p.env1Release=.1;auto b=off();b.delay=false;auto e=std::make_unique<SynthEngine>();e->prepare(SR,64);e->setParameters(p);e->setBypass(b);float l[64],r[64];double T=-1;for(int i=0;i<SR*6;i+=64){e->processStereo(l,r,64,i<2205,C4);if(i>4410&&e->isIdle()){T=i/SR;break;}}printf(" delay=%.2f s -> voice %.2f s'de kapaniyor %s\n",.01*pow(300,t),T,T<.01*pow(300,t)?"(YANKI KAYIP)":"");}
  puts("--8 aliasing: saw, harmonik olmayan enerji / harmonik enerji");
  for(int n:{60,84,96,108}){for(float wt:{1/3.f,0.f}){P p=d;p.oscABlend=0;p.oscAWarpType=wt;double f=midiToHz(n);auto m=mag(render(p,off(),f,2,2).l,20000);double tot=0,h=0;for(size_t i=20;i<m.size();i++){double e=m[i]*m[i];tot+=e;double fr=i*SR/(2*m.size());double k=round(fr/f);if(k>=1&&fabs(fr-k*f)<8)h+=e;}printf(" nota %d %s: %.1f dB\n",n,wt>0?"mirror(amt0)":"sync  (amt0)",10*log10((tot-h)/h));}}
  puts("--9 BP rezonans: tepe kazanci ve -3dB genislik (gurultu yerine sinus taramasi)");
  for(float q:{0.f,.3f,.6f,1.f}){auto e=std::make_unique<SynthEngine>();P p=d;p.filterType=2/5.f;p.filterEnvAmt=.5;p.filterResonance=q;p.filterCutoff=.5;p.oscAWaveform=0;p.oscABlend=0;p.oscALevel=.1;auto b=off();b.filter=false;double fc=80*pow(250,.5),pk=0;std::vector<std::pair<double,double>> g;for(double o=-3;o<=3;o+=.05){double f=fc*pow(2,o);auto x=render(p,b,f,.6,.6,SR,e.get());double a=rms(x.l,15000,26000);g.push_back({o,a});pk=std::max(pk,a);}double lo=9,hi=-9;for(auto&z:g)if(z.second>pk*.707){lo=std::min(lo,z.first);hi=std::max(hi,z.first);}printf(" resonance=%.1f: genislik %.2f oktav, tepe %.1f dB\n",q,hi-lo,db(pk));}
  puts("--10 keytrack, nota 60'ta (veri seti notasi) ve 48'de");
  for(int n:{60,48}){auto b=off();b.filter=false;P p=d;p.filterEnvAmt=.5;p.filterCutoff=.4;p.filterKeytrack=0;auto x=render(p,b,midiToHz(n),1,1);p.filterKeytrack=1;auto y=render(p,b,midiToHz(n),1,1);double m=0;for(size_t i=0;i<x.l.size();i++)m=std::max(m,(double)fabs(x.l[i]-y.l[i]));printf(" nota %d: keytrack 0 vs 1 max fark %.2g\n",n,m);}
  puts("--11 reverb_decay kuyruk uzunlugu");
  for(float dc:{0.f,.5f,1.f}){for(float sz:{0.f,1.f}){P p=d;p.reverbMix=.8;p.reverbDecay=dc;p.reverbSize=sz;p.env1Release=0;p.env1Sustain=1;auto b=off();b.reverb=false;auto o=render(p,b,C4,1,4);double a=db(rms(o.l,48000,52410)),c=db(rms(o.l,65640,70050));printf(" decay=%.1f size=%.1f: RT60=%.2f s\n",dc,sz,60/((a-c)/.4));}}
  puts("--12 CPU: 1 voice icin gercek zaman yuzdesi");
  {P p=d;auto run=[&](const char*n,BypassFlags b,double sr){auto e=std::make_unique<SynthEngine>();auto t=std::chrono::steady_clock::now();render(p,b,C4,3,3,sr,e.get());double s=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();printf(" %-28s %.1f%%  -> 8 voice %.0f%%\n",n,s/3*100,s/3*800);};
   auto b=off();run("sadece OSC A",b,44100);b=BypassFlags();run("varsayilan plugin",b,44100);b.lfo1=b.lfo2=b.lfo3=b.lfo4=b.reverb=b.delay=false;run("hepsi acik 44.1k",b,44100);run("hepsi acik 96k",b,96000);
   auto e=std::make_unique<SynthEngine>();e->prepare(SR,64);auto t=std::chrono::steady_clock::now();for(int i=0;i<2000;i++)e->reset();printf(" reset() = %.0f us/nota, engine boyutu %zu KB\n",std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count()*1e6/2000,sizeof(SynthEngine)/1024);}
  puts("--13 rastgele patch taramasi (NaN / patlama)");
  {juce::Random r(5);int bad=0;double mx=0;int hot=0;for(int k=0;k<250;k++){V v(NUM_PARAMS);for(auto&x:v)x=r.nextFloat();P p;p.fromVector(v);BypassFlags b;b.lfo1=b.lfo2=b.lfo3=b.lfo4=b.reverb=b.delay=false;p.env1Attack*=.3;auto o=render(p,b,midiToHz(24+r.nextInt(84)),.2,.3);double m=0;for(float x:o.l){if(!std::isfinite(x))bad++;m=std::max(m,(double)fabs(x));}mx=std::max(mx,m);if(m>1)hot++;}printf(" 250 patch: NaN/inf ornek=%d, max tepe=%.2f, tek voice tepe>1.0: %d\n",bad,mx,hot);}
}
