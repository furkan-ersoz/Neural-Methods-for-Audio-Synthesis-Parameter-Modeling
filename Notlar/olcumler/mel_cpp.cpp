#include "MelSpectrogram.h"
#include <cstdio>
#include <cstdint>
int main(int c,char**v){FILE*f=fopen(v[1],"rb");std::vector<float>x;float b[4096];size_t n;while((n=fread(b,4,4096,f))>0)x.insert(x.end(),b,b+n);fclose(f);
 SynthV3::MelSpectrogram m({});auto o=m.compute(x.data(),x.size());f=fopen(v[2],"wb");fwrite(o.data(),4,o.size(),f);fclose(f);printf("%d frames\n",m.numFrames(x.size()));}
