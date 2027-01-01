// v22.3: 300 caminhadas aleatorias em Junktown com o passo do jogo (0,08 unidade): no maximo 5% podem travar (antes da correcao das
// frestas do asfalto quebrado: 188 de 300). uso: test_walk <pasta da demo>
#include "ground.h"
#include "map_build.h"
#include "vfs.h"
#include <cstdio>
#include <cmath>
#include <random>
using namespace f3v;
int main(int argc, char** argv){ if (argc < 2) return 2; Vfs v; std::string err; v.open_demo(argv[1],err); MapData m; build_map(v,"00_03_Tutorial_Junktown",m,err,nullptr);
 Ground g; g.use_col=true; g.build(m);
 std::mt19937 r(5); int stuck=0, ok=0, nopath=0; std::uniform_real_distribution<float> U(-60,60);
 for(int t=0;t<300;++t){ float x=95+U(r)*0.5f, z=274+U(r), y; if(!g.top(x,z,y)||g.blocked(x,z)) {--t; continue;} 
   float tx=x+U(r), tz=z+U(r); std::vector<float> p; if(!g.path(x,z,y,tx,tz,p,30000)){++nopath;continue;}
   float px=x,pz=z,py=y; int fails=0; size_t i=0; bool st=false;
   for(int f=0; f<2000 && i+1<p.size(); ++f){ float dx=p[i]-px,dz=p[i+1]-pz,d=std::hypot(dx,dz); float s=5.f/60; float nx=px,nz=pz; bool reach=false; if(d<=s){nx=p[i];nz=p[i+1];reach=true;} else {nx+=dx/d*s;nz+=dz/d*s;}
     float ny; if(g.walkable(px,pz,py,nx,nz,&ny)){px=nx;pz=nz;py=ny;fails=0;if(reach)i+=2;} else { if(++fails>30){st=true; break;} } }
   if(st){ ++stuck; if(stuck<6) printf("preso em (%.1f,%.1f) y %.2f indo para ponto %zu (%.1f,%.1f)\n",px,pz,py,i/2,p[i],p[i+1]); } else ++ok; }
 printf("ok %d preso %d sem caminho %d\n",ok,stuck,nopath); const bool good = stuck * 20 <= ok + stuck; printf(good ? "tudo ok\n" : "FALHA\n"); return good ? 0 : 1; }
