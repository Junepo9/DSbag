#include "../core/a3ds.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
int main(int argc,char**argv){
  if(argc<2){ fprintf(stderr,"usage: a3ds-headless <rom.nds> [--frames N] [--out file.ppm]\n"); return 2; }
  const char* rom=argv[1]; int frames=60; const char* out="out.ppm";
  for(int i=2;i<argc;i++){ if(!strcmp(argv[i],"--frames")&&i+1<argc) frames=atoi(argv[++i]); else if(!strcmp(argv[i],"--out")&&i+1<argc) out=argv[++i]; }
  static a3ds::System sys; // ~7MB: static storage, NOT stack (default stack is 8MB)
  if(!sys.loadRom(rom)){ fprintf(stderr,"failed to load %s\n",rom); return 1; }
  auto t0=std::chrono::steady_clock::now();
  for(int i=0;i<frames;i++) sys.runFrame();
  auto t1=std::chrono::steady_clock::now();
  double ms=std::chrono::duration<double,std::milli>(t1-t0).count();
  double fps = ms>0.001 ? (double)frames/(ms/1000.0) : 0.0;
  printf("frames=%d cycles9=%llu cycles7=%llu ms=%.1f fps=%.1f\n",frames,(unsigned long long)sys.cpu9.cycles,(unsigned long long)sys.cpu7.cycles,ms,fps);
  if(!a3ds::writePPM(out,sys.framebuffer(),false)){ fprintf(stderr,"failed to write %s\n",out); return 1; }
  printf("wrote %s\n",out);
  return 0;
}
