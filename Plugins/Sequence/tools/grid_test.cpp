// Raster-Test: misst, ob die Hits im Output auf dem 1/16-Raster liegen (SNAP, REVERSE, GRAIN SYNC).
// g++ -std=c++17 -O2 -I../Source grid_test.cpp -o grid_test
#include <cmath>
#include <cstdio>
#include <vector>
#include "dsp/SequenceEngine.h"
#include "dsp/Onsets.h"
using namespace bsq;
// Samples mit mehreren Hits an krummen Stellen (wie Loops/Rolls), Onsets im Output gegen das 1/16-Raster messen
struct Bank { std::vector<float> d[6]; std::vector<int> on[6]; SampleView v[6];
  Bank(double sr){ const double hits[5]={0.0,0.071,0.163,0.297,0.41};
    for(int s=0;s<6;++s){ int n=(int)(sr*0.6); d[s].assign(n,0.f);
      for(double h:hits){ int p=(int)(h*sr)+s*37; for(int i=0;i<3000&&p+i<n;++i) d[s][p+i]+=(float)(0.8*std::exp(-i/500.0)*std::sin(i*0.05*(s+1))); }
      on[s]=detectOnsets(d[s].data(),nullptr,n,sr); v[s].ch[0]=d[s].data(); v[s].ch[1]=nullptr; v[s].len=n; v[s].sampleRate=sr; v[s].onsets=on[s].data(); v[s].numOnsets=(int)on[s].size(); } } };
void run(const char* name, EngineParams p){
  double sr=48000; Bank b(sr); SequenceEngine e; e.prepare(sr); int bs=256; double bpm=140; int total=(int)(8*4*60/bpm*sr);
  std::vector<float> L(total),R(total); double ppq=0;
  for(int pos=0;pos<total;pos+=bs){ int n=std::min(bs,total-pos); Transport tr; tr.bpm=bpm; tr.playing=true; tr.hasPpq=true; tr.ppq=ppq;
    NoteEvent ev{0,60,1.0f,true,false}; e.process(L.data()+pos,R.data()+pos,n,tr,p,b.v,&ev,pos==0?1:0); ppq+=n*bpm/60/sr; }
  // Onset = Energiesprung in 1-ms-Fenstern
  double step=60.0/bpm*sr*0.25; int w=48; std::vector<double> en(total/w); for(size_t k=0;k<en.size();++k){double a=0; for(int i=0;i<w;++i) a+=L[k*w+i]*L[k*w+i]; en[k]=a;}
  int on=0,off=0; double worst=0;
  for(size_t k=4;k<en.size();++k){ double prev=(en[k-1]+en[k-2]+en[k-3]+en[k-4])/4; if(en[k]>0.5 && en[k]>prev*6){ double t=k*w; double ph=std::fmod(t,step); double dd=std::min(ph,step-ph)/sr*1000; worst=std::max(worst,dd); if(dd>(p.grain.on && p.grain.sync ? 15 : 4)) ++off; else ++on; k+=20; } }
  printf("%-36s im Raster: %3d  daneben: %3d  (max %.0f ms)\n",name,on,off,worst);
}
int main(){
  printf("erkannte Transienten Slot 1: "); { Bank b(48000); for(int i=0;i<b.v[0].numOnsets;i++) printf("%.0fms ",b.on[0][i]/48.0); printf("\n"); }
  EngineParams p; p.seq.density=1; p.seq.reverse=0;
  p.seq.snap=false; run("START 60%, SNAP aus (wie vorher)",p);
  p.seq.snap=true;  run("START 60%, SNAP an",p);
  EngineParams r=p; r.seq.reverse=0.4f; run("SNAP an + REVERSE 40%",r);
  EngineParams g=p; g.grain.on=true; g.grain.mix=0.5f; g.grain.spray=0.8f; g.grain.sync=false; run("GRAIN Spray 80%, SYNC aus",g);
  g.grain.sync=true; run("GRAIN Spray 80%, SYNC an",g);
}
