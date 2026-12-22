// host test + renderer: ./test_anim frames.bin
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include "anim_pack.h"
struct FB {
  unsigned char b[128*64]; int c=1; long oob=0;
  void clear(){memset(b,0,sizeof b);} void color(int v){c=v;}
  void px(int x,int y){ if(x<0||x>=128||y<0||y>=64){oob++;return;} b[y*128+x]=c; }
  void line(int x0,int y0,int x1,int y1){int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,e=dx+dy;for(;;){px(x0,y0);if(x0==x1&&y0==y1)break;int e2=2*e;if(e2>=dy){e+=dy;x0+=sx;}if(e2<=dx){e+=dx;y0+=sy;}}}
  void box(int x,int y,int w,int h){ for(int j=0;j<h;j++)for(int i=0;i<w;i++)px(x+i,y+j);}
  void disc(int cx,int cy,int r){for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(i*i+j*j<=r*r)px(cx+i,cy+j);}
  void tri(int x0,int y0,int x1,int y1,int x2,int y2){int minx=std::min(x0,std::min(x1,x2)),maxx=std::max(x0,std::max(x1,x2)),miny=std::min(y0,std::min(y1,y2)),maxy=std::max(y0,std::max(y1,y2));
    auto E=[](int ax,int ay,int bx,int by,int x,int y){return (x-ax)*(by-ay)-(y-ay)*(bx-ax);};
    for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){int a=E(x0,y0,x1,y1,x,y),b=E(x1,y1,x2,y2,x,y),d=E(x2,y2,x0,y0,x,y);if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0))px(x,y);}}
};
int fails=0;
#define CHECK(c) do{ if(!(c)){printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#c);fails++;} }while(0)
int main(int argc,char**argv){
  FILE*o=fopen(argc>1?argv[1]:"frames.bin","wb");
  FB fb; Anim<FB> an(fb);
  // events
  CHECK(animEventFromText("te iubesc mult")==EV_PRAISE); CHECK(animEventFromText("cat e ceasul acum")==EV_TIME);
  CHECK(animEventFromText("trezeste pc")==EV_NONE);
  CHECK(animEventFromText("adormi")==EV_SLEEP); CHECK(animEventFromText("am adormit aseara")==EV_NONE);
  CHECK(animEventFromText("cantar de bucatarie")==EV_NONE); CHECK(animEventFromText("canta ceva")==EV_MUSIC); CHECK(animIdFromName("stars")==AN_STARS);
  for(int id=0;id<AN_COUNT;id++){
    int a=0,b=0; if(id==AN_CLOCK){a=9;b=41;} if(id==AN_MUSIC||id==AN_GLITCH||id==AN_ALARM)a=0;
    an.start((AnimId)id,a,b);
    uint32_t ms=1000; an.tick(ms);
    int dur=ANIM_INFO[id].durMs; int total = dur?dur:3000;
    if(id==AN_WIFI&&0) total=3000;
    int frames=0; bool endedByItself=false;
    for(int t=0;t<total+200;t+=25){
      ms+=25; an.tick(ms);
      if(!an.active()){endedByItself=true;break;}
      an.render(); frames++;
      int32_t id32=id,tt=t; fwrite(&id32,4,1,o);fwrite(&tt,4,1,o);fwrite(fb.b,1,8192,o);
    }
    if(dur){ CHECK(endedByItself); } else if(id!=AN_SLEEP){ CHECK(!endedByItself); an.stop(); for(int k=0;k<10;k++){ms+=25;an.tick(ms);} CHECK(!an.active()); }
    printf("%-10s frames=%d oob_px=%ld\n",ANIM_INFO[id].name,frames,fb.oob);
  }
  // sleep cycle: off-run, hold black, wake, on-run
  an.start(AN_SLEEP); uint32_t ms=100000; an.tick(ms);
  for(int i=0;i<60;i++){ms+=25;an.tick(ms);} an.render();
  int on=0;for(int i=0;i<8192;i++)on+=fb.b[i]; CHECK(an.active()); CHECK(an.sleeping());
  for(int t=0;t<100;t++){ms+=25;an.tick(ms);an.render();}   // hold
  CHECK(an.trigger(EV_THINKING)==false);
  CHECK(an.trigger(EV_WAKE)==true);
  for(int i=0;i<60;i++){ms+=25;an.tick(ms);} CHECK(!an.active());
  CHECK(an.trigger(EV_THINKING)); CHECK(an.id()==AN_LOADING); an.trigger(EV_STOP); for(int i=0;i<10;i++){ms+=25;an.tick(ms);} CHECK(!an.active());
  CHECK(an.trigger(EV_TIME,23,59)); CHECK(an.id()==AN_CLOCK);
  fclose(o); printf(fails?"FAILURES %d\n":"ALL OK\n",fails); return fails;
}
