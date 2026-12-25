#include "SynthEngineV3.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <climits>
#include <cstdio>
#include <memory>
#include <set>
using namespace juce;
struct SynthV3Processor {
    static constexpr int kNumVoices = 8;

    struct Voice {
        SynthV3::SynthEngine engine;
        int  midiNote    = 60;
        bool noteOn      = false;
        bool active      = false;
        int  ageCounter  = 0;
        bool isGhost     = false;

        static constexpr int kPendingQueueSize = 4;
        int pendingQueue[kPendingQueueSize] = {};
        int pendingHead  = 0;
        int pendingTail  = 0;
        int pendingCount = 0;

        bool pendingEmpty() const { return pendingCount == 0; }
        bool pendingFull()  const { return pendingCount == kPendingQueueSize; }
        void pendingPush(int note) {
            if (!pendingFull()) {
                pendingQueue[pendingTail % kPendingQueueSize] = note;
                ++pendingTail;
                ++pendingCount;
            }
        }
        int pendingPop() {
            int n = pendingQueue[pendingHead % kPendingQueueSize];
            ++pendingHead;
            --pendingCount;
            return n;
        }
    };

    std::array<Voice, kNumVoices> voices_;
    int blockCounter_ = 0;
  SynthV3::SynthParameters prm; SynthV3::BypassFlags byp;
  SynthV3::SynthParameters paramsFromAPVTS() const {return prm;}
  SynthV3::BypassFlags bypassFromParams() const {return byp;}
  int findFreeVoice() const;
  void processBlock(AudioBuffer<float>&, MidiBuffer&);
};
int SynthV3Processor::findFreeVoice() const
{
    // Pass 1: inactive voice
    for (size_t i = 0; i < kNumVoices; ++i)
        if (!voices_[i].active) return static_cast<int>(i);

    // Pass 2: oldest fading-out non-ghost voice
    int   fadeIdx = -1;
    int   fadeAge = INT_MAX;
    for (size_t i = 0; i < kNumVoices; ++i) {
        if (voices_[i].isGhost) continue;
        if (voices_[i].engine.isFadingOut() && voices_[i].ageCounter < fadeAge) {
            fadeAge = voices_[i].ageCounter;
            fadeIdx = static_cast<int>(i);
        }
    }
    if (fadeIdx >= 0) return fadeIdx;

    // Pass 3: lowest envelope non-ghost voice
    size_t best      = 0;
    float  minEnv    = std::numeric_limits<float>::max();
    bool   foundNonGhost = false;
    for (size_t i = 0; i < kNumVoices; ++i) {
        if (voices_[i].isGhost) continue;
        foundNonGhost = true;
        if (voices_[i].engine.getEnvelope() < minEnv) {
            minEnv = voices_[i].engine.getEnvelope();
            best   = i;
        }
    }
    // Last-resort: all voices are ghost — pick lowest envelope ignoring ghost flag
    if (!foundNonGhost) {
        for (size_t i = 0; i < kNumVoices; ++i) {
            if (voices_[i].engine.getEnvelope() < minEnv) {
                minEnv = voices_[i].engine.getEnvelope();
                best   = i;
            }
        }
    }
    return static_cast<int>(best);
}
void SynthV3Processor::processBlock(AudioBuffer<float>& buffer,
                                    MidiBuffer& midiMessages)
{
    ScopedNoDenormals noDenormals;
    buffer.clear();

    const auto params     = paramsFromAPVTS();
    const auto bypass     = bypassFromParams();
    const int  numSamples = buffer.getNumSamples();
    auto* left  = buffer.getWritePointer(0);
    auto* right = buffer.getWritePointer(1);

    for (auto& v : voices_)
        v.engine.setBypass(bypass);

    std::vector<float> voiceL(static_cast<size_t>(numSamples), 0.0f);
    std::vector<float> voiceR(static_cast<size_t>(numSamples), 0.0f);

    int cursor = 0;
    const float voiceGain = 1.0f / static_cast<float>(kNumVoices);

    auto renderUntil = [&](int endSample) {
        if (endSample <= cursor) return;
        const int segLen = endSample - cursor;

        for (auto& v : voices_) {
            if (!v.active) continue;

if (!v.isGhost && v.engine.isEnvelopeDone() && !v.pendingEmpty()) {
                auto freeIdx = static_cast<size_t>(findFreeVoice());
                if (voices_[freeIdx].isGhost) {
                    // All non-ghost voices busy — defer to next block, leave queue intact
                } else {
                    v.isGhost = true;
                    int nextNote  = v.pendingPop();
                    auto& nv      = voices_[freeIdx];
                    nv.engine.reset();
                    nv.engine.setParameters(params);
                    nv.midiNote    = nextNote;
                    nv.noteOn      = true;
                    nv.active      = true;
                    nv.isGhost     = false;
                    nv.pendingHead = nv.pendingTail = nv.pendingCount = 0;
                    nv.ageCounter  = blockCounter_;
                }
            }

            v.engine.setParameters(params);
            std::fill(voiceL.begin(), voiceL.begin() + segLen, 0.0f);
            std::fill(voiceR.begin(), voiceR.begin() + segLen, 0.0f);
            v.engine.processStereo(voiceL.data(), voiceR.data(), segLen, v.noteOn,
                                   SynthV3::midiToHz(v.midiNote));

            if (v.isGhost && v.engine.isIdle())
                v.active = false;

            if (!v.isGhost && !v.noteOn && v.engine.isIdle() && v.pendingEmpty())
                v.active = false;

            for (int i = 0; i < segLen; ++i) {
                const auto ui = static_cast<size_t>(i);
                left [cursor + i] += voiceL[ui] * voiceGain;
                right[cursor + i] += voiceR[ui] * voiceGain;
            }
        }
        cursor = endSample;
    };

    for (const auto meta : midiMessages) {
        renderUntil(meta.samplePosition);

        const auto msg = meta.getMessage();

        if (msg.isNoteOn()) {
            const auto idx = static_cast<size_t>(findFreeVoice());
            auto& v = voices_[idx];
            v.engine.setParameters(params);
            const bool voiceIsAvailable = !v.active || v.engine.isEnvelopeDone();

            if (!voiceIsAvailable) {
                v.engine.startFadeOut();
                v.noteOn = false;
                v.pendingPush(msg.getNoteNumber());
                v.active = true;
                // ageCounter NOT updated — keep original age for steal priority
            } else {
                v.engine.reset();
                v.midiNote    = msg.getNoteNumber();
                v.noteOn      = true;
                v.isGhost     = false;
                v.pendingHead = 0;
                v.pendingTail = 0;
                v.pendingCount = 0;
                v.active      = true;
                v.ageCounter  = blockCounter_;
            }
        }
        else if (msg.isNoteOff()) {
            const int note = msg.getNoteNumber();
            for (auto& v : voices_) {
                if (v.active && v.noteOn && v.midiNote == note) {
                    v.noteOn = false;
                    break;
                }
            }
        }
    }

    renderUntil(numSamples);

    {
        const float vol  = params.masterVolume;
        const float pan  = params.masterPan;
        const float panL = std::cos((pan - 0.5f) * static_cast<float>(M_PI) * 0.5f + static_cast<float>(M_PI) * 0.25f);
        const float panR = std::sin((pan - 0.5f) * static_cast<float>(M_PI) * 0.5f + static_cast<float>(M_PI) * 0.25f);
        for (int i = 0; i < numSamples; ++i) {
            left[i]  *= vol * panL * 2.0f;
            right[i] *= vol * panR * 2.0f;
        }
    }

    ++blockCounter_;
}
struct Ev{double t;int note;bool on;float vel=0.8f;int cc=-1;int val=0;};
struct Sim{std::unique_ptr<SynthV3Processor> p=std::make_unique<SynthV3Processor>();std::vector<float> out;
 void init(){for(auto&v:p->voices_)v.engine.prepare(44100,512);}
 std::set<int> held(){std::set<int> s;for(auto&v:p->voices_)if(v.active&&v.noteOn)s.insert(v.midiNote);return s;}
 std::string run(std::vector<Ev> ev,double T,int bs,std::vector<double> probes){std::string r;size_t pi=0;
  for(int pos=0;pos<T*44100;pos+=bs){MidiBuffer m;for(auto&e:ev){int s=lround(e.t*44100);if(s>=pos&&s<pos+bs){if(e.cc>=0)m.addEvent(MidiMessage::controllerEvent(1,e.cc,e.val),s-pos);else m.addEvent(e.on?MidiMessage::noteOn(1,e.note,e.vel):MidiMessage::noteOff(1,e.note),s-pos);}}
   AudioBuffer<float> b(2,bs);p->processBlock(b,m);for(int i=0;i<bs;i++)out.push_back(b.getSample(0,i));
   while(pi<probes.size()&&probes[pi]*44100<pos+bs){r+=" t="+std::to_string(probes[pi]).substr(0,4)+"s tutulan={";for(int n:held())r+=std::to_string(n)+" ";r+="}";pi++;}}
  return r;}};
