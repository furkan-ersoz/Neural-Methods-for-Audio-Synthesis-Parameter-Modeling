#include <juce_core/juce_core.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <array>
#include <functional>
#define private public
#include "DatasetWriter.h"
#undef private
#include "ParamConfigResolver.h"
#include "SamplingProfiles/AllProfiles.h"
#include "SynthEngineV3.h"
#include <cstdio>
#include <cstring>
#ifdef MELBUG
#endif
#include "MelSpectrogram.h"
using V=std::vector<float>;
std::vector<float> melBug(const float*,int);
static SynthV3::MelSpectrogram& mel(){static SynthV3::MelSpectrogram m({});return m;}
struct Task{V p;std::vector<bool> b;int n,on;V tm;};
static V mono(const juce::AudioBuffer<float>&b){V m(b.getNumSamples());for(int i=0;i<(int)m.size();i++)m[i]=.5f*(b.getSample(0,i)+b.getSample(1,i));return m;}
static V normMel(V m){double s=0;for(float x:m)s+=x*x;float g=.158f/std::max(1e-5,sqrt(s/m.size()));for(auto&x:m)x*=g;return mel().compute(m.data(),m.size());}
static V renderP(SynthV3::SynthEngine&e,const V&p,const std::vector<bool>&b,int n,int on){e.setBypassFlags(b);e.setParamValues(p);e.reset();e.processStereo(nullptr,nullptr,0,false,261.63f);V l(n),r(n);for(int i=0;i<n;i+=512){int s=std::min(512,n-i);e.processStereo(&l[i],&r[i],s,i<on,440.f*powf(2,-9/12.f));}for(int i=0;i<n;i++){l[i]=.5f*(l[i]+r[i]);if(i<882)l[i]*=i/882.f;}return l;}
static double dist(const V&a,const V&b){double s=0;for(size_t i=0;i<a.size();i++)s+=fabs(std::max(a[i],0.f)-std::max(b[i],0.f));return s/a.size()*80;}
template<class F> void par(int n,F f){std::atomic<int>c{0};std::vector<std::thread>t;for(int k=0;k<4;k++)t.emplace_back([&]{int i;while((i=c++)<n)f(i);});for(auto&x:t)x.join();}
int main(int c,char**v){std::string mode=v[1];
 auto fac=[]{return SynthRegistry::instance().create("SynthV3");};
 if(mode=="dump"){int N=atoi(v[2]);int seed=atoi(v[3]);bool fr=atoi(v[5]);
  DataGen::WriterSettings st;auto prof=SamplingProfiles::getAllProfiles()[0];st.maxDuration=4;st.synthFactory=fac;st.lfoStratified=prof.lfoStratified;st.frameRules=prof.frameRules;st.renderMode=DataGen::RenderMode::AllFrames;
  auto desc=fac()->getParams();st.paramConfigs=DataGen::resolveParamConfigs(prof,desc);
  DataGen::DatasetWriter w;w.configure(st,{});juce::Random rng(seed);std::vector<DataGen::DatasetWriter::SampleTask> T;for(int i=0;i<N;i++)T.push_back(w.generateTask(rng,desc,i,N));
  mel();std::vector<std::vector<char>> out(N);std::atomic<int> sil{0},loud{0};
  std::vector<char>* o=out.data();
  par(N,[&](int i){thread_local auto e=[&]{auto x=fac();x->prepare(44100,512);return x;}();juce::AudioBuffer<float> f;std::array<juce::AudioBuffer<float>,12> fb;std::array<bool,12> fa{};
   DataGen::RenderStatus s;
   if(fr)s=w.renderSampleGroup(*e,T[i],f,fb,fa);else{e->setBypassFlags(T[i].bypassFlags);e->setParamValues(T[i].paramValues);e->reset();int n=e->computeDuration(4)*44100;f.setSize(2,n);f.clear();s=w.renderSample(*e,f,44100);}
   if(s!=DataGen::RenderStatus::Ok){(s==DataGen::RenderStatus::Loud?loud:sil)++;return;}
   auto put=[&](const void*p,size_t n){o[i].insert(o[i].end(),(const char*)p,(const char*)p+n);};
   put(T[i].paramValues.data(),280);float b[11];for(int k=0;k<11;k++)b[k]=T[i].bypassFlags[k];put(b,44);
   e->setParamValues(T[i].paramValues);int n=f.getNumSamples(),on=e->computeNoteOnSamples(44100,.5f);int h[4]={n,on,mel().numFrames(n),0};for(int k=0;k<12;k++)if(fa[k])h[3]|=1<<k;put(h,16);
   auto m=mono(f);auto a=mel().compute(m.data(),n);put(a.data(),a.size()*4);auto bm=melBug(m.data(),n);put(bm.data(),bm.size()*4);
   for(int k=0;k<12;k++)if(fa[k]){auto x=mono(fb[k]);auto y=mel().compute(x.data(),n);put(y.data(),y.size()*4);}});
  FILE*f=fopen(v[4],"wb");int ok=0;for(auto&x:out)if(x.size()){fwrite(x.data(),1,x.size(),f);ok++;}fclose(f);printf("deneme=%d kabul=%d sessiz=%d gurultulu=%d\n",N,ok,sil.load(),loud.load());return 0;}
 // records: target params70 byp11 n on | cand params70 byp11
 FILE*f=fopen(v[2],"rb");std::vector<V> R;V r(164);while(fread(r.data(),4,164,f)==164)R.push_back(r);fclose(f);
 mel();V res(R.size()*3);int evals=c>4?atoi(v[4]):0;V best(R.size()*81);
 par(R.size(),[&](int i){thread_local auto e=[&]{auto x=std::make_unique<SynthV3::SynthEngine>();x->prepare(44100,512);return x;}();auto&q=R[i];V tp(q.begin(),q.begin()+70),cp(q.begin()+83,q.begin()+153);std::vector<bool> tb(11),cb(11);for(int k=0;k<11;k++){tb[k]=q[70+k]>.5;cb[k]=q[153+k]>.5;}int n=q[81],on=q[82];
  auto t=normMel(renderP(*e,tp,tb,n,on));auto D=[&](const V&p,const std::vector<bool>&b){return dist(t,normMel(renderP(*e,p,b,n,on)));};
  double d0=D(cp,cb);res[i*3]=d0;res[i*3+1]=d0;
  if(evals){juce::Random g(i+1);struct I{V p;std::vector<bool> b;double d;};std::vector<I> P{{cp,cb,d0}};int used=1,gen=0;while(used<evals){double sg=.22*pow(.03/.22,(double)used/evals);std::vector<I> C=P;for(int l=0;l<20&&used<evals;l++,used++){auto x=P[g.nextInt(P.size())];if(g.nextFloat()<.5&&P.size()>1){auto&y=P[g.nextInt(P.size())];for(int k=0;k<70;k++)if(g.nextBool())x.p[k]=y.p[k];}
      for(int k=0;k<70;k++)if(g.nextFloat()<.25){double z=sqrt(-2*log(g.nextFloat()+1e-9))*cos(6.2831853*g.nextFloat());x.p[k]=std::clamp(x.p[k]+(float)(z*sg),0.f,1.f);}
      if(g.nextFloat()<.2){int k=g.nextInt(9);x.b[k]=!x.b[k];if(k==0)x.b[10]=x.b[0];}
      if(g.nextFloat()<.2){int cat[]={2,12,20,25,45,46,49,50};int k=cat[g.nextInt(8)];x.p[k]=g.nextFloat();}
      x.d=D(x.p,x.b);C.push_back(x);}std::sort(C.begin(),C.end(),[](const I&a,const I&b){return a.d<b.d;});if(C.size()>6)C.resize(6);P=C;gen++;}
   res[i*3+1]=P[0].d;}});
 f=fopen(v[3],"wb");fwrite(res.data(),4,res.size(),f);fclose(f);}
