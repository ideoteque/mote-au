#include "../Source/MoteEngine.h"
#include <cstdio>
#include <ctime>
int main(){
 for(int eng: {0,1,2,3,4,5,6}) for(int v=0;v<4;v++){
  MoteEngine e; e.prepare(48000); e.p.eng=eng;e.p.v=v;e.p.space=0;e.p.mix=1;e.p.act=.6f;e.p.rep=.8f;
  const int n=128; float iL[n],iR[n],oL[n],oR[n]; double a=0,b=0; int bad=0;
  for(int bl=0;bl<48000*4/n;bl++){
   for(int i=0;i<n;i++){int t=bl*n+i,nt=t%16000; iL[i]= t<96000? std::sin(t*0.05*(1+((t/16000)%3)*.25))*0.4*std::exp(-nt/3000.0):0; iR[i]=iL[i];}
   e.process(iL,iR,oL,oR,n);
   for(int i=0;i<n;i++){int t=bl*n+i; if(!std::isfinite(oL[i]))bad++; if(t<96000)a+=oL[i]*oL[i]; else if(t<120000)b+=oL[i]*oL[i];}
  }
  printf("%d %d wet during %.3f tail %.3f bad %d\n",eng,v,std::sqrt(a/96000),std::sqrt(b/24000),bad);
 }
 // perf
 MoteEngine e; e.prepare(48000); const int n=128; float z[n],o[n],o2[n]; for(int i=0;i<n;i++)z[i]=((i*7919)%200)/200.f-.5f;
 for(int eng=0;eng<7;eng++){e.p.eng=eng;e.p.act=1;auto t0=clock();for(int b=0;b<375*10;b++)e.process(z,z,o,o2,n);printf("eng %d %.1f ms per s audio\n",eng,(clock()-t0)*1000.0/CLOCKS_PER_SEC/10);}
}