double rms(const std::vector<float>&x,double a,double b){double s=0;int A=a*44100,B=b*44100;for(int i=A;i<B;i++)s+=x[i]*x[i];return 20*log10(sqrt(s/(B-A))+1e-9);}
int main(){
 SynthV3::BypassFlags dry;dry.osc_b=dry.noise=dry.filter=true;
 auto chord=[](std::vector<Ev>&e,double t,double len,std::vector<int> n){for(int x:n){e.push_back({t,x,true});e.push_back({t+len,x,false});}};
 for(int bs:{128,512}){printf("== blok %d\n",bs);
 {Sim s;s.init();s.p->byp=dry;s.p->prm.env1Release=.8;std::vector<Ev> e;chord(e,0,.5,{60,64,67,71});chord(e,.5,.5,{57,60,64,69});chord(e,1.0,.5,{53,57,60,65});printf("A) 3 akor x4 nota, release tau=%.1fs. 3. akor beklenen {53 57 60 65}:%s\n",.005*pow(600,.8),s.run(e,1.4,bs,{.3,.8,1.3}).c_str());}
 {Sim s;s.init();s.p->byp=dry;s.p->prm.env1Release=.5;std::vector<Ev> e;for(int i=0;i<10;i++)e.push_back({.0+i*.001,48+i,true});printf("B) 10 nota basili tutuluyor:%s\n",s.run(e,.5,bs,{.4}).c_str());}
 {Sim s;s.init();s.p->byp=dry;s.p->prm.env1Release=.6;std::vector<Ev> e;for(int i=0;i<8;i++)e.push_back({.01*i,48+i,true});for(int i=0;i<8;i++)e.push_back({2.0,48+i,false});e.push_back({1.0,72,true});e.push_back({1.004,72,false});printf("C) 8 nota tutulurken 4 ms'lik staccato 72; hepsi birakildiktan sonra beklenen {}:%s",s.run(e,8,bs,{1.5,7.9}).c_str());printf("  son 1 sn RMS=%.1f dB\n",rms(s.out,7,8));}
 }
 {Sim a,b;for(Sim*s:{&a,&b}){s->init();s->p->byp=dry;}a.run({{0,60,true,.1f}},.5,512,{});b.run({{0,60,true,1.f}},.5,512,{});printf("D) velocity 0.1 vs 1.0 RMS: %.2f / %.2f dB\n",rms(a.out,.2,.5),rms(b.out,.2,.5));}
 {Sim s;s.init();s.p->byp=dry;s.p->prm.env1Release=.1;std::string r=s.run({{0,60,true},{.1,0,false,0,64,127},{.3,60,false}},1,512,{.5});printf("E) sustain pedali basili, nota birakildi:%s  0.6-1.0s RMS=%.1f dB (pedal calissaydi ses surerdi)\n",r.c_str(),rms(s.out,.6,1));}
 {Sim s;s.init();s.p->byp=dry;std::string r=s.run({{0,60,true},{.3,0,false,0,123,0}},1,512,{.9});printf("F) CC123 All Notes Off sonrasi:%s\n",r.c_str());}
 {Sim s;s.init();s.p->byp=dry;s.p->byp.reverb=false;s.p->prm.reverbMix=.8;s.p->prm.env1Release=.1;std::vector<Ev> e;for(int i=0;i<16;i++){e.push_back({i*.12,60+i%5,true});e.push_back({i*.12+.06,60+i%5,false});}s.run(e,2.2,512,{});
  int click=0;double mx=0;for(size_t i=1;i<s.out.size();i++)mx=std::max(mx,(double)fabs(s.out[i]-s.out[i-1]));int act=0;for(auto&v:s.p->voices_)act+=v.active;printf("G) reverb'lu 16 staccato nota: 2.2 s sonunda hala dolu voice=%d/8\n",act);(void)click;}
 {Sim s;s.init();s.p->byp=dry;s.p->prm.oscAWaveform=0;s.run({{0,60,true}},1,512,{});double pk=0;for(float x:s.out)pk=std::max(pk,(double)fabs(x));printf("H) tek nota tepe seviyesi %.1f dBFS\n",20*log10(pk));}
}
