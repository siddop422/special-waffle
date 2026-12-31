// Plane Crash Survival V3 - individual panels/wires, section breakup, real emergency sequence
// No external libraries. Windows + OpenGL only.
// MSVC:  cl main.cpp /EHsc /O2 /std:c++17
// MinGW: g++ main.cpp -O2 -std=c++17 -o PlaneCrashSurvival.exe -lopengl32 -lgdi32 -luser32 -static
// Controls: WASD move, Mouse look, Shift sprint, Space jump, C brace/crouch,
//           E interact (mask / extinguisher / door), Left Mouse spray extinguisher,
//           V exterior cinematic camera, P pause, R restart, Esc release mouse / quit
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#pragma comment(lib,"opengl32.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"user32.lib")

static const float PI=3.14159265f;
static float clampf(float v,float a,float b){return std::max(a,std::min(b,v));}
static float lerpf(float a,float b,float t){return a+(b-a)*t;}
static float randf(float a=0,float b=1){return a+(b-a)*(rand()%10000/9999.0f);}
static float deg(float r){return r*180.0f/PI;}
struct V3{float x,y,z;V3(float x=0,float y=0,float z=0):x(x),y(y),z(z){}
 V3 operator+(V3 o)const{return V3(x+o.x,y+o.y,z+o.z);} V3 operator-(V3 o)const{return V3(x-o.x,y-o.y,z-o.z);}
 V3 operator*(float s)const{return V3(x*s,y*s,z*s);} V3& operator+=(V3 o){x+=o.x;y+=o.y;z+=o.z;return *this;} V3& operator-=(V3 o){x-=o.x;y-=o.y;z-=o.z;return *this;} V3& operator*=(float s){x*=s;y*=s;z*=s;return *this;}
 float len()const{return sqrtf(x*x+y*y+z*z);} V3 norm()const{float l=len();return l>0.0001f?(*this)*(1.0f/l):V3();}};
static float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V3 cross(V3 a,V3 b){return V3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);}
struct Col{float r,g,b,a;Col(float r=1,float g=1,float b=1,float a=1):r(r),g(g),b(b),a(a){}
 Col mul(float s)const{return Col(clampf(r*s,0,1),clampf(g*s,0,1),clampf(b*s,0,1),a);}};
static void setCol(Col c){glColor4f(c.r,c.g,c.b,c.a);}

// ---------- game state ----------
enum Phase{CRUISE,DECOMP,DESCENT,CRASHED,WIN,DEAD};
static int phase=CRUISE;
static float gameTime=0,phaseTime=0,shake=0,altitude=8500,airspeed=250,verticalSpeed=0;
static float cabinP=75,outsideP=38,breachArea=0,smokeDensity=0,engineFire=0;
static float health=100,oxygen=100,planePitch=0,planeRoll=0,turbulence=0;
static bool masksDropped=false,maskOn=false,hasExt=false,paused=false,exteriorCam=false,braced=false;
static float extAmmo=0,extYaw=0.7f,extPitch=0.25f,extDist=58;
static bool extTaken[2]={false,false};
static const float exitZ[4]={-18,-6,6,18};
static bool doorOpen[2][4]={};
static std::string message="",interactLabel="";
static float messageTimer=0;
static V3 player(-1.28f,0,12),playerVel(0,0,0);
static float yaw=0,camPitch=0; bool grounded=true;
static V3 camRight(1,0,0),camUp(0,1,0),camFwd(0,0,-1),camEye;
static int winW=1280,winH=720; static bool mouseCaptured=true;
static GLuint fontBase=1000,fontBig=2000;

struct Particle{V3 p,v;float life,maxLife,size;Col c;int type;float rot,vr;float seed=0;};
static std::vector<Particle> particles;
struct Fire{V3 p;float intensity,fuel;bool active;};
static std::vector<Fire> fires;
struct Debris{V3 p,v,rot,rv,size;Col c;bool active,inside;float mass=1,area=1;};
static std::vector<Debris> debris;
struct Collider{float x1,x2,z1,z2;};
static std::vector<Collider> colliders;
struct Cloud{V3 p;float s;};
static std::vector<Cloud> clouds;
static Debris engineBody; static bool engineDetached=false;
struct Mask{V3 anchor,pos,vel;float len;};
static std::vector<Mask> masks;
static V3 planeAccel(0,0,0);
static float wingFlex=0.06f,flapAngle=0,spoilerAngle=0,prevPlanePitch=0,prevPlaneRoll=0;
static int partStage=0;
// individual structure: skin / wall / ceiling / floor panels + wire looms behind them
struct Panel{V3 pos,size,normal;float ry,rx,rz;int kind,ring,seg;
 float health,weakness,bend,bendVel;int state;Col c;}; // kind 0 skin 1 wall 2 ceiling 3 floor, state 0 ok 1 cracked 2 hinged 3 torn off
static std::vector<Panel> panels;
struct Wire{V3 p[7],prev[7],a,b;bool snapped,exposed;int snapAt,kind;Col c;float rest;};
static std::vector<Wire> wires;
static float sectionPower[3]={1,1,1};
static float tailDamage=0,wingDamage=0,structStress=0,alarmTimer=0;
static int emergencyStage=0,sectionStage=0,panelsTorn=0,wiresSnapped=0;
static bool alarmMuted=false;

static void showMsg(const std::string&s){message=s;messageTimer=4;}
static void spawnP(V3 p,V3 v,float life,float size,Col c,int type){
 if((int)particles.size()>9500)return;
 Particle q;q.p=p;q.v=v;q.life=life;q.maxLife=life;q.size=size;q.c=c;q.type=type;q.rot=randf(0,6.28f);q.vr=randf(-4,4);q.seed=randf(0,100);particles.push_back(q);}
static void addFire(V3 p,float inten){Fire f;f.p=p;f.intensity=inten;f.fuel=100;f.active=true;fires.push_back(f);}
static int activeFires(){int n=0;for(auto&f:fires)if(f.active&&f.intensity>0.05f)n++;return n;}
static void spawnPart(V3 p,V3 v,V3 size,Col c,float mass,float area,bool inside=false){
 Debris d;d.p=p;d.v=v;d.rot=V3(randf(0,3),randf(0,3),randf(0,3));
 d.rv=V3(randf(-2.2f,2.2f),randf(-2.2f,2.2f),randf(-2.2f,2.2f));
 d.size=size;d.c=c;d.active=true;d.inside=inside;d.mass=mass;d.area=area;debris.push_back(d);}

static int sectionOf(float z){return z<-9?0:(z>9?2:1);}
static void snapWiresNear(V3 pos,float radius,float chance){
 for(auto&w:wires){if(w.snapped)continue;
  if((w.p[3]-pos).len()<radius&&randf()<chance){
   w.snapped=true;w.snapAt=2+rand()%3;w.exposed=true;wiresSnapped++;
   int sec=sectionOf(pos.z);
   sectionPower[sec]=std::max(0.12f,sectionPower[sec]-0.28f);
   for(int i=0;i<14;i++)spawnP(w.p[w.snapAt],V3(randf(-2,2),randf(-1,3),randf(-2,2)),
    randf(0.2f,0.7f),0.05f,Col(0.65f,0.85f,1),3);}}}
static void tearPanel(Panel&p,float force){
 if(p.state==3)return;p.state=3;panelsTorn++;
 V3 vel;
 if(p.kind==0)vel=p.normal*randf(4,9)*force+V3(randf(-1,1),randf(-1,3),randf(1,6));
 else if(p.kind==1)vel=V3((p.pos.x>0?1:-1)*randf(1.5f,4.5f),randf(-1,2),randf(-2,3));
 else if(p.kind==2)vel=V3(randf(-1.2f,1.2f),randf(-2.2f,-0.6f),randf(-2,2));
 else vel=V3(randf(-1,1),randf(2,5),randf(-4,-1));
 float mass=(p.kind==0)?randf(6,14):randf(1.2f,4.5f);
 float area=std::max(0.25f,p.size.x*p.size.z+p.size.y*p.size.z);
 spawnPart(p.pos,vel,p.size,p.c,mass,area,p.kind!=0);
 snapWiresNear(p.pos,2.7f,0.55f);
 for(int i=0;i<10;i++)spawnP(p.pos,V3(randf(-2,2),randf(-1,3),randf(-2,2)),
  randf(0.25f,0.9f),randf(0.04f,0.11f),(i%2)?Col(1,0.72f,0.18f):Col(0.95f,0.78f,0.25f),3);
 for(auto&q:panels){if(q.state==3||&q==&p)continue;   // crack propagation to neighbours
  float d=(q.pos-p.pos).len();
  if(d<3.4f)q.health-=0.15f*(1.0f-d/3.4f)*force;}
 shake=std::max(shake,0.20f);}
static void damagePanelsAt(V3 pos,float radius,float amount,int kindMask=15){
 for(auto&p:panels){if(p.state==3||!(kindMask&(1<<p.kind)))continue;
  float d=(p.pos-pos).len();if(d>=radius)continue;
  p.health-=amount*(1.0f-d/radius)*randf(0.72f,1.28f);
  if(p.health<=0)tearPanel(p,1.0f);
  else if(p.health<0.38f)p.state=std::max(p.state,2);
  else if(p.health<0.68f)p.state=std::max(p.state,1);}}
// ---------- drawing helpers ----------
static void quad(V3 a,V3 b,V3 c,V3 d,Col col){setCol(col);glBegin(GL_QUADS);glVertex3f(a.x,a.y,a.z);glVertex3f(b.x,b.y,b.z);glVertex3f(c.x,c.y,c.z);glVertex3f(d.x,d.y,d.z);glEnd();}
static void box(V3 c,V3 s,Col col,float ry=0,float rx=0,float rz=0){
 glPushMatrix();glTranslatef(c.x,c.y,c.z);glRotatef(deg(ry),0,1,0);glRotatef(deg(rx),1,0,0);glRotatef(deg(rz),0,0,1);
 float x=s.x/2,y=s.y/2,z=s.z/2;
 quad(V3(-x,-y,z),V3(x,-y,z),V3(x,y,z),V3(-x,y,z),col);                 // front +z
 quad(V3(x,-y,-z),V3(-x,-y,-z),V3(-x,y,-z),V3(x,y,-z),col.mul(0.72f)); // back
 quad(V3(x,-y,z),V3(x,-y,-z),V3(x,y,-z),V3(x,y,z),col.mul(0.85f));     // right
 quad(V3(-x,-y,-z),V3(-x,-y,z),V3(-x,y,z),V3(-x,y,-z),col.mul(0.62f)); // left
 quad(V3(-x,y,z),V3(x,y,z),V3(x,y,-z),V3(-x,y,-z),col.mul(1.12f));     // top
 quad(V3(-x,-y,-z),V3(x,-y,-z),V3(x,-y,z),V3(-x,-y,z),col.mul(0.45f)); // bottom
 glPopMatrix();}
static void line3(V3 a,V3 b,Col c,float w=1){setCol(c);glLineWidth(w);glBegin(GL_LINES);glVertex3f(a.x,a.y,a.z);glVertex3f(b.x,b.y,b.z);glEnd();glLineWidth(1);}
static void cylZ(V3 c,float r,float len,Col col,int seg=20,bool caps=true){
 glPushMatrix();glTranslatef(c.x,c.y,c.z);
 for(int i=0;i<seg;i++){float a1=i*2*PI/seg,a2=(i+1)*2*PI/seg;
  float sh=0.55f+0.45f*std::max(0.0f,cosf((a1+a2)/2-0.7f));
  quad(V3(cosf(a1)*r,sinf(a1)*r,-len/2),V3(cosf(a2)*r,sinf(a2)*r,-len/2),
       V3(cosf(a2)*r,sinf(a2)*r,len/2),V3(cosf(a1)*r,sinf(a1)*r,len/2),col.mul(sh));}
 if(caps)for(int e=0;e<2;e++){float z=e?len/2:-len/2;setCol(col.mul(e?0.8f:0.35f));glBegin(GL_TRIANGLE_FAN);
  glVertex3f(0,0,z);for(int i=0;i<=seg;i++){float a=i*2*PI/seg;glVertex3f(cosf(a)*r,sinf(a)*r,z);}glEnd();}
 glPopMatrix();}
static void latheZ(float cy,float z0,float r0,float z1,float r1,Col col,int seg=28){
 for(int i=0;i<seg;i++){float a1=i*2*PI/seg,a2=(i+1)*2*PI/seg;
  float sh=0.5f+0.5f*std::max(0.0f,cosf((a1+a2)/2-0.7f));
  // blue belly stripe
  Col c=(sinf((a1+a2)/2)<-0.55f)?Col(0.08f,0.25f,0.65f):col;
  quad(V3(cosf(a1)*r0,cy+sinf(a1)*r0,z0),V3(cosf(a2)*r0,cy+sinf(a2)*r0,z0),
       V3(cosf(a2)*r1,cy+sinf(a2)*r1,z1),V3(cosf(a1)*r1,cy+sinf(a1)*r1,z1),c.mul(sh));}}

// ---------- setup ----------
static bool nearCross(float z){for(int i=0;i<4;i++)if(fabsf(z-exitZ[i])<1.15f)return true;return false;}
static void initGame(){
 phase=CRUISE;gameTime=0;phaseTime=0;shake=0;altitude=8500;airspeed=250;verticalSpeed=0;
 cabinP=75;breachArea=0;smokeDensity=0;engineFire=0;health=100;oxygen=100;
 masksDropped=false;maskOn=false;hasExt=false;extAmmo=0;paused=false;exteriorCam=false;
 extTaken[0]=extTaken[1]=false;engineDetached=false;
 for(int i=0;i<2;i++)for(int j=0;j<4;j++)doorOpen[i][j]=false;
 player=V3(-1.28f,0,12);playerVel=V3();yaw=0;camPitch=0;
 particles.clear();fires.clear();debris.clear();colliders.clear();clouds.clear();
 // seat-block colliders: 3-4-3, two clear walkable aisles at x=-1.28 and x=+1.28
 for(float z=-24;z<=24.1f;z+=0.92f){if(nearCross(z))continue;
  colliders.push_back({-3.05f,-1.61f,z-0.30f,z+0.30f});
  colliders.push_back({-0.96f, 0.96f,z-0.30f,z+0.30f});
  colliders.push_back({ 1.61f, 3.05f,z-0.30f,z+0.30f});}
 colliders.push_back({-3.05f,-1.38f,-27.35f,-27.05f}); // front bulkhead, aisle opening
 colliders.push_back({-0.72f, 3.05f,-27.35f,-27.05f});
 colliders.push_back({-3.05f,-1.38f, 26.9f,27.2f});   // rear bulkhead
 colliders.push_back({-0.72f, 3.05f, 26.9f,27.2f});
 colliders.push_back({-2.2f,2.2f,-30.2f,-29.2f});     // cockpit panel
 colliders.push_back({-1.6f,-0.35f,-29.0f,-28.0f});   // pilot seats
 colliders.push_back({ 0.35f, 1.6f,-29.0f,-28.0f});
 colliders.push_back({-3.05f,-1.65f,-26.6f,-25.2f});  // front galley (aisles clear)
 colliders.push_back({ 1.65f, 3.05f,-26.6f,-25.2f});
 colliders.push_back({-3.05f,-1.65f, 24.9f,26.3f});   // rear galley
 colliders.push_back({ 1.65f, 3.05f, 24.9f,26.3f});
 for(int i=0;i<70;i++){Cloud c;c.p=V3(randf(-160,160),randf(-70,-18),randf(-220,220));c.s=randf(10,34);clouds.push_back(c);}
 for(int i=0;i<46;i++){Debris d;d.p=V3(randf(-2.7f,2.7f),randf(0.05f,0.8f),randf(-23,23));d.v=V3();
  d.rot=V3(randf(0,3),randf(0,3),0);d.rv=V3();d.size=V3(randf(0.12f,0.4f),0.05f,randf(0.15f,0.45f));
  d.c=(i%3==0)?Col(0.9f,0.85f,0.7f):(i%3==1?Col(0.75f,0.2f,0.2f):Col(0.25f,0.4f,0.8f));
  d.active=true;d.inside=true;d.mass=randf(0.05f,0.7f);d.area=0.09f;debris.push_back(d);}
 masks.clear();partStage=0;planeAccel=V3();
 sectionPower[0]=sectionPower[1]=sectionPower[2]=1;
 tailDamage=wingDamage=structStress=alarmTimer=0;
 emergencyStage=sectionStage=panelsTorn=wiresSnapped=0;
 {float sx[10]={-2.81f,-2.33f,-1.85f,-0.72f,-0.24f,0.24f,0.72f,1.85f,2.33f,2.81f};
  for(float z=-24;z<=24.1f;z+=0.92f){if(nearCross(z))continue;
   for(int i=0;i<10;i++){Mask m;m.anchor=V3(sx[i],2.02f,z);m.pos=m.anchor;m.vel=V3();
    m.len=randf(0.48f,0.63f);masks.push_back(m);}}}
 // build plane from individual panels with wires behind them
 panels.clear();wires.clear();
 {auto addPanel=[&](V3 pos,V3 size,V3 normal,float ry,float rx,float rz,int kind,int ring,int seg,Col c){
   Panel p;p.pos=pos;p.size=size;p.normal=normal;p.ry=ry;p.rx=rx;p.rz=rz;
   p.kind=kind;p.ring=ring;p.seg=seg;p.health=1;p.weakness=randf(0.72f,1.28f);
   p.bend=0;p.bendVel=0;p.state=0;p.c=c.mul(randf(0.94f,1.03f));panels.push_back(p);};
  // outer skin: 17 rings x 18 segments, every panel separate
  for(int ring=0;ring<17;ring++){float z=-25.5f+ring*3.0f;
   for(int seg=0;seg<18;seg++){float a=-PI+(seg+0.5f)*2*PI/18;
    V3 pos(cosf(a)*3.43f,0.8f+sinf(a)*3.43f,z);
    Col c=(sinf(a)<-0.55f)?Col(0.08f,0.25f,0.65f):Col(0.90f,0.91f,0.93f);
    addPanel(pos,V3(1.13f,0.07f,2.88f),V3(cosf(a),sinf(a),0),0,0,a-PI/2,0,ring,seg,c);
    if((pos-V3(3.35f,1.45f,2.0f)).len()<3.2f)panels.back().weakness*=0.42f;}}
  // cabin wall, ceiling and floor panels
  for(int s=-1;s<=1;s+=2)for(int i=0;i<23;i++){float z=-25.3f+i*2.3f;
   addPanel(V3(s*2.96f,0.58f,z),V3(0.06f,1.08f,2.18f),V3(-s,0,0),0,0,0,1,i,s,Col(0.86f,0.87f,0.88f));
   addPanel(V3(s*2.96f,2.22f,z),V3(0.06f,0.62f,2.18f),V3(-s,0,0),0,0,0,1,i,s+2,Col(0.84f,0.85f,0.87f));}
  float ceilX[3]={-2.0f,0,2.0f};
  for(int cix=0;cix<3;cix++)for(int i=0;i<23;i++){float z=-25.3f+i*2.3f;
   float y=(cix==1)?2.66f:2.48f,rz=(cix==0)?0.42f:(cix==2?-0.42f:0);
   addPanel(V3(ceilX[cix],y,z),V3(1.90f,0.06f,2.18f),V3(0,-1,0),0,0,rz,2,i,cix,Col(0.88f,0.89f,0.90f));}
  float floorX[3]={-1.28f,0,1.28f},floorW[3]={0.92f,1.90f,0.92f};
  for(int cix=0;cix<3;cix++)for(int i=0;i<23;i++){float z=-25.3f+i*2.3f;
   addPanel(V3(floorX[cix],0.035f,z),V3(floorW[cix],0.05f,2.18f),V3(0,1,0),0,0,0,3,i,cix,
    (cix==1)?Col(0.23f,0.24f,0.30f):Col(0.45f,0.10f,0.16f));}
  // wire looms behind wall / ceiling / floor panels, verlet rope segments
  auto addWire=[&](V3 a,V3 b,Col c,int kind){
   Wire w;w.a=a;w.b=b;w.snapped=false;w.exposed=false;w.snapAt=3;w.kind=kind;w.c=c;
   w.rest=(b-a).len()/6.0f*1.045f;
   for(int i=0;i<7;i++){float t=i/6.0f;
    w.p[i]=a+(b-a)*t+V3(0,-sinf(t*PI)*0.06f,0);w.prev[i]=w.p[i];}
   wires.push_back(w);};
  Col wc[5]={Col(0.90f,0.15f,0.10f),Col(0.15f,0.45f,0.95f),Col(0.95f,0.80f,0.10f),
             Col(0.10f,0.10f,0.12f),Col(0.95f,0.50f,0.10f)};
  for(int s=-1;s<=1;s+=2){float lv[4]={0.55f,1.05f,2.05f,2.38f};
   for(int l=0;l<4;l++)for(float z=-27;z<27;z+=6)
    addWire(V3(s*3.10f,lv[l],z),V3(s*3.10f,lv[l]+randf(-0.05f,0.05f),z+6),wc[(l+(s>0?1:0))%5],1);}
  float cxw[3]={-1.6f,0,1.6f};
  for(int cix=0;cix<3;cix++)for(float z=-27;z<27;z+=6)
   addWire(V3(cxw[cix],2.70f,z),V3(cxw[cix],2.70f,z+6),wc[cix%5],2);
  for(int s=-1;s<=1;s+=2)for(float z=-27;z<27;z+=6)
   addWire(V3(s*1.28f,-0.10f,z),V3(s*1.28f,-0.10f,z+6),wc[(s>0?3:0)],3);
  for(int i=0;i<6;i++){addWire(V3(3.08f,0.45f+i*0.38f,0.4f),V3(3.08f,0.55f+i*0.38f,3.8f),wc[i%5],1);
   wires.back().exposed=false;}
  // open service looms in galleys, visible detail
  for(int e=0;e<2;e++)for(int s=-1;s<=1;s+=2)for(int i=0;i<3;i++){
   float z=e?24.8f:-26.4f;
   addWire(V3(s*2.82f,0.55f+i*0.55f,z),V3(s*2.82f,0.75f+i*0.55f,z+(e?1.5f:-1.5f)*-1),wc[i%5],1);
   wires.back().exposed=true;}}
 showMsg("Cruise flight. Walk around, find the exits and extinguishers.");
}
static void explosion(){
 phase=DECOMP;phaseTime=0;breachArea=0.55f;masksDropped=true;engineFire=1.2f;shake=1.6f;
 for(auto&m:masks){m.pos=m.anchor+V3(randf(-0.05f,0.05f),-0.06f,randf(-0.05f,0.05f));
  m.vel=V3(randf(-0.8f,0.8f),randf(-1.4f,-0.4f),randf(-0.8f,0.8f));}
 addFire(V3(2.65f,0.9f,2.0f),0.75f);addFire(V3(2.3f,0.6f,3.2f),0.5f);
 for(int i=0;i<130;i++)spawnP(V3(2.9f,1.4f,2),V3(randf(-3,7),randf(-2,4),randf(-4,4)),randf(0.3f,1.2f),randf(0.04f,0.12f),Col(1,0.75f,0.2f),3);
 for(int i=0;i<16;i++){Debris d;d.p=V3(randf(2,3.2f),randf(0.5f,2.4f),randf(0.8f,3.4f));
  d.v=V3(randf(6,16),randf(-2,5),randf(-3,7));d.rot=V3(randf(0,3),randf(0,3),0);d.rv=V3(randf(-5,5),randf(-5,5),0);
  d.size=V3(randf(0.3f,1.1f),0.06f,randf(0.3f,1.0f));d.c=Col(0.75f,0.78f,0.82f);d.active=true;d.inside=false;d.mass=randf(1.5f,7);d.area=randf(0.5f,1.4f);debris.push_back(d);}
 engineDetached=true;engineBody.p=V3(8.5f,-1.7f,-1.2f);engineBody.v=V3(7,-2,10);
 engineBody.rot=V3();engineBody.rv=V3(1.6f,0.7f,2.2f);engineBody.size=V3(2.55f,2.55f,5.0f);engineBody.mass=1900;engineBody.area=5.0f;
 engineBody.c=Col(0.8f,0.82f,0.85f);engineBody.active=true;engineBody.inside=false;
 for(int i=0;i<4;i++)spawnPart(V3(randf(2.6f,3.4f),randf(0.4f,2.5f),randf(0.6f,3.6f)),
  V3(randf(5,13),randf(-1,5),randf(-2,6)),V3(randf(0.7f,1.7f),0.07f,randf(0.7f,1.5f)),
  Col(0.82f,0.84f,0.88f),randf(2,9),randf(0.8f,1.8f));                 // light hull panels: high drag, flutter
 for(int i=0;i<3;i++)spawnPart(V3(randf(2.0f,3.0f),randf(0.5f,1.4f),randf(1.0f,3.2f)),
  V3(randf(4,9),randf(0,3),randf(-1,4)),V3(0.48f,1.05f,0.55f),Col(0.10f,0.28f,0.62f),26,0.85f); // seats: heavy
 for(int i=0;i<12;i++)spawnPart(V3(randf(2.4f,3.3f),randf(0.5f,2.6f),randf(0.5f,3.8f)),
  V3(randf(6,15),randf(0,5),randf(-2,7)),V3(0.42f,0.10f,0.42f),Col(0.95f,0.78f,0.25f),0.25f,0.35f); // insulation
 damagePanelsAt(V3(3.35f,1.45f,2.0f),3.4f,1.35f,15);
 damagePanelsAt(V3(2.9f,2.45f,2.0f),2.6f,0.90f,15);
 damagePanelsAt(V3(2.6f,0.20f,2.5f),2.4f,0.80f,15);
 sectionPower[1]=std::min(sectionPower[1],0.45f);structStress=0.65f;
 showMsg("EXPLOSION! Hull breach! Put on an oxygen mask!");
}
static void crash(){
 phase=CRASHED;phaseTime=0;altitude=0;verticalSpeed=0;airspeed=0;shake=2.2f;engineFire=0.7f;
 health-=braced?8:26;
 playerVel+=V3(randf(-2,2),3.2f,-6.0f);
 addFire(V3(-2.3f,0.8f,-25.8f),0.9f);addFire(V3(-2.2f,0.6f,9.5f),0.7f);addFire(V3(2.3f,0.8f,25.5f),0.8f);
 for(int i=0;i<180;i++)spawnP(V3(randf(-2.8f,2.8f),randf(0.2f,2.2f),randf(-24,24)),
  V3(randf(-4,4),randf(0,5),randf(-7,2)),randf(0.4f,1.6f),randf(0.05f,0.16f),Col(1,0.7f,0.15f),3);
 for(auto&d:debris)if(d.inside)d.v+=V3(randf(-3,3),randf(2,6),randf(-8,-2));
 spawnPart(V3(-3.4f,-2.8f,5),V3(randf(-9,-5),randf(4,8),randf(-8,-3)),V3(0.85f,0.85f,0.4f),Col(0.06f,0.06f,0.07f),42,0.7f);
 spawnPart(V3(15,0.4f,6.5f),V3(randf(7,12),randf(3,7),randf(-6,-1)),V3(6.5f,0.22f,2.2f),Col(0.85f,0.87f,0.90f),140,9);
 spawnPart(V3(3.2f,1.1f,-6),V3(randf(6,10),randf(2,6),randf(-5,0)),V3(0.12f,2.0f,1.05f),Col(0.88f,0.89f,0.91f),55,2.0f);
 for(int i=0;i<5;i++)spawnPart(V3(randf(-2.5f,2.5f),randf(0.5f,2.0f),randf(-16,16)),
  V3(randf(-5,5),randf(3,7),randf(-9,-4)),V3(0.48f,1.0f,0.55f),Col(0.10f,0.28f,0.62f),26,0.85f);
 damagePanelsAt(V3(-2.8f,1.2f,-20),7.0f,1.10f,15);
 damagePanelsAt(V3(2.8f,1.2f,8),7.0f,1.00f,15);
 damagePanelsAt(V3(0,2.6f,18),7.0f,1.15f,15);
 damagePanelsAt(V3(0,0.1f,-8),6.0f,0.90f,15);
 tailDamage=std::min(1.0f,tailDamage+0.55f);
 sectionPower[0]=std::min(sectionPower[0],0.25f);
 sectionPower[1]=std::min(sectionPower[1],0.18f);
 sectionPower[2]=std::min(sectionPower[2],0.22f);
 showMsg("IMPACT! Get out! Open an exit door and evacuate!");
}

static void updateAeroBody(Debris&d,float dt,float dP,V3 breachPos){
 if(!d.active)return;
 // gravity in the plane frame + pseudo-force from the plane accelerating
 V3 accel=V3(-sinf(planeRoll)*9.8f,-9.8f*cosf(planeRoll)*cosf(planePitch),sinf(planePitch)*9.8f)-planeAccel;
 if(d.inside&&phase!=CRASHED&&dP>3.0f){
  V3 to=breachPos-d.p;
  accel+=to.norm()*(clampf(dP/38.0f,0,1.35f)*14.0f/(1.0f+to.len()*0.30f));}
 if(!d.inside&&phase!=CRASHED&&phase!=WIN){
  float rho=1.225f*expf(-std::max(0.0f,altitude)/8500.0f);      // air density falls with altitude
  V3 wind(0,verticalSpeed*0.22f,airspeed*0.36f);                // relative airflow, nose to tail
  V3 vrel=wind-d.v;float sp=vrel.len();
  if(sp>0.1f){
   float dragK=0.5f*rho*1.15f*d.area/std::max(0.05f,d.mass)*sp;
   V3 dragAcc=vrel*dragK;
   if(dragAcc.len()>42)dragAcc=dragAcc.norm()*42;               // game cap, light parts still stream back fast
   accel+=dragAcc;
   V3 n=V3(sinf(d.rot.y)*cosf(d.rot.x),cosf(d.rot.x)*cosf(d.rot.z),sinf(d.rot.x)).norm();
   float aoa=dot(n,vrel.norm());
   V3 liftDir=cross(vrel,cross(n,vrel));
   if(liftDir.len()>0.01f)accel+=liftDir.norm()*
     clampf(0.5f*rho*sp*sp*aoa*d.area/std::max(0.05f,d.mass)*0.22f,-26,26); // lift from flat panels
   V3 torque=cross(n,vrel.norm())*clampf(sp*0.10f*d.area/std::max(1.0f,d.mass*0.18f),0,3.2f);
   d.rv+=torque*dt*3.0f;                                        // aerodynamic tumbling torque
   float flutter=clampf(d.area/std::max(0.05f,d.mass),0,2.0f);
   accel+=V3(sinf(gameTime*13+d.rot.x*7),cosf(gameTime*11+d.rot.y*5),0)*flutter*2.6f;}}
 d.rv*=1.0f-dt*0.22f;
 if(d.rv.len()>9)d.rv=d.rv.norm()*9;
 d.v+=accel*dt;
 if(d.v.len()>110)d.v=d.v.norm()*110;
 d.p+=d.v*dt;d.rot+=d.rv*dt;
 float fy=(d.inside&&fabsf(d.p.x)<3.15f&&d.p.z>-30&&d.p.z<28)?0.06f:
          ((phase==CRASHED||phase==WIN)?-3.45f:-95.0f);
 if(d.p.y<fy){d.p.y=fy;
  if(fabsf(d.v.y)>2.2f&&d.mass>8)shake=std::max(shake,0.18f);
  d.v.y*=(d.mass>60?-0.12f:-0.38f);d.v.x*=0.68f;d.v.z*=0.68f;d.rv*=0.55f;}
 if(d.inside&&d.p.x>3.35f)d.inside=false;
 if(d.p.y<-95||d.p.z>320||d.p.z<-320)d.active=false;
}
// ---------- update ----------
static bool keyDown(int k){return (GetAsyncKeyState(k)&0x8000)!=0;}
static bool pressed(int k,bool&prev){bool n=keyDown(k);bool r=n&&!prev;prev=n;return r;}
static float floorY(){
 bool inside=fabsf(player.x)<3.15f&&player.z>-30.5f&&player.z<28.0f;
 if(inside)return 0;
 if(phase==CRASHED||phase==WIN){
  for(int s=0;s<2;s++)for(int i=0;i<4;i++)if(doorOpen[s][i]&&fabsf(player.z-exitZ[i])<0.85f){
   float ax=fabsf(player.x);if(ax>3.1f&&ax<9.2f)return -3.5f*clampf((ax-3.1f)/6.1f,0,1);}
  return -3.5f;}
 return -200;
}
static void update(float dt){
 static bool pE=false,pV=false,pR=false,pP=false,pM=false;
 if(pressed('R',pR)){initGame();return;}
 if(pressed('P',pP))paused=!paused;
 if(pressed('V',pV))exteriorCam=!exteriorCam;
 if(pressed('M',pM)){alarmMuted=!alarmMuted;showMsg(alarmMuted?"Alarm muted.":"Alarm on.");}
 if(paused||phase==WIN||phase==DEAD){/* particles still drift below */}
 gameTime+=dt;phaseTime+=dt;if(messageTimer>0)messageTimer-=dt;
 shake=std::max(0.0f,shake-dt*0.55f);

 // phases, altitude, plane attitude
 turbulence=(phase==CRUISE)?0.15f:(phase==CRASHED?0:1.0f);
 if(phase==CRUISE&&phaseTime>14)explosion();
 if(phase==DECOMP){verticalSpeed=lerpf(verticalSpeed,-58,dt*0.4f);if(phaseTime>16){phase=DESCENT;phaseTime=0;showMsg("Emergency descent! Fight the cabin fire!");}}
 if(phase==DESCENT){verticalSpeed=lerpf(verticalSpeed,-185,dt*0.12f);airspeed=lerpf(airspeed,165,dt*0.1f);
  if(partStage==0&&phaseTime>3){partStage=1;shake=std::max(shake,0.7f);
   spawnPart(V3(24,0.9f,6.8f),V3(4,1,3),V3(7.5f,0.18f,2.6f),Col(0.86f,0.88f,0.91f),95,11);
   showMsg("Wing panel ripped off!");}
  if(partStage==1&&phaseTime>9){partStage=2;shake=std::max(shake,0.6f);
   spawnPart(V3(12,0.2f,7.6f),V3(2,0,4),V3(5.5f,0.16f,1.2f),Col(0.80f,0.82f,0.86f),60,4.5f);
   spawnPart(V3(0,3.4f,35.5f),V3(1,2,5),V3(0.25f,2.8f,2.0f),Col(0.08f,0.28f,0.70f),85,4.2f);
   showMsg("Flap and tail panel torn away!");}
  if(partStage==2&&altitude<1900){partStage=3;shake=std::max(shake,0.8f);
   spawnPart(V3(3.1f,-1.3f,16),V3(6,-1,4),V3(0.14f,1.7f,3.4f),Col(0.84f,0.86f,0.89f),70,4.6f);
   spawnPart(V3(1.8f,-1.6f,15),V3(4,-2,3),V3(2.2f,1.5f,2.6f),Col(0.55f,0.58f,0.62f),320,4.0f);
   showMsg("Cargo door gone! Containers falling!");}}
 if(phase==DECOMP||phase==DESCENT){altitude+=verticalSpeed*dt;if(altitude<=0)crash();}
 float targetRoll=(phase==CRASHED)?0.13f:sinf(gameTime*0.7f)*0.05f*turbulence+wingDamage*0.16f+sinf(gameTime*1.7f)*tailDamage*0.085f;
 float targetPitch=(phase==DESCENT)?-0.16f:(phase==CRASHED?-0.04f:sinf(gameTime*0.5f)*0.02f*turbulence)+sinf(gameTime*1.3f)*tailDamage*0.045f;
 planeRoll=lerpf(planeRoll,targetRoll,dt*1.5f);planePitch=lerpf(planePitch,targetPitch,dt*1.5f);
 {float gust=turbulence*(sinf(gameTime*2.1f)*2.3f+sinf(gameTime*5.7f)*1.15f);
  planeAccel=V3(sinf(planeRoll)*6.0f+turbulence*sinf(gameTime*3.3f)*1.9f,
   gust+(phase==DESCENT?-1.4f:0),
   (phase==CRASHED?16.0f*expf(-phaseTime*1.15f):(phase==DESCENT?-1.2f:0))
    +turbulence*sinf(gameTime*2.7f)*1.25f);
  wingFlex=(phase==CRASHED?-0.020f:0.055f+turbulence*0.034f*sinf(gameTime*2.4f)+gust*0.0075f);
  flapAngle=(phase==DESCENT?0.55f:(phase==CRASHED?0.35f:0.05f));
  spoilerAngle=(phase==DESCENT?0.72f:(phase==CRASHED?0.92f:0.0f));
  prevPlanePitch=planePitch;prevPlaneRoll=planeRoll;}

 // ---- AIR PRESSURE PHYSICS ----
 outsideP=101.325f*expf(-std::max(0.0f,altitude)/8500.0f);
 float openArea=breachArea;for(int s=0;s<2;s++)for(int i=0;i<4;i++)if(doorOpen[s][i])openArea+=1.4f;
 float dP=cabinP-outsideP;
 float flow=openArea*1.9f*sqrtf(fabsf(dP))*(dP>0?1:-1);      // air escaping / entering
 float pressurise=(openArea<0.05f)?(75.0f-cabinP)*0.25f:(75.0f-cabinP)*0.008f;
 cabinP=clampf(cabinP+(-flow+pressurise)*dt,14,105);
 dP=cabinP-outsideP;
 float oxygenFactor=clampf(cabinP/80.0f,0.12f,1.25f);          // fire + breathing depend on this
 V3 breachPos(3.05f,1.45f,2.0f);
 if(masksDropped){
  V3 gLocal(-sinf(planeRoll)*9.8f,-9.8f*cosf(planeRoll)*cosf(planePitch),sinf(planePitch)*9.8f);
  for(auto&m:masks){
   V3 anchor=m.anchor+V3(sinf(gameTime*29+m.anchor.z*3)*shake*0.012f,
                         cosf(gameTime*33+m.anchor.x*4)*shake*0.010f,0);
   V3 acc=gLocal-planeAccel;                       // plane movement throws the masks
   if(dP>3.0f){V3 to=breachPos-m.pos;
    acc+=to.norm()*(clampf(dP/38.0f,0,1.35f)*11.0f/(1.0f+to.len()*0.30f));} // decompression wind
   acc+=V3(sinf(gameTime*6.1f+m.anchor.z)*turbulence*0.75f,0,
           cosf(gameTime*5.3f+m.anchor.x*3.0f)*turbulence*0.55f);
   m.vel+=acc*dt;m.vel*=1.0f-dt*0.38f;             // air damping, long natural swing
   m.pos+=m.vel*dt;
   for(int it=0;it<2;it++){V3 d=m.pos-anchor;float dist=d.len();
    if(dist>0.0001f){V3 dir=d*(1.0f/dist);m.pos=anchor+dir*m.len;   // rigid tube constraint
     m.vel-=dir*dot(m.vel,dir);}}}}                  // remove radial velocity = true pendulum

 // ---- STRUCTURE: panels stress, crack, hinge, tear; wires swing and snap ----
 {float pressureStress=clampf(fabsf(dP)/38.0f,0,1.4f);
  structStress=clampf(pressureStress*0.55f+turbulence*0.25f+tailDamage*0.35f+wingDamage*0.30f,0,1.5f);
  for(auto&p:panels){if(p.state==3)continue;
   float heat=0;
   for(auto&f:fires)if(f.active){float fd=(f.p-p.pos).len();
    heat=std::max(heat,clampf(1.0f-fd/4.0f,0,1)*f.intensity);}
   float section=(p.pos.z>18)?tailDamage:((p.pos.z>0&&p.pos.x>0)?wingDamage:0);
   float stress=turbulence*0.22f+heat*0.55f+section*0.38f
    +pressureStress*((p.kind==0)?0.55f:(p.kind==1)?0.38f:0.18f);
   if(phase==DECOMP||phase==DESCENT){
    float bd=(p.pos-breachPos).len();
    stress+=clampf(1.0f-bd/9.0f,0,1)*0.55f;}
   if(phase!=CRUISE&&stress>p.weakness*0.72f)
    p.health-=dt*(stress-p.weakness*0.72f)*0.105f;      // slow crack growth
   float target=(p.state==2)?0.85f:((p.state==1)?0.22f:stress*0.05f);
   float drive=-planeAccel.x*p.normal.x-planeAccel.y*p.normal.y-planeAccel.z*0.12f
    +sinf(gameTime*7.0f+p.pos.z*1.7f+p.pos.x)*turbulence*0.20f;
   p.bendVel+=((target-p.bend)*22.0f-p.bendVel*3.2f+drive*2.0f)*dt; // hinge spring physics
   p.bend=clampf(p.bend+p.bendVel*dt,-0.25f,1.25f);
   if(p.health<0.68f&&p.state<1)p.state=1;
   if(p.health<0.38f&&p.state<2){p.state=2;snapWiresNear(p.pos,2.2f,0.25f);}
   if(p.state>=1&&randf()<dt*0.65f)spawnP(p.pos+p.normal*0.10f,
    p.normal*randf(1,3)+V3(0,randf(0,1.5f),0),randf(0.2f,0.6f),0.045f,Col(1,0.75f,0.2f),3);
   if(p.health<=0)tearPanel(p,1.0f);}
  // wire looms: verlet ropes pinned at junction boxes
  V3 gLocal2(-sinf(planeRoll)*9.8f,-9.8f*cosf(planeRoll)*cosf(planePitch),sinf(planePitch)*9.8f);
  for(auto&w:wires){
   if(!w.exposed&&phase!=CRUISE){
    for(auto&p:panels){if(p.state<2)continue;V3 dd=p.pos-w.p[3];
     if(dot(dd,dd)<6.25f){w.exposed=true;break;}}}
   for(int i=1;i<6;i++){
    V3 vel=(w.p[i]-w.prev[i])*0.985f;w.prev[i]=w.p[i];
    V3 acc=gLocal2-planeAccel;
    if(w.exposed&&dP>3.0f){V3 to=breachPos-w.p[i];
     acc+=to.norm()*(clampf(dP/38.0f,0,1.3f)*5.0f/(1.0f+to.len()*0.35f));}
    acc+=V3(sinf(gameTime*5.0f+i+w.a.z)*turbulence*0.8f,0,
            cosf(gameTime*4.2f+i*2+w.a.x)*turbulence*0.6f);
    w.p[i]+=vel+acc*dt*dt;}
   for(int it=0;it<3;it++){w.p[0]=w.a;w.p[6]=w.b;
    for(int i=0;i<6;i++){if(w.snapped&&i==w.snapAt)continue;
     V3 d=w.p[i+1]-w.p[i];float dist=d.len();if(dist<0.0001f)continue;
     float diff=(dist-w.rest)/dist;
     if(i==0)w.p[i+1]-=d*diff;
     else if(i==5)w.p[i]+=d*diff;
     else{w.p[i]+=d*diff*0.5f;w.p[i+1]-=d*diff*0.5f;}}}
   if(w.snapped&&sectionPower[sectionOf(w.p[3].z)]>0.18f&&randf()<dt*1.7f)
    spawnP(w.p[w.snapAt],V3(randf(-2,2),randf(-1,3),randf(-2,2)),
     randf(0.15f,0.55f),0.05f,Col(0.65f,0.85f,1),3);}}
 // ---- sections failing one after another ----
 if(phase==DECOMP&&sectionStage==0&&phaseTime>4){sectionStage=1;shake=std::max(shake,0.8f);
  damagePanelsAt(V3(-3.0f,1.4f,17),3.2f,0.95f,3);
  showMsg("Left rear wall section tearing apart!");}
 if(phase==DECOMP&&sectionStage==1&&phaseTime>9){sectionStage=2;shake=std::max(shake,0.8f);
  damagePanelsAt(V3(0,2.6f,-15),3.6f,1.0f,5);
  for(int i=0;i<6;i++)spawnPart(V3(randf(-2.3f,2.3f),2.0f,randf(-17,-13)),
   V3(randf(-1,1),randf(-1,1),randf(-2,2)),V3(0.42f,0.30f,0.55f),
   (i%2)?Col(0.75f,0.2f,0.2f):Col(0.2f,0.35f,0.8f),4,0.35f,true);
  showMsg("Ceiling section collapsing! Bags and wires falling!");}
 if(phase==DECOMP&&sectionStage==2&&phaseTime>13){sectionStage=3;shake=std::max(shake,0.7f);
  damagePanelsAt(V3(1.28f,0.1f,7),3.0f,1.0f,10);
  showMsg("Floor section buckling under the aisle!");}
 if(phase==DESCENT&&sectionStage==3&&phaseTime>5){sectionStage=4;shake=std::max(shake,0.9f);
  tailDamage=std::min(1.0f,tailDamage+0.38f);
  damagePanelsAt(V3(2.8f,2.2f,22),4.2f,1.05f,7);
  showMsg("Rear fuselage section cracking! Tail shaking!");}
 if(phase==DESCENT&&sectionStage==4&&phaseTime>11){sectionStage=5;shake=std::max(shake,0.9f);
  wingDamage=std::min(1.0f,wingDamage+0.42f);
  damagePanelsAt(V3(3.0f,-0.8f,5),4.0f,1.0f,9);
  sectionPower[1]=std::min(sectionPower[1],0.20f);
  showMsg("Wing root section tearing! Hydraulics failing!");}
 if(phase==DESCENT&&sectionStage==5&&altitude<2600){sectionStage=6;shake=std::max(shake,0.8f);
  damagePanelsAt(V3(-2.8f,1.8f,-21),3.8f,0.95f,15);
  showMsg("Front section panels ripping away!");}
 // ---- real emergency sequence: alarm + PA calls ----
 alarmTimer-=dt;
 if((phase==DECOMP||phase==DESCENT)&&alarmTimer<=0){
  if(!alarmMuted)MessageBeep(MB_ICONEXCLAMATION);alarmTimer=2.4f;}
 if(messageTimer<=0.2f){
  if(phase==CRUISE&&emergencyStage==0&&phaseTime>6){emergencyStage=1;
   showMsg("PA: Seatbelts on please, turbulence ahead.");}
  else if(phase==DECOMP&&emergencyStage<=1&&phaseTime>2.5f){emergencyStage=2;
   showMsg("CREW: Oxygen masks on! Pull the mask down!");}
  else if(phase==DECOMP&&emergencyStage==2&&phaseTime>7){emergencyStage=3;
   showMsg("CAPTAIN: Emergency descent. Electrical failures reported.");}
  else if(phase==DESCENT&&emergencyStage==3&&phaseTime>1.5f){emergencyStage=4;
   showMsg("CREW: BRACE! BRACE! Heads down, stay down!");}
  else if(phase==DESCENT&&emergencyStage==4&&phaseTime>8){emergencyStage=5;
   showMsg("CREW: Secure loose items! Prepare the cabin!");}
  else if(phase==DESCENT&&emergencyStage==5&&altitude<2200){emergencyStage=6;
   showMsg("CAPTAIN: Brace for impact!");}
  else if(phase==CRASHED&&emergencyStage<=6&&phaseTime>2.5f){emergencyStage=7;
   showMsg("CREW: Evacuate! Leave your bags! Move to the exits!");}}
 // ---- player movement / physics ----
 braced=keyDown('C')||keyDown(VK_CONTROL);
 bool inside=fabsf(player.x)<3.15f&&player.z>-30.5f&&player.z<28.0f&&player.y<3.0f;
 if(!exteriorCam&&phase!=WIN&&phase!=DEAD&&!paused){
  V3 fwd(sinf(yaw),0,-cosf(yaw)),right(cosf(yaw),0,sinf(yaw));
  V3 wish;if(keyDown('W')||keyDown(VK_UP))wish+=fwd;if(keyDown('S')||keyDown(VK_DOWN))wish-=fwd;
  if(keyDown('D')||keyDown(VK_RIGHT))wish+=right;if(keyDown('A')||keyDown(VK_LEFT))wish-=right;
  if(wish.len()>0)wish=wish.norm();
  float speed=braced?1.4f:(keyDown(VK_SHIFT)?5.4f:3.2f);
  if(oxygen<30)speed*=0.55f;
  playerVel.x=lerpf(playerVel.x,wish.x*speed,dt*(grounded?9:2));
  playerVel.z=lerpf(playerVel.z,wish.z*speed,dt*(grounded?9:2));
  // plane tilt throws loose bodies and the player around
  if(inside&&phase!=CRASHED){playerVel.x+=sinf(planeRoll)*7.0f*dt;playerVel.z+=-sinf(planePitch)*9.0f*dt;}
  if(turbulence>0.5f&&randf()<dt*2.2f)playerVel+=V3(randf(-0.7f,0.7f),randf(0,1.1f),randf(-0.7f,0.7f));
  // decompression wind: force toward the breach, stronger when close and dP is high
  if(inside&&dP>3.0f){V3 to=breachPos-V3(player.x,player.y+1,player.z);float dist=to.len();
   float force=clampf(dP/38.0f,0,1.4f)*15.0f/(1.0f+dist*0.32f);
   playerVel+=to.norm()*force*dt;
   if(player.x>2.62f&&fabsf(player.z-2.0f)<0.85f&&dP>14){player.x=3.6f;playerVel=V3(13,2,7);showMsg("You were sucked out of the breach!");}}
  playerVel.y-=9.8f*dt;
  if(keyDown(VK_SPACE)&&grounded){playerVel.y=3.4f;grounded=false;}
  player+=playerVel*dt;
  float fy=floorY();
  if(player.y<=fy){if(playerVel.y<-7)health+=playerVel.y*1.6f;player.y=fy;playerVel.y=0;grounded=true;}else grounded=false;
  // collisions with seats / galleys / bulkheads (aisles stay clear)
  if(inside|| (fabsf(player.x)<3.3f&&player.y<1.4f)){
   for(int iter=0;iter<2;iter++)for(auto&c:colliders){
    float r=0.24f,x1=c.x1-r,x2=c.x2+r,z1=c.z1-r,z2=c.z2+r;
    if(player.x>x1&&player.x<x2&&player.z>z1&&player.z<z2){
     float pl=player.x-x1,pr=x2-player.x,pb=player.z-z1,pf=z2-player.z;
     float m=std::min(std::min(pl,pr),std::min(pb,pf));
     if(m==pl)player.x=x1;else if(m==pr)player.x=x2;else if(m==pb)player.z=z1;else player.z=z2;}}
   bool atDoor=false;for(int s=0;s<2;s++)for(int i=0;i<4;i++)
     if(doorOpen[s][i]&&fabsf(player.z-exitZ[i])<0.55f)atDoor=true;
   bool atBreach=(fabsf(player.z-2.0f)<0.8f&&dP>10);
   if(!atDoor&&!atBreach)player.x=clampf(player.x,-2.80f,2.80f);
   if(fabsf(player.x)<3.15f)player.z=clampf(player.z,-29.55f,26.75f);
  }
  if(player.y<-25){health=0;}
  if(phase==CRASHED&&fabsf(player.x)>11&&player.y<=-3.4f){phase=WIN;phaseTime=0;}
 }

 // ---- interactions ----
 interactLabel="";
 int nearDoorS=-1,nearDoorI=-1;float bestDoor=1e9f;
 for(int s=0;s<2;s++)for(int i=0;i<4;i++){float dx=fabsf(player.x)-(s?2.8f:2.8f);
  float d=sqrtf(powf(fabsf(player.x)-2.8f,2)+powf(player.z-exitZ[i],2));(void)dx;
  if(d<bestDoor){bestDoor=d;nearDoorS=s;nearDoorI=i;}}
 V3 extPos[2]={V3(-2.35f,1,-25.9f),V3(2.35f,1,25.6f)};
 int nearExt=-1;for(int i=0;i<2;i++)if(!extTaken[i]&&(player-extPos[i]).len()<1.7f)nearExt=i;
 bool canMask=masksDropped&&!maskOn&&player.z>-24&&player.z<24&&fabsf(player.x)>0.45f&&fabsf(player.x)<3.1f;
 if(canMask)interactLabel="[E] Put on oxygen mask";
 else if(nearExt>=0)interactLabel="[E] Pick up fire extinguisher";
 else if(bestDoor<1.65f&&!doorOpen[nearDoorS][nearDoorI])interactLabel="[E] Open exit door";
 if(pressed('E',pE)&&phase!=WIN&&phase!=DEAD){
  if(canMask){maskOn=true;showMsg("Oxygen mask on. Breathe normally.");}
  else if(nearExt>=0){extTaken[nearExt]=true;hasExt=true;extAmmo=100;showMsg("Extinguisher ready. Hold Left Mouse to spray.");}
  else if(bestDoor<1.65f&&!doorOpen[nearDoorS][nearDoorI]){
   if(fabsf(dP)>8.0f){shake=std::max(shake,0.35f);showMsg("Door will not move! Pressure difference is too high.");}
   else{doorOpen[nearDoorS][nearDoorI]=true;showMsg(phase==CRASHED?"Exit open! Go down the slide!":"Exit open!");shake=std::max(shake,0.3f);}}
 }
 // extinguisher spray: foam particles + cooling fires in the cone
 bool spraying=hasExt&&extAmmo>0&&(keyDown(VK_LBUTTON)||keyDown('F'))&&!exteriorCam;
 if(spraying){extAmmo=std::max(0.0f,extAmmo-dt*17);
  V3 eye=player+V3(0,1.55f,0),dir(sinf(yaw)*cosf(camPitch),sinf(camPitch),-cosf(yaw)*cosf(camPitch));
  for(int i=0;i<7;i++)spawnP(eye+dir*0.4f,dir*randf(6,10)+V3(randf(-0.7f,0.7f),randf(-0.4f,0.7f),randf(-0.7f,0.7f)),
   randf(0.35f,0.8f),randf(0.08f,0.2f),Col(0.95f,0.97f,1,0.75f),2);
  for(auto&f:fires)if(f.active){V3 to=f.p-eye;float d=to.len();
   if(d<5.0f&&dot(to.norm(),dir)>0.82f){f.intensity-=dt*1.5f/(0.4f+d*0.25f);f.fuel-=dt*22;
    if(f.intensity<=0.03f){f.active=false;showMsg("Fire out!");for(int i=0;i<22;i++)
     spawnP(f.p,V3(randf(-1,1),randf(0.5f,2),randf(-1,1)),randf(0.8f,1.8f),randf(0.25f,0.55f),Col(0.55f,0.55f,0.58f,0.5f),1);}}}}

 // ---- FIRE PHYSICS: growth, spread, smoke, heat ----
 smokeDensity=0;
 static float spreadTimer=0;spreadTimer+=dt;
 for(auto&f:fires){if(!f.active)continue;
  f.intensity=clampf(f.intensity+dt*0.055f*oxygenFactor,0,1.5f);
  f.fuel-=dt*0.55f*f.intensity;if(f.fuel<=0)f.active=false;
  smokeDensity+=f.intensity*0.10f;
  if(randf()<dt*f.intensity*155)spawnP(f.p+V3(randf(-0.35f,0.35f),randf(0,0.25f),randf(-0.35f,0.35f)),
   V3(randf(-0.35f,0.35f),randf(1.4f,3.1f),randf(-0.35f,0.35f)),randf(0.45f,1.05f),randf(0.34f,0.88f),
   Col(1,randf(0.32f,0.72f),0.06f,0.82f),0);
  if(randf()<dt*f.intensity*58)spawnP(f.p+V3(0,0.55f,0),V3(randf(-0.35f,0.35f),randf(0.7f,1.4f),randf(-0.35f,0.35f)),
   randf(2.2f,4.6f),randf(0.65f,1.45f),Col(0.13f,0.13f,0.15f,0.26f),1);
  float pd=(player+V3(0,0.9f,0)-f.p).len();
  if(pd<1.25f)health-=dt*(1.25f-pd)*16.0f*f.intensity;
 }
 smokeDensity=clampf(smokeDensity,0,1);
 if(spreadTimer>4.5f){spreadTimer=0;
  if(activeFires()>0&&activeFires()<17&&oxygenFactor>0.32f&&phase!=CRUISE){
   Fire src=fires[rand()%fires.size()];
   if(src.active){V3 np=src.p+V3(randf(-1.4f,1.4f),0,randf(-1.6f,1.6f));
    np.x=clampf(np.x,-2.7f,2.7f);np.z=clampf(np.z,-25,25);np.y=0.65f;addFire(np,0.32f);}}}
 if(engineFire>0){V3 ep=engineDetached?engineBody.p:V3(8.5f,-1.7f,-1.2f);
  if(randf()<dt*engineFire*165)spawnP(ep+V3(randf(-0.7f,0.7f),randf(-0.7f,0.7f),randf(0.5f,2.2f)),
   V3(randf(-1,1),randf(-0.5f,1.5f),randf(7,15)),randf(0.45f,1.1f),randf(0.65f,1.55f),Col(1,randf(0.3f,0.65f),0.05f,0.85f),0);
  if(randf()<dt*engineFire*80)spawnP(ep+V3(0,0.5f,2),V3(0,randf(0.5f,1.5f),randf(9,16)),
   randf(2.0f,4.2f),randf(1.1f,2.6f),Col(0.11f,0.11f,0.13f,0.30f),1);}
 // airflow streaks rushing to the breach
 if(dP>4&&randf()<dt*55){V3 p(randf(-2.8f,2.6f),randf(0.3f,2.4f),randf(-22,24));
  spawnP(p,(breachPos-p).norm()*randf(7,15),randf(0.4f,1.1f),0.05f,Col(0.85f,0.92f,1,0.55f),4);}
 if(masksDropped&&randf()<dt*3)spawnP(breachPos+V3(randf(-0.2f,0.2f),randf(-0.5f,0.5f),randf(-0.5f,0.5f)),
  V3(randf(-1,1),randf(-1,1),randf(-1,1)),0.25f,0.07f,Col(0.6f,0.85f,1),3); // sparking wires

 // oxygen / health
 float o2Target=maskOn?100:(cabinP>58?100:(cabinP>46?76:(cabinP>36?46:20)));
 oxygen=clampf(oxygen+(o2Target-oxygen)*dt*(maskOn?0.55f:0.20f),0,100);
 if(oxygen<28)health-=dt*2.6f;
 if(smokeDensity>0.28f&&!maskOn&&inside)health-=dt*smokeDensity*3.2f;
 health=clampf(health,0,100);
 if(health<=0&&phase!=WIN){phase=DEAD;phaseTime=0;}

 // particles
 for(size_t i=0;i<particles.size();){Particle&q=particles[i];q.life-=dt;
  if(q.life<=0){particles[i]=particles.back();particles.pop_back();continue;}
  if(q.type==0){q.v.y+=3.4f*dt;                                     // buoyant flame with curl
   q.v.x+=sinf(gameTime*9.0f+q.seed)*2.6f*dt;
   q.v.z+=cosf(gameTime*7.3f+q.seed*1.7f)*2.2f*dt;
   q.v*=1.0f-dt*0.65f;q.size+=dt*0.95f;}
  if(q.type==1){q.v.y+=0.85f*dt;                                    // rolling smoke
   q.v.x+=sinf(gameTime*1.7f+q.seed)*0.60f*dt;
   q.v.z+=cosf(gameTime*1.35f+q.seed*2.1f)*0.50f*dt;
   if(dP>3.0f&&fabsf(q.p.x)<3.2f)q.v+=(breachPos-q.p).norm()*dt*2.4f;
   q.v*=1.0f-dt*0.30f;q.size+=dt*0.90f;
   if(q.p.y>2.48f&&fabsf(q.p.x)<3.1f){q.p.y=2.48f;q.v.y=0;        // smoke layer spreads on ceiling
    q.v.x+=(q.p.x>0?1:-1)*dt*0.85f;}}
  if(q.type==2)q.v.y-=5.5f*dt;                                     // foam falls
  if(q.type==3)q.v.y-=9.8f*dt;                                     // sparks
  if(q.type==4){V3 to=breachPos-q.p;if(to.len()<0.45f){q.life=0;}q.v+=(to.norm()*22.0f)*dt;}
  q.p+=q.v*dt;q.rot+=q.vr*dt;
  if(q.type==3&&q.p.y<0.03f&&fabsf(q.p.x)<3.2f){q.p.y=0.03f;q.v.y*=-0.45f;q.v.x*=0.7f;q.v.z*=0.7f;}
  i++;}
 // loose-object and detached-part aerodynamic physics
 for(auto&d:debris)updateAeroBody(d,dt,dP,breachPos);
 if(engineDetached&&engineBody.active)updateAeroBody(engineBody,dt,dP,breachPos);
 for(auto&c:clouds){if(phase!=CRASHED)c.p.z+=airspeed*dt*0.55f;
  if(c.p.z>240){c.p.z=-240;c.p.x=randf(-170,170);}}
}

// ---------- render: plane ----------
static void drawSeat(float x,float z,bool burned,bool damaged){
 Col seat=burned?Col(0.08f,0.07f,0.07f):Col(0.10f,0.28f,0.62f);
 float tilt=damaged?0.45f:-0.13f;
 box(V3(x,0.46f,z),V3(0.44f,0.13f,0.46f),seat);
 box(V3(x,0.88f,z+0.25f),V3(0.44f,0.86f,0.13f),seat,damaged?0.3f:0,tilt,damaged?0.25f:0);
 box(V3(x,1.34f,z+0.31f),V3(0.30f,0.20f,0.11f),burned?seat:Col(0.06f,0.16f,0.38f),0,tilt);
 {int sec=sectionOf(z);float pw=sectionPower[sec];
  Col screen=(phase==CRASHED||pw<0.25f)?Col(0.05f,0.05f,0.06f):
   ((phase==DECOMP||phase==DESCENT)?((sinf(gameTime*4.0f)>0)?Col(0.95f,0.18f,0.12f):Col(0.45f,0.08f,0.06f))
    :Col(0.25f,0.75f,0.95f).mul(pw));
  box(V3(x,1.02f,z+0.335f),V3(0.30f,0.24f,0.025f),screen);}
 box(V3(x,0.62f,z+0.335f),V3(0.34f,0.30f,0.02f),seat.mul(0.8f)); // tray table
 box(V3(x-0.24f,0.66f,z),V3(0.05f,0.07f,0.42f),Col(0.16f,0.16f,0.18f));
 box(V3(x+0.24f,0.66f,z),V3(0.05f,0.07f,0.42f),Col(0.16f,0.16f,0.18f));
 box(V3(x,0.20f,z+0.08f),V3(0.36f,0.40f,0.06f),Col(0.35f,0.36f,0.40f));
}
static void drawWires(bool exteriorView){
 for(auto&w:wires){if(!w.exposed)continue;
  if(!exteriorView&&w.kind==0)continue;
  for(int i=0;i<6;i++){if(w.snapped&&i==w.snapAt)continue;
   line3(w.p[i],w.p[i+1],w.c,2);}
  box(w.a,V3(0.13f,0.13f,0.13f),Col(0.16f,0.17f,0.20f));
  box(w.b,V3(0.13f,0.13f,0.13f),Col(0.16f,0.17f,0.20f));
  if(w.snapped){box(w.p[w.snapAt],V3(0.07f,0.07f,0.07f),Col(0.95f,0.55f,0.15f));
   box(w.p[w.snapAt+1],V3(0.07f,0.07f,0.07f),Col(0.95f,0.55f,0.15f));}}}
static void drawPanelsInterior(){
 for(auto&p:panels){if(p.kind==0)continue;
  if(p.state==3){ // torn off: dark cavity, insulation, frames behind
   box(p.pos-p.normal*0.05f,V3(p.size.x*0.96f,std::max(0.05f,p.size.y*0.96f),p.size.z*0.96f),
    Col(0.07f,0.08f,0.10f),p.ry,p.rx,p.rz);
   box(p.pos-p.normal*0.018f,V3(p.size.x*0.58f,std::max(0.04f,p.size.y*0.62f),p.size.z*0.55f),
    Col(0.95f,0.78f,0.25f),p.ry,p.rx,p.rz);
   if(p.kind==1){line3(p.pos+V3(0,-p.size.y*0.5f,-p.size.z*0.5f),
     p.pos+V3(0,p.size.y*0.5f,-p.size.z*0.5f),Col(0.55f,0.58f,0.62f),2);
    line3(p.pos+V3(0,-p.size.y*0.5f,p.size.z*0.5f),
     p.pos+V3(0,p.size.y*0.5f,p.size.z*0.5f),Col(0.55f,0.58f,0.62f),2);}
   else{line3(p.pos+V3(-p.size.x*0.5f,0,-p.size.z*0.5f),
     p.pos+V3(-p.size.x*0.5f,0,p.size.z*0.5f),Col(0.55f,0.58f,0.62f),2);
    line3(p.pos+V3(p.size.x*0.5f,0,-p.size.z*0.5f),
     p.pos+V3(p.size.x*0.5f,0,p.size.z*0.5f),Col(0.55f,0.58f,0.62f),2);}
   continue;}
  float erx=0,ery=0,erz=0;
  if(p.kind==1)ery=p.bend*0.65f*(p.pos.x>0?1:-1);
  if(p.kind==2)erz=p.bend*0.55f;
  if(p.kind==3)erx=p.bend*0.62f;
  V3 pos=p.pos+p.normal*p.bend*((p.kind==2)?0.34f:0.20f);
  box(pos,p.size,p.c.mul(0.62f+0.38f*clampf(p.health,0,1)),
   p.ry+ery,p.rx+erx,p.rz+erz);
  if(p.kind==1)box(pos+p.normal*0.045f+V3(0,0.26f,0.68f),V3(0.03f,0.13f,0.30f),
   Col(0.85f,0.22f,0.16f));
  if(p.state>=1){V3 a=pos+p.normal*0.055f+V3(-p.size.x*0.32f,-p.size.y*0.32f,-p.size.z*0.36f);
   V3 b=pos+p.normal*0.055f+V3(p.size.x*0.32f,p.size.y*0.32f,p.size.z*0.36f);
   line3(a,b,Col(0.08f,0.08f,0.10f),2);
   line3(a,V3(b.x,a.y,b.z),Col(0.08f,0.08f,0.10f),1);}}
 drawWires(false);
 // ceiling pipes, visible detail running the length of the cabin
 line3(V3(-1.62f,2.69f,-27),V3(-1.62f,2.69f,27),Col(0.15f,0.45f,0.95f),2);
 line3(V3(1.62f,2.69f,-27),V3(1.62f,2.69f,27),Col(0.90f,0.20f,0.14f),2);}
static void drawPanelsExterior(){
 for(auto&p:panels){if(p.kind!=0)continue;
  V3 tangent(-p.normal.y,p.normal.x,0);
  if(p.state==3){ // missing skin: insulation, frames and stringers exposed
   box(p.pos-p.normal*0.09f,V3(p.size.x*0.92f,0.05f,p.size.z*0.92f),
    Col(0.55f,0.46f,0.20f),0,0,p.rz);
   line3(p.pos-tangent*0.56f-p.normal*0.04f+V3(0,0,-1.44f),
         p.pos+tangent*0.56f-p.normal*0.04f+V3(0,0,-1.44f),Col(0.50f,0.53f,0.58f),2);
   line3(p.pos-tangent*0.56f-p.normal*0.04f+V3(0,0,1.44f),
         p.pos+tangent*0.56f-p.normal*0.04f+V3(0,0,1.44f),Col(0.50f,0.53f,0.58f),2);
   line3(p.pos-tangent*0.56f-p.normal*0.04f+V3(0,0,-1.44f),
         p.pos-tangent*0.56f-p.normal*0.04f+V3(0,0,1.44f),Col(0.50f,0.53f,0.58f),2);
   line3(p.pos+tangent*0.56f-p.normal*0.04f+V3(0,0,-1.44f),
         p.pos+tangent*0.56f-p.normal*0.04f+V3(0,0,1.44f),Col(0.50f,0.53f,0.58f),2);
   continue;}
  V3 pos=p.pos+p.normal*p.bend*0.28f;
  box(pos,p.size,p.c.mul(0.62f+0.38f*clampf(p.health,0,1)),
   0,p.bend*0.18f,p.rz+p.bend*0.35f);
  if(p.state<2)for(int i=0;i<4;i++){ // rivets at panel corners
   V3 rp=pos+p.normal*0.055f+tangent*((i%2)?0.48f:-0.48f)+V3(0,0,(i<2)?-1.32f:1.32f);
   box(rp,V3(0.045f,0.045f,0.045f),Col(0.55f,0.58f,0.62f));}
  if(p.state>=1){V3 a=pos+p.normal*0.06f-tangent*0.45f+V3(0,0,-1.25f);
   V3 b=pos+p.normal*0.06f+tangent*0.45f+V3(0,0,1.25f);
   line3(a,b,Col(0.08f,0.08f,0.10f),2);}}
 drawWires(true);}
static void drawInterior(){
 Col wall(0.86f,0.87f,0.88f),trim(0.10f,0.30f,0.68f);
 box(V3(0,-0.06f,0),V3(6.25f,0.12f,57.5f),Col(0.23f,0.24f,0.30f));                 // floor
 box(V3(-1.28f,0.012f,0),V3(0.65f,0.025f,54),Col(0.45f,0.10f,0.16f));               // aisle carpets
 box(V3( 1.28f,0.012f,0),V3(0.65f,0.025f,54),Col(0.45f,0.10f,0.16f));
 for(int s=-1;s<=1;s+=2){
  box(V3(s*3.08f,0.52f,0),V3(0.14f,1.05f,57),wall);                                  // lower wall
  box(V3(s*3.08f,2.28f,0),V3(0.14f,0.92f,57),wall);                                  // upper wall
  box(V3(s*3.0f,1.02f,0),V3(0.05f,0.09f,57),trim);
  for(float z=-27;z<27.5f;z+=0.92f)box(V3(s*3.08f,1.43f,z),V3(0.13f,0.78f,0.30f),wall); // window pillars
 }
 // ceiling curve + light strips over the aisles
 float cx[5]={-2.45f,-1.28f,0,1.28f,2.45f},cy[5]={2.42f,2.66f,2.74f,2.66f,2.42f},cr[5]={0.42f,0.16f,0,-0.16f,-0.42f};
 for(int i=0;i<5;i++)box(V3(cx[i],cy[i],0),V3(1.35f,0.08f,57),wall.mul(0.96f),0,0,cr[i]);
 float lightFlicker=(activeFires()>0||phase==CRASHED)?(0.78f+0.22f*sinf(gameTime*17.0f)):1.0f;
 Col light=((phase==CRASHED)?Col(1,0.25f,0.12f):Col(1,0.94f,0.78f)).mul(lightFlicker);
for(int s=-1;s<=1;s+=2)for(float z=-24;z<25;z+=4){int sec=sectionOf(z+2);
  float pw=sectionPower[sec];
  float fl=(pw<0.7f)?(0.45f+0.55f*fabsf(sinf(gameTime*23.0f+z*2))):1.0f;
  box(V3(s*1.28f,2.60f,z+2),V3(0.20f,0.035f,3.8f),light.mul(pw*fl));}
 drawPanelsInterior(); // individual wall / ceiling / floor panels + exposed wires
 // overhead bins above seat blocks only, never over aisles
 float binX[3]={-2.33f,0,2.33f},binW[3]={1.38f,1.82f,1.38f};
 for(int b=0;b<3;b++)for(float z=-24;z<25;z+=2.35f){
  if(nearCross(z))continue;
  box(V3(binX[b],2.18f,z),V3(binW[b],0.46f,2.18f),Col(0.78f,0.80f,0.84f));
  box(V3(binX[b],1.98f,z),V3(binW[b]*0.92f,0.05f,1.9f),Col(0.55f,0.57f,0.62f));
  if(((int)(z*2)+b)%4==0){float open=(phase==CRASHED?0.85f:
    turbulence*0.24f*(0.5f+0.5f*sinf(gameTime*3.0f+z+b)));
   box(V3(binX[b],1.84f,z+0.95f),V3(binW[b]*0.90f,0.44f,0.05f),Col(0.82f,0.84f,0.88f),0,open,0);}}
 // PSU panels, reading lights, vents, wall seams, window shades
 for(int b=0;b<3;b++){box(V3(binX[b],1.93f,0),V3(binW[b]*0.94f,0.06f,52),Col(0.70f,0.72f,0.76f));
  for(float z=-24;z<25;z+=0.92f){if(nearCross(z))continue;
   box(V3(binX[b]-0.35f,1.89f,z),V3(0.09f,0.035f,0.09f),light);
   box(V3(binX[b]+0.35f,1.89f,z),V3(0.16f,0.035f,0.16f),Col(0.42f,0.44f,0.48f));}}
 for(int s=-1;s<=1;s+=2){for(float z=-26;z<27;z+=2.3f)
   line3(V3(s*3.0f,0.15f,z),V3(s*3.0f,2.55f,z),Col(0.62f,0.64f,0.68f),1);
  for(float z=-25;z<26;z+=2.76f)box(V3(s*2.99f,1.62f,z),V3(0.04f,0.34f,0.52f),Col(0.78f,0.80f,0.84f));}
 // hanging cabin signs and curtains sway with plane acceleration
 for(int i=0;i<4;i++){float sway=clampf(-planeAccel.x*0.035f,-0.35f,0.35f)+sinf(gameTime*2.2f+i)*0.03f*turbulence;
  box(V3(0,2.46f,exitZ[i]),V3(1.25f,0.30f,0.07f),Col(0.08f,0.10f,0.16f),0,0,sway);
  box(V3(0,2.46f,exitZ[i]-0.05f),V3(0.85f,0.13f,0.03f),Col(0.25f,0.95f,0.55f),0,0,sway);}
 for(int e=0;e<2;e++){float z=e?26.55f:-26.75f;
  float swing=clampf(-planeAccel.z*0.045f,-0.55f,0.55f)+sinf(gameTime*2.6f+e*2)*0.05f*turbulence;
  for(int i=0;i<5;i++){box(V3(-1.72f,1.72f,z),V3(0.34f,1.45f,0.06f),Col(0.42f,0.08f,0.18f),0,swing,0);
   box(V3(-0.38f,1.72f,z),V3(0.34f,1.45f,0.06f),Col(0.42f,0.08f,0.18f),0,swing,0);break;}}
 // service cart rolls and rattles in the mid galley bay, aisles stay clear
 {float cartX=clampf(-planeAccel.x*0.025f,-0.16f,0.16f)+sinf(gameTime*1.4f)*0.05f*turbulence;
  float cartZ=-6.0f+clampf(-planeAccel.z*0.03f,-0.22f,0.22f)+cosf(gameTime*1.1f)*0.06f*turbulence;
  box(V3(cartX,0.62f,cartZ),V3(0.72f,1.05f,1.05f),Col(0.72f,0.74f,0.78f),sinf(gameTime*2.0f)*0.02f*turbulence);
  box(V3(cartX,1.18f,cartZ),V3(0.78f,0.06f,1.10f),Col(0.88f,0.89f,0.91f));
  for(int i=0;i<6;i++)box(V3(cartX-0.22f+(i%3)*0.22f,1.30f,cartZ-0.28f+(i/3)*0.5f),
   V3(0.11f,0.18f,0.11f),(i%2)?Col(0.9f,0.25f,0.2f):Col(0.95f,0.95f,0.95f));
  for(int wx=-1;wx<=1;wx+=2)for(int wz=-1;wz<=1;wz+=2)
   box(V3(cartX+wx*0.28f,0.09f,cartZ+wz*0.42f),V3(0.13f,0.18f,0.13f),Col(0.08f,0.08f,0.09f));}
 // emergency floor path lights
 if(phase!=CRUISE){float pulse=0.65f+0.35f*sinf(gameTime*6.0f);
  for(float z=-25;z<26;z+=1.84f){box(V3(-1.62f,0.035f,z),V3(0.07f,0.035f,0.28f),Col(0.15f,0.95f,0.35f).mul(pulse));
   box(V3(1.62f,0.035f,z),V3(0.07f,0.035f,0.28f),Col(0.15f,0.95f,0.35f).mul(pulse));}}
 // smoke layer hanging under the ceiling
 if(smokeDensity>0.04f){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  box(V3(0,2.52f,0),V3(6.0f,0.34f,54),Col(0.05f,0.05f,0.06f,smokeDensity*0.34f));
  glDepthMask(GL_TRUE);glDisable(GL_BLEND);}
 // red emergency warning lights + cabin crew holding on and shouting
 if(phase==DECOMP||phase==DESCENT||phase==CRASHED){
  float flash=(sinf(gameTime*7.0f)>0)?1.0f:0.18f;
  for(float z=-21;z<22;z+=7)box(V3(0,2.63f,z),V3(0.55f,0.07f,0.28f),
   Col(1,0.12f,0.08f).mul(flash));}
 for(int ci=0;ci<2;ci++){float cx=ci?1.02f:-1.02f,cz=ci?18.5f:-18.5f;
  float sway=clampf(-planeAccel.x*0.025f,-0.12f,0.12f)+sinf(gameTime*2.4f+ci*3)*0.02f*turbulence;
  float lean=(phase==DESCENT?-0.22f:(phase==CRASHED?-0.30f:-0.04f));
  Col uniform(0.08f,0.14f,0.38f),skin(0.92f,0.70f,0.54f);
  box(V3(cx-0.11f,0.42f,cz),V3(0.14f,0.84f,0.16f),uniform);
  box(V3(cx+0.11f,0.42f,cz),V3(0.14f,0.84f,0.16f),uniform);
  box(V3(cx+sway,1.12f,cz),V3(0.40f,0.62f,0.26f),uniform,0,lean,sway*1.5f);
  box(V3(cx+sway,1.38f,cz-0.10f),V3(0.30f,0.12f,0.08f),Col(0.90f,0.18f,0.14f));
  box(V3(cx+sway*1.4f,1.62f,cz+lean*0.2f),V3(0.24f,0.29f,0.24f),skin,0,lean,sway*1.8f);
  box(V3(cx+sway*1.4f,1.78f,cz+0.03f+lean*0.2f),V3(0.26f,0.10f,0.26f),Col(0.16f,0.10f,0.06f));
  bool point=(phase==CRASHED||phase==DESCENT);
  box(V3(cx-0.30f+sway,point?1.42f:1.08f,cz-0.10f),V3(0.10f,0.52f,0.10f),uniform,0,0,point?1.15f:0.45f);
  box(V3(cx+0.30f+sway,point?1.42f:1.08f,cz-0.10f),V3(0.10f,0.52f,0.10f),uniform,0,0,point?-1.15f:-0.45f);}
 // seats 3-4-3
 float seatX[10]={-2.81f,-2.33f,-1.85f,-0.72f,-0.24f,0.24f,0.72f,1.85f,2.33f,2.81f};
 for(float z=-24;z<=24.1f;z+=0.92f){if(nearCross(z))continue;
  for(int i=0;i<10;i++){bool burned=false;
   for(auto&f:fires)if(f.active&&fabsf(f.p.x-seatX[i])<0.85f&&fabsf(f.p.z-z)<0.95f)burned=true;
   bool damaged=(phase!=CRUISE&&seatX[i]>1.6f&&fabsf(z-2.0f)<1.7f)||(phase==CRASHED&&((int)(z*2)+i)%7==0);
   if(damaged&&i==9&&fabsf(z-2.0f)<0.6f)continue; // seat torn out at breach
   drawSeat(seatX[i],z,burned,damaged);}}
 // passengers: heads and bodies thrown by the same plane acceleration
 {Col clothes[6]={Col(0.75f,0.22f,0.20f),Col(0.18f,0.45f,0.75f),Col(0.20f,0.65f,0.35f),
   Col(0.92f,0.75f,0.25f),Col(0.55f,0.30f,0.70f),Col(0.88f,0.88f,0.90f)};
  Col skins[4]={Col(0.96f,0.76f,0.60f),Col(0.82f,0.58f,0.40f),Col(0.62f,0.42f,0.28f),Col(0.42f,0.28f,0.18f)};
  for(float z=-24;z<=24.1f;z+=0.92f){if(nearCross(z))continue;
   for(int i=0;i<10;i++){int h=((int)((z+30)*10)*37+i*53)%100;if(h>57)continue;
    bool burned=false;for(auto&f:fires)if(f.active&&fabsf(f.p.x-seatX[i])<0.85f&&fabsf(f.p.z-z)<0.95f)burned=true;
    bool damaged=(phase!=CRUISE&&seatX[i]>1.6f&&fabsf(z-2.0f)<1.7f);
    if(burned||damaged)continue;
    float swayX=clampf(-planeAccel.x*0.020f,-0.10f,0.10f)+sinf(gameTime*2.1f+z+i)*0.014f*turbulence;
    float bobY=sinf(gameTime*3.1f+z*2+i)*0.018f*turbulence+(phase==CRASHED?-0.07f:0);
    float lean=(phase==DESCENT?-0.30f:(phase==CRASHED?-0.42f:-0.06f))
      +clampf(planeAccel.z*0.018f,-0.22f,0.22f);
    Col cloth=clothes[h%6],skin=skins[h%4];
    box(V3(seatX[i]+swayX,0.90f+bobY,z+0.03f),V3(0.37f,0.60f,0.25f),cloth,0,lean,swayX*1.4f);
    box(V3(seatX[i]+swayX*1.5f,1.34f+bobY,z-0.02f+lean*0.22f),V3(0.23f,0.28f,0.23f),skin,0,lean,swayX*1.8f);
    box(V3(seatX[i]+swayX*1.5f,1.49f+bobY,z+0.02f+lean*0.22f),V3(0.25f,0.10f,0.25f),
      (h%3==0)?Col(0.12f,0.08f,0.05f):Col(0.35f,0.22f,0.12f),0,lean,swayX*1.8f);
    if(masksDropped)box(V3(seatX[i]+swayX*1.5f,1.30f+bobY,z-0.16f+lean*0.22f),
      V3(0.17f,0.15f,0.07f),Col(0.98f,0.78f,0.10f));
    bool panic=(phase==DECOMP||phase==DESCENT)&&(h%3==0);
    box(V3(seatX[i]-0.25f+swayX,panic?1.22f:0.82f+bobY,z-0.05f),V3(0.10f,0.48f,0.10f),cloth,0,0,panic?0.75f:0.18f);
    box(V3(seatX[i]+0.25f+swayX,panic?1.22f:0.82f+bobY,z-0.05f),V3(0.10f,0.48f,0.10f),cloth,0,0,panic?-0.75f:-0.18f);
    box(V3(seatX[i]-0.11f,0.47f,z-0.30f),V3(0.14f,0.14f,0.46f),Col(0.18f,0.20f,0.28f));
    box(V3(seatX[i]+0.11f,0.47f,z-0.30f),V3(0.14f,0.14f,0.46f),Col(0.18f,0.20f,0.28f));
    box(V3(seatX[i]+swayX,0.68f+bobY,z-0.11f),V3(0.38f,0.06f,0.04f),Col(0.12f,0.12f,0.14f));}}}
 // oxygen masks: drawn from the pendulum simulation, tube bends as it swings
 if(masksDropped)for(auto&m:masks){
  V3 dir=m.pos-m.anchor;
  V3 p1=m.anchor+dir*0.36f+V3(-m.vel.x*0.035f,0.015f,-m.vel.z*0.035f);
  V3 p2=m.anchor+dir*0.72f+V3(-m.vel.x*0.020f,0.008f,-m.vel.z*0.020f);
  line3(m.anchor,p1,Col(0.92f,0.82f,0.25f),1);
  line3(p1,p2,Col(0.92f,0.82f,0.25f),1);
  line3(p2,m.pos,Col(0.92f,0.82f,0.25f),1);
  float rx=atan2f(dir.z,-dir.y),rz=atan2f(-dir.x,-dir.y);
  box(m.pos,V3(0.16f,0.19f,0.11f),Col(0.98f,0.78f,0.10f),0,rx,rz);
  box(m.pos+V3(0,-0.055f,-0.045f),V3(0.12f,0.09f,0.05f),Col(0.85f,0.92f,0.95f,0.85f),0,rx,rz);}
 // bulkheads with aisle openings, galleys, lavatories
 for(int e=0;e<2;e++){float z=e?27.05f:-27.2f;
  box(V3(-2.22f,1.35f,z),V3(1.68f,2.7f,0.16f),wall);
  box(V3(1.17f,1.35f,z),V3(3.78f,2.7f,0.16f),wall);
  box(V3(-1.05f,2.42f,z),V3(0.72f,0.55f,0.16f),wall);}
 for(int e=0;e<2;e++){float z=e?25.6f:-25.9f;
  for(int s=-1;s<=1;s+=2){box(V3(s*2.35f,1.05f,z),V3(1.35f,2.1f,1.25f),Col(0.62f,0.65f,0.70f));
   box(V3(s*2.35f,1.45f,z+(e?-0.66f:0.66f)),V3(0.85f,0.62f,0.05f),Col(0.08f,0.08f,0.10f)); // oven
   box(V3(s*2.35f,0.72f,z+(e?-0.66f:0.66f)),V3(0.95f,0.08f,0.05f),Col(0.85f,0.86f,0.88f));}}
 // cockpit
 box(V3(0,1.18f,-29.75f),V3(4.3f,1.35f,0.55f),Col(0.13f,0.14f,0.17f),0,-0.18f);
 for(int i=0;i<6;i++){Col scr=(sectionPower[0]<0.25f)?Col(0.04f,0.05f,0.06f):
   ((phase==DECOMP||phase==DESCENT)&&(i%3==0)?Col(0.95f,0.20f,0.12f).mul(0.6f+0.4f*sinf(gameTime*9+i))
    :((i%2)?Col(0.10f,0.65f,0.85f):Col(0.15f,0.85f,0.45f)).mul(sectionPower[0]));
  box(V3(-1.55f+i*0.62f,1.42f,-29.42f),V3(0.50f,0.42f,0.04f),scr,0,-0.18f);}
 box(V3(0,2.28f,-29.0f),V3(2.6f,0.55f,1.15f),Col(0.16f,0.17f,0.20f),0,0.35f); // overhead panel
 for(int i=0;i<24;i++)box(V3(-1.05f+(i%8)*0.30f,2.08f,-29.25f+(i/8)*0.28f),V3(0.07f,0.05f,0.07f),
   (i%5==0)?Col(1,0.3f,0.15f):Col(0.75f,0.78f,0.82f));
 box(V3(0,0.62f,-28.55f),V3(0.62f,0.72f,1.5f),Col(0.18f,0.19f,0.22f));       // pedestal
 box(V3(-0.14f,1.12f,-28.75f),V3(0.07f,0.42f,0.07f),Col(0.7f,0.72f,0.75f),0,(phase==DESCENT?0.05f:0.62f)); // throttles
 box(V3( 0.14f,1.12f,-28.75f),V3(0.07f,0.42f,0.07f),Col(0.7f,0.72f,0.75f),0,(phase==DESCENT?0.05f:0.62f));
 for(int s=-1;s<=1;s+=2){drawSeat(s*0.98f,-28.45f,false,false);
  box(V3(s*0.98f,0.95f,-29.15f),V3(0.08f,0.55f,0.08f),Col(0.1f,0.1f,0.12f),0,0.45f); // yoke column
  box(V3(s*0.98f+planeRoll*0.35f,1.22f+planePitch*0.30f,-29.28f),V3(0.52f,0.09f,0.08f),Col(0.1f,0.1f,0.12f),0,0,planeRoll*1.6f);}
 // doors, exit signs, slides
 for(int s=0;s<2;s++){float side=s?1:-1;
  for(int i=0;i<4;i++){float z=exitZ[i];
   if(doorOpen[s][i]){box(V3(side*3.55f,1.15f,z+0.75f),V3(0.10f,2.05f,1.05f),wall,side*1.15f);
    box(V3(side*6.1f,-1.75f,z),V3(6.2f,0.16f,1.25f),Col(0.98f,0.55f,0.08f),0,0,side*-0.52f);} // slide
   else{box(V3(side*3.02f,1.12f,z),V3(0.10f,2.08f,1.08f),wall.mul(0.94f));
    box(V3(side*2.96f,1.58f,z),V3(0.05f,0.42f,0.34f),Col(0.10f,0.22f,0.38f));
    box(V3(side*2.94f,1.08f,z+0.34f),V3(0.06f,0.07f,0.42f),Col(0.75f,0.2f,0.12f));}
   box(V3(side*2.94f,2.32f,z),V3(0.06f,0.20f,0.62f),Col(0.1f,0.95f,0.35f));}}
 // extinguishers
 V3 ep[2]={V3(-2.35f,0.55f,-24.95f),V3(2.35f,0.55f,24.65f)};
 for(int i=0;i<2;i++)if(!extTaken[i]){cylZ(ep[i],0.11f,0.52f,Col(0.9f,0.08f,0.06f),12);
  box(ep[i]+V3(0,0.34f,0),V3(0.05f,0.16f,0.05f),Col(0.1f,0.1f,0.1f));}
 // wire bundles + ribs inside the panels
 Col wireC[4]={Col(0.9f,0.15f,0.1f),Col(0.95f,0.8f,0.1f),Col(0.15f,0.45f,0.95f),Col(0.15f,0.85f,0.35f)};
 for(int s=-1;s<=1;s+=2)for(int w=0;w<4;w++)
  line3(V3(s*2.96f,2.02f+w*0.09f,-27),V3(s*2.96f,2.02f+w*0.09f,27),wireC[w],2);
 for(float z=-26;z<27;z+=2.3f)for(int i=0;i<10;i++){float a1=i*PI/10,a2=(i+1)*PI/10;
  line3(V3(cosf(a1)*3.02f,0.75f+sinf(a1)*1.95f,z),V3(cosf(a2)*3.02f,0.75f+sinf(a2)*1.95f,z),Col(0.55f,0.58f,0.62f),1);}
 // hull breach: torn hole, bent metal, exposed sparking wires
 if(phase!=CRUISE){
  box(V3(3.10f,1.45f,2.0f),V3(0.10f,1.55f,1.75f),Col(0.02f,0.03f,0.06f));
  for(int i=0;i<9;i++){float a=i*2*PI/9;
   box(V3(3.02f,1.45f+sinf(a)*0.82f,2.0f+cosf(a)*0.92f),V3(0.05f,0.34f,0.30f),
     Col(0.72f,0.75f,0.80f),randf(-0.4f,0.4f),a,randf(-0.6f,0.6f));}
  for(int w=0;w<6;w++)line3(V3(2.94f,2.05f,0.9f+w*0.35f),
    V3(2.72f+sinf(gameTime*7+w)*0.14f,1.35f+cosf(gameTime*6+w)*0.18f,1.2f+w*0.32f),wireC[w%4],2);}
 // window glass (transparent, see wing / engine / sky)
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
 for(int s=-1;s<=1;s+=2)for(float z=-26.5f;z<27;z+=0.92f){
  if(phase!=CRUISE&&s>0&&fabsf(z-2.0f)<1.2f)continue;
  box(V3(s*3.09f,1.43f,z),V3(0.03f,0.62f,0.58f),Col(0.55f,0.78f,0.95f,0.20f));}
 glDepthMask(GL_TRUE);glDisable(GL_BLEND);
}
static void drawEngine(float x,float y,float z,bool detached){
 V3 c(x,y,z);Col body(0.82f,0.84f,0.87f);
 cylZ(c,1.28f,5.0f,body,26,false);
 cylZ(c+V3(0,0,-2.48f),1.10f,0.16f,Col(0.04f,0.04f,0.05f),26,true);
 cylZ(c+V3(0,0,0.85f),1.30f,0.55f,Col(0.08f,0.28f,0.70f),26,false);
 cylZ(c+V3(0,0,-2.62f),0.30f,0.75f,Col(0.72f,0.74f,0.78f),14,true);
 cylZ(c+V3(0,0,2.65f),0.68f,1.0f,Col(0.35f,0.36f,0.40f),18,true);
 for(int i=0;i<12;i++){float a=i*2*PI/12+gameTime*(detached?2:28);
  line3(c+V3(0,0,-2.58f),c+V3(cosf(a)*1.04f,sinf(a)*1.04f,-2.58f),Col(0.65f,0.68f,0.72f),2);}
 if(!detached)box(c+V3(0,1.48f,0.45f),V3(0.26f,1.35f,2.6f),body,0,0.18f); // pylon
}
static void drawExterior(bool shell){
 Col body(0.90f,0.91f,0.93f);
 if(shell){
  latheZ(0.8f,-36.5f,0.15f,-34,1.55f,body);latheZ(0.8f,-34,1.55f,-29,3.38f,body);
  latheZ(0.8f,-29,3.4f,-27,3.42f,body);
  latheZ(0.8f,-27,3.33f,24,3.33f,Col(0.16f,0.17f,0.20f)); // dark frames/insulation under skin panels
  latheZ(0.8f,24,3.42f,25,3.4f,body);latheZ(0.8f,25,3.4f,33,2.15f,body);latheZ(0.8f,33,2.15f,37.5f,0.45f,body);
  drawPanelsExterior(); // individual riveted skin panels, torn ones missing
  for(int s=-1;s<=1;s+=2){for(float z=-26;z<25;z+=0.92f)
    box(V3(s*3.47f,1.45f,z),V3(0.06f,0.42f,0.48f),Col(0.06f,0.14f,0.28f));
   box(V3(s*2.15f,2.35f,-32.6f),V3(0.08f,0.65f,1.5f),Col(0.05f,0.10f,0.20f),s*0.5f); // cockpit glass
   for(int i=0;i<4;i++)box(V3(s*3.48f,1.05f,exitZ[i]),V3(0.06f,2.0f,1.02f),body.mul(0.92f));}
  box(V3(0,4.65f,33.2f),V3(0.28f,5.4f,5.6f),Col(0.08f,0.28f,0.70f),0,-0.34f);       // vertical tail
  box(V3(0,6.4f,34.6f),V3(0.30f,1.5f,2.6f),Col(0.95f,0.55f,0.08f),0,-0.34f);
  for(int s=-1;s<=1;s+=2)box(V3(s*6.2f,1.85f,34.2f),V3(12.4f,0.28f,3.0f),body,s*-0.28f,0,s*0.06f);
  // cargo containers visible in the lower hold in cutaway/exterior
  for(float z=-20;z<22;z+=4.4f){box(V3(0,-1.55f,z),V3(3.6f,1.55f,3.7f),Col(0.55f,0.58f,0.62f));
   line3(V3(-1.8f,-0.85f,z-1.8f),V3(1.8f,-0.85f,z+1.8f),Col(0.25f,0.26f,0.30f),1);
   line3(V3(1.8f,-0.85f,z-1.8f),V3(-1.8f,-0.85f,z+1.8f),Col(0.25f,0.26f,0.30f),1);}
  // massive upper-deck hump with its own window line
  latheZ(3.55f,-29.5f,0.20f,-25,1.62f,body,24);
  cylZ(V3(0,3.55f,-18.5f),1.62f,13.0f,body,24,false);
  latheZ(3.55f,-12,1.62f,-6.5f,0.25f,body,24);
  for(int s=-1;s<=1;s+=2)for(float z=-26;z<-10.5f;z+=0.92f)
   box(V3(s*1.56f,3.88f,z),V3(0.06f,0.38f,0.46f),Col(0.06f,0.14f,0.28f));
  box(V3(0,-1.25f,4.5f),V3(7.4f,1.7f,11.5f),body);                    // wing root / belly fairing
  for(float z=-28;z<25;z+=4.0f)for(int i=0;i<22;i++){                // fuselage panel rings
   float a1=i*2*PI/22,a2=(i+1)*2*PI/22;
   line3(V3(cosf(a1)*3.36f,0.8f+sinf(a1)*3.36f,z),V3(cosf(a2)*3.36f,0.8f+sinf(a2)*3.36f,z),
     Col(0.62f,0.65f,0.70f),1);}
  box(V3(0,4.32f,0),V3(1.7f,0.55f,4.8f),body);                        // wifi hump
  for(int i=0;i<3;i++){box(V3(0,4.48f,-13+i*15),V3(0.10f,0.62f,0.85f),body,0,-0.25f);
   box(V3(0,-2.78f,-9+i*14),V3(0.10f,0.55f,0.75f),body,0,0.25f);}    // antennas
  for(int s=-1;s<=1;s+=2){
   box(V3(s*3.28f,-1.15f,-14),V3(0.08f,1.65f,3.3f),body.mul(0.93f),0,0,s*0.42f); // cargo doors
   box(V3(s*3.28f,-1.15f,16),V3(0.08f,1.65f,3.3f),body.mul(0.93f),0,0,s*0.42f);
   line3(V3(s*2.15f,0.85f,-31.2f),V3(s*2.35f,0.80f,-32.5f),Col(0.75f,0.77f,0.80f),2);} // pitot tubes
  cylZ(V3(0,0.92f,37.3f),0.30f,1.25f,Col(0.22f,0.23f,0.26f),14,true); // APU exhaust
  box(V3(0,4.78f,36.1f),V3(0.22f,4.5f,1.55f),Col(0.07f,0.24f,0.62f),planeRoll*0.9f,-0.20f); // rudder moves
  for(int s=-1;s<=1;s+=2)box(V3(s*6.2f,1.82f,35.9f),V3(11.5f,0.20f,1.35f),
   body.mul(0.94f),s*-0.28f,planePitch*1.35f,s*0.06f);               // elevators move
  if(sinf(gameTime*6.0f)>0.55f){box(V3(0,4.42f,2),V3(0.28f,0.28f,0.28f),Col(1,0.08f,0.05f));
   box(V3(0,-2.72f,2),V3(0.28f,0.28f,0.28f),Col(1,0.08f,0.05f));}   // red beacons
  if(fmodf(gameTime,1.0f)<0.055f){for(int s=-1;s<=1;s+=2)
    box(V3(s*36.9f,1.75f+wingFlex*7,8.9f),V3(0.34f,0.34f,0.34f),Col(1,1,1));
   box(V3(0,1.0f,37.6f),V3(0.32f,0.32f,0.32f),Col(1,1,1));}          // white strobes
 }
 // massive segmented wings: they flex under lift and turbulence
 for(int s=-1;s<=1;s+=2){
  for(int seg=0;seg<3;seg++){
   float cx=s*(8.5f+seg*11.0f);
   float cy=-0.25f+seg*0.42f+wingFlex*(seg+1)*2.4f;
   float cz=2.4f+seg*2.05f;
   float chord=6.4f-seg*1.15f;
   float flex=s*(0.040f+wingFlex*(seg+1)*0.55f);
   box(V3(cx,cy,cz),V3(11.6f,0.46f-seg*0.10f,chord),body,s*-0.24f,0,flex);
   box(V3(cx,cy-0.10f,cz+chord*0.58f),V3(11.2f,0.18f,1.25f),body.mul(0.88f),
     s*-0.24f,flapAngle,flex);                                       // flaps deploy
   if(seg>0)for(int p=0;p<3;p++)
    box(V3(cx+s*(p-1)*3.4f,cy+0.30f,cz+chord*0.22f),V3(2.7f,0.08f,1.05f),
      body.mul(0.82f),s*-0.24f,-spoilerAngle,flex);}                 // spoilers pop up
  box(V3(s*36.7f,1.55f+wingFlex*7.0f,8.9f),V3(0.24f,2.5f,1.9f),
    Col(0.08f,0.28f,0.70f),s*-0.30f,0,s*(0.16f+wingFlex*1.4f));      // winglet rides the flex
  box(V3(s*37.0f,0.95f+wingFlex*7.0f,8.9f),V3(0.27f,0.27f,0.27f),
    s<0?Col(1,0.1f,0.1f):Col(0.1f,1,0.25f));}
 drawEngine(-16.5f,-1.0f,0.2f,false);drawEngine(-8.5f,-1.7f,-1.2f,false);drawEngine(16.5f,-1.0f,0.2f,false);
 if(!(engineDetached&&engineBody.active))drawEngine(8.5f,-1.7f,-1.2f,false);
 else{glPushMatrix();glTranslatef(engineBody.p.x,engineBody.p.y,engineBody.p.z);
  glRotatef(deg(engineBody.rot.x),1,0,0);glRotatef(deg(engineBody.rot.y),0,1,0);glRotatef(deg(engineBody.rot.z),0,0,1);
  glTranslatef(-engineBody.p.x,-engineBody.p.y,-engineBody.p.z);drawEngine(engineBody.p.x,engineBody.p.y,engineBody.p.z,true);glPopMatrix();}
 // landing gear
 if(phase==DESCENT||phase==CRASHED){
  float gy=(phase==CRASHED)?-3.45f:-4.6f;
  V3 gear[3]={V3(0,gy,-27),V3(-3.4f,gy,5),V3(3.4f,gy,5)};
  for(int i=0;i<3;i++){line3(V3(gear[i].x,-1.8f,gear[i].z),gear[i]+V3(0,0.45f,0),Col(0.7f,0.72f,0.75f),5);
   for(int w=-1;w<=1;w+=2){glPushMatrix();glTranslatef(gear[i].x+w*0.34f,gear[i].y+0.42f,gear[i].z);
    glRotatef(90,0,1,0);glTranslatef(-(gear[i].x+w*0.34f),-(gear[i].y+0.42f),-gear[i].z);
    cylZ(V3(gear[i].x+w*0.34f,gear[i].y+0.42f,gear[i].z),0.42f,0.30f,Col(0.05f,0.05f,0.06f),16);glPopMatrix();}}}
}
static void softBillboard(V3 p,float rx,float ry,Col c,float rot){
 V3 r=(camRight*cosf(rot)+camUp*sinf(rot))*rx;
 V3 u=(camUp*cosf(rot)-camRight*sinf(rot))*ry;
 glBegin(GL_TRIANGLE_FAN);
 glColor4f(c.r,c.g,c.b,c.a);glVertex3f(p.x,p.y,p.z);
 glColor4f(c.r,c.g,c.b,0.0f);
 for(int i=0;i<=16;i++){float a=i*2*PI/16;V3 v=p+r*cosf(a)+u*sinf(a);
  glVertex3f(v.x,v.y,v.z);}
 glEnd();}
static void drawParticles(){
 glEnable(GL_BLEND);glDepthMask(GL_FALSE);
 // smoke first: big soft rolling puffs, normal blending
 glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 for(auto&q:particles){if(q.type!=1)continue;
  float t=clampf(q.life/q.maxLife,0,1),fade=sinf(PI*t);
  Col c=q.c;c.a*=fade;
  softBillboard(q.p,q.size,q.size*0.82f,c,q.rot+gameTime*0.12f*q.vr);
  Col c2=c;c2.a*=0.55f;c2.r+=0.10f;c2.g+=0.10f;c2.b+=0.11f;
  softBillboard(q.p+camUp*q.size*0.28f,q.size*0.62f,q.size*0.50f,c2,-q.rot);}
 // foam, sparks, airflow streaks
 for(auto&q:particles){float t=clampf(q.life/q.maxLife,0,1);Col c=q.c;c.a*=sinf(PI*t);
  if(q.type==2)softBillboard(q.p,q.size,q.size*0.9f,c,q.rot);
  else if(q.type==4)line3(q.p,q.p-q.v*0.045f,c,2);
  else if(q.type==3){line3(q.p,q.p-q.v*0.035f,c,2);
   softBillboard(q.p,q.size*1.7f,q.size*1.7f,Col(1,0.72f,0.18f,c.a*0.55f),0);}}
 // fire: additive layered soft flames with flicker and heat glow
 glBlendFunc(GL_SRC_ALPHA,GL_ONE);
 for(auto&f:fires)if(f.active){
  float flick=0.82f+0.30f*sinf(gameTime*19.0f+f.p.z*4.0f);
  softBillboard(f.p+V3(0,0.38f,0),1.75f*f.intensity*flick,2.05f*f.intensity*flick,
   Col(1,0.40f,0.07f,0.10f),0);}
 for(auto&q:particles){if(q.type!=0)continue;
  float t=clampf(q.life/q.maxLife,0,1),fade=sinf(PI*clampf(t,0,1));
  float flick=0.84f+0.30f*sinf(gameTime*23.0f+q.seed*9.0f);
  float sz=q.size*flick;
  V3 centre=q.p+camUp*sz*0.30f;                       // flames stretch upward
  softBillboard(centre,sz*1.28f,sz*1.85f,Col(0.88f,0.14f,0.02f,0.30f*fade),q.rot*0.3f);
  softBillboard(centre,sz*0.84f,sz*1.35f,Col(1,0.46f,0.06f,0.52f*fade),-q.rot*0.2f);
  softBillboard(centre-camUp*sz*0.18f,sz*0.42f,sz*0.78f,Col(1,0.92f,0.55f,0.78f*fade),0);}
 glDepthMask(GL_TRUE);glDisable(GL_BLEND);
}
// ---------- HUD ----------
static void text2(float x,float y,const std::string&s,Col c,bool big=false){
 setCol(c);glRasterPos2f(x,y);glListBase(big?fontBig:fontBase);
 glCallLists((GLsizei)s.size(),GL_UNSIGNED_BYTE,s.c_str());}
static void rect2(float x,float y,float w,float h,Col c){
 setCol(c);glBegin(GL_QUADS);glVertex2f(x,y);glVertex2f(x+w,y);glVertex2f(x+w,y+h);glVertex2f(x,y+h);glEnd();}
static void bar(float x,float y,float w,float frac,Col c,const char*label){
 char buf[64];snprintf(buf,sizeof(buf),"%s %.0f",label,frac*100);
 rect2(x,y,w,15,Col(0,0,0,0.55f));rect2(x+2,y+2,(w-4)*clampf(frac,0,1),11,c);
 text2(x,y-4,buf,Col(1,1,1));}
static std::string objective(){
 if(phase==CRUISE)return "OBJECTIVE: Explore. Find exits + extinguishers.";
 if(phase==DECOMP)return maskOn?"OBJECTIVE: Stay away from the breach!":"OBJECTIVE: PUT ON OXYGEN MASK - stand by a seat, press E";
 if(phase==DESCENT){if(!hasExt)return "OBJECTIVE: Get extinguisher from front / rear galley";
  if(activeFires()>0)return "OBJECTIVE: Put out the cabin fires!";
  return "OBJECTIVE: BRACE FOR IMPACT - hold C";}
 if(phase==CRASHED){bool any=false;for(int s=0;s<2;s++)for(int i=0;i<4;i++)any=any||doorOpen[s][i];
  return any?"OBJECTIVE: EVACUATE! Down the slide, get far away!":"OBJECTIVE: Open an exit door (E). Avoid the fire!";}
 return "";
}
static void drawHUD(){
 glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
 glOrtho(0,winW,winH,0,-1,1);glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
 glDisable(GL_DEPTH_TEST);glDisable(GL_FOG);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 // low oxygen / damage vignette + smoke
 float vig=clampf((45-oxygen)/45,0,1)*0.55f+clampf((35-health)/35,0,1)*0.4f;
 if(vig>0.02f){rect2(0,0,winW,90,Col(0.25f,0,0,vig));rect2(0,winH-90,winW,90,Col(0.25f,0,0,vig));
  rect2(0,0,90,winH,Col(0.25f,0,0,vig));rect2(winW-90,0,90,winH,Col(0.25f,0,0,vig));}
 if(smokeDensity>0.05f&&fabsf(player.x)<3.2f)rect2(0,0,winW,winH,Col(0.08f,0.08f,0.09f,smokeDensity*0.38f));
 text2(18,30,objective(),Col(1,0.92f,0.45f),true);
 char buf[256];
 snprintf(buf,sizeof(buf),"ALT %.0f m    SPEED %.0f kt    V/S %.0f m/s",altitude,airspeed*1.94f,verticalSpeed);
 text2(18,58,buf,Col(0.85f,0.95f,1));
 snprintf(buf,sizeof(buf),"CABIN PRESSURE %.1f kPa    OUTSIDE %.1f kPa    DIFF %.1f kPa",cabinP,outsideP,cabinP-outsideP);
 text2(18,80,buf,(cabinP<45)?Col(1,0.35f,0.25f):Col(0.85f,1,0.9f));
 snprintf(buf,sizeof(buf),"STRUCTURE  panels torn %d   wires snapped %d   power F/M/R %.0f/%.0f/%.0f%%",
   panelsTorn,wiresSnapped,sectionPower[0]*100,sectionPower[1]*100,sectionPower[2]*100);
  text2(18,102,buf,(panelsTorn>12)?Col(1,0.45f,0.30f):Col(0.85f,0.95f,1));
  bar(18,winH-108,210,health/100,Col(0.25f,0.9f,0.35f),"HEALTH");
 bar(18,winH-72,210,oxygen/100,Col(0.3f,0.75f,1),"OXYGEN");
 bar(18,winH-36,210,cabinP/105.0f,Col(0.95f,0.8f,0.25f),"PRESSURE");
 if(hasExt){snprintf(buf,sizeof(buf),"EXTINGUISHER %.0f%%  [Hold Left Mouse]",extAmmo);
  text2(winW-330,winH-24,buf,Col(1,0.65f,0.45f));}
 if(maskOn)text2(winW-190,winH-48,"OXYGEN MASK ON",Col(0.6f,0.95f,1));
 else if(masksDropped)text2(winW-270,winH-48,"MASKS SWINGING - GET ONE ON",Col(1,0.85f,0.35f));
 if(!interactLabel.empty())text2(winW/2-130,winH-92,interactLabel,Col(1,1,0.55f),true);
 if(messageTimer>0)text2(winW/2-(int)message.size()*5,118,message,Col(1,0.45f,0.3f),true);
 if((phase==DECOMP||phase==DESCENT)&&((int)(gameTime*2)%2==0))
  text2(winW/2-92,150,"!! EMERGENCY !!",Col(1,0.15f,0.1f),true);
 rect2(winW/2-7,winH/2-1,14,2,Col(1,1,1,0.9f));rect2(winW/2-1,winH/2-7,2,14,Col(1,1,1,0.9f));
 text2(18,winH-128,"WASD move  Mouse look  E interact  C brace  V exterior  M alarm  R restart",Col(1,1,1,0.75f));
 if(paused)text2(winW/2-55,winH/2-40,"PAUSED",Col(1,1,1),true);
 if(phase==WIN){rect2(0,0,winW,winH,Col(0,0.12f,0.05f,0.72f));
  text2(winW/2-190,winH/2-50,"YOU SURVIVED!",Col(0.45f,1,0.55f),true);
  snprintf(buf,sizeof(buf),"Health %.0f%%    Time %.0f sec    Press R to play again",health,gameTime);
  text2(winW/2-210,winH/2,buf,Col(1,1,1),true);}
 if(phase==DEAD){rect2(0,0,winW,winH,Col(0.16f,0,0,0.78f));
  text2(winW/2-130,winH/2-50,"YOU DID NOT SURVIVE",Col(1,0.3f,0.25f),true);
  text2(winW/2-150,winH/2,"Press R to try again",Col(1,1,1),true);}
 glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
 glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
}

// ---------- render ----------
static void render(){
 float skyT=clampf(altitude/8500,0,1);
 Col sky(lerpf(0.98f,0.25f,skyT),lerpf(0.55f,0.55f,skyT),lerpf(0.32f,0.95f,skyT));
 if(phase==CRASHED)sky=Col(0.55f,0.48f,0.45f);
 glClearColor(sky.r,sky.g,sky.b,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glViewport(0,0,winW,winH);
 glMatrixMode(GL_PROJECTION);glLoadIdentity();
 float f=1.0f/tanf(37.5f*PI/180),asp=(float)winW/std::max(1,winH),n=0.08f,fa=900;
 float pm[16]={f/asp,0,0,0, 0,f,0,0, 0,0,(fa+n)/(n-fa),-1, 0,0,2*fa*n/(n-fa),0};
 glLoadMatrixf(pm);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
 float shx=(randf(-1,1))*shake*0.06f,shy=(randf(-1,1))*shake*0.06f;
 V3 target;
 if(exteriorCam){camEye=V3(sinf(extYaw)*cosf(extPitch),sinf(extPitch),-cosf(extYaw)*cosf(extPitch))*extDist+V3(0,1,0);
  target=V3(0,0.5f,0);}
 else{camEye=player+V3(shx,(braced?1.12f:1.65f)+shy,0);
  target=camEye+V3(sinf(yaw)*cosf(camPitch),sinf(camPitch),-cosf(yaw)*cosf(camPitch));}
 camFwd=(target-camEye).norm();camRight=cross(camFwd,V3(0,1,0)).norm();
 if(camRight.len()<0.01f)camRight=V3(1,0,0);
 camUp=cross(camRight,camFwd);
 float roll=exteriorCam?0:planeRoll*0.75f+shx*0.6f;
 V3 r2=camRight*cosf(roll)+camUp*sinf(roll),u2=camUp*cosf(roll)-camRight*sinf(roll);
 camRight=r2;camUp=u2;
 float vm[16]={camRight.x,camUp.x,-camFwd.x,0, camRight.y,camUp.y,-camFwd.y,0,
  camRight.z,camUp.z,-camFwd.z,0, -dot(camRight,camEye),-dot(camUp,camEye),dot(camFwd,camEye),1};
 glLoadMatrixf(vm);
 glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
 glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_EXP2);
 glFogf(GL_FOG_DENSITY,exteriorCam?0.0016f:(0.004f+smokeDensity*0.030f));
 float fogC[4]={sky.r,sky.g,sky.b,1};glFogfv(GL_FOG_COLOR,fogC);
 // clouds + ground
 for(auto&c:clouds){float cy=(phase==CRASHED)?c.p.y+55:c.p.y;
  box(V3(c.p.x,cy,c.p.z),V3(c.s,c.s*0.22f,c.s*0.55f),Col(0.96f,0.97f,1,0.92f));
  box(V3(c.p.x+c.s*0.3f,cy+c.s*0.08f,c.p.z),V3(c.s*0.6f,c.s*0.2f,c.s*0.45f),Col(1,1,1,0.92f));}
 if(altitude<1600||phase==CRASHED||phase==WIN){
  float gy=(phase==CRASHED||phase==WIN)?-3.56f:-3.56f-altitude;
  box(V3(0,gy-0.5f,0),V3(900,1,900),Col(0.24f,0.42f,0.20f));
  box(V3(0,gy+0.02f,0),V3(46,0.08f,700),Col(0.16f,0.16f,0.18f));       // runway / field strip
  for(float z=-320;z<330;z+=24)box(V3(0,gy+0.08f,z),V3(1.2f,0.05f,11),Col(0.92f,0.92f,0.9f));
  for(int i=0;i<26;i++)box(V3(randf(-180,180),gy+randf(2,7),randf(-260,260)),
   V3(randf(4,13),randf(4,14),randf(4,13)),Col(0.35f,0.38f,0.42f));} // distant blocks/trees massing
 bool playerOutside=fabsf(player.x)>3.25f;
 drawExterior(exteriorCam||playerOutside);
 if(!exteriorCam)drawInterior();
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 for(auto&d:debris)if(d.active){
  if(d.v.len()>9){Col tc=d.c;tc.a=0.20f;
   box(d.p-d.v*0.035f,d.size,tc,d.rot.y,d.rot.x,d.rot.z);}
  box(d.p,d.size,d.c,d.rot.y,d.rot.x,d.rot.z);}
 glDisable(GL_BLEND);
 drawParticles();
 drawHUD();
}

// ---------- Win32 / OpenGL window ----------
static HWND hwnd=NULL;static HDC hdc=NULL;static HGLRC hglrc=NULL;
static LRESULT CALLBACK WndProc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(m==WM_SIZE){winW=LOWORD(l);winH=HIWORD(l);return 0;}
 if(m==WM_MOUSEWHEEL){extDist=clampf(extDist-(GET_WHEEL_DELTA_WPARAM(w)>0?6:-6),22,130);return 0;}
 if(m==WM_LBUTTONDOWN){mouseCaptured=true;ShowCursor(FALSE);return 0;}
 if(m==WM_KEYDOWN&&w==VK_ESCAPE){
  if(mouseCaptured){mouseCaptured=false;ShowCursor(TRUE);}else PostQuitMessage(0);return 0;}
 return DefWindowProcA(h,m,w,l);}
int WINAPI WinMain(HINSTANCE hi,HINSTANCE,LPSTR,int){
 srand((unsigned)GetTickCount());
 WNDCLASSA wc={};wc.style=CS_OWNDC;wc.lpfnWndProc=WndProc;wc.hInstance=hi;
 wc.lpszClassName="PlaneCrashSurvival";wc.hCursor=LoadCursor(NULL,IDC_ARROW);
 RegisterClassA(&wc);
 hwnd=CreateWindowA(wc.lpszClassName,"Plane Crash Survival - C++",
  WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,1280,720,NULL,NULL,hi,NULL);
 hdc=GetDC(hwnd);
 PIXELFORMATDESCRIPTOR pfd={};pfd.nSize=sizeof(pfd);pfd.nVersion=1;
 pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
 pfd.iPixelType=PFD_TYPE_RGBA;pfd.cColorBits=32;pfd.cDepthBits=24;
 SetPixelFormat(hdc,ChoosePixelFormat(hdc,&pfd),&pfd);
 hglrc=wglCreateContext(hdc);wglMakeCurrent(hdc,hglrc);
 HFONT font=CreateFontA(19,0,0,0,FW_BOLD,0,0,0,ANSI_CHARSET,0,0,ANTIALIASED_QUALITY,0,"Consolas");
 HFONT fontB=CreateFontA(30,0,0,0,FW_BOLD,0,0,0,ANSI_CHARSET,0,0,ANTIALIASED_QUALITY,0,"Consolas");
 SelectObject(hdc,font);wglUseFontBitmapsA(hdc,0,256,fontBase);
 SelectObject(hdc,fontB);wglUseFontBitmapsA(hdc,0,256,fontBig);
 initGame();ShowCursor(FALSE);
 LARGE_INTEGER freq,last;QueryPerformanceFrequency(&freq);QueryPerformanceCounter(&last);
 MSG msg={};
 while(msg.message!=WM_QUIT){
  while(PeekMessageA(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageA(&msg);}
  LARGE_INTEGER now;QueryPerformanceCounter(&now);
  float dt=clampf((float)(now.QuadPart-last.QuadPart)/(float)freq.QuadPart,0.0001f,0.033f);last=now;
  if(mouseCaptured&&GetForegroundWindow()==hwnd){
   RECT rc;GetClientRect(hwnd,&rc);POINT centre{(rc.right-rc.left)/2,(rc.bottom-rc.top)/2};
   POINT cur;GetCursorPos(&cur);POINT sc=centre;ClientToScreen(hwnd,&sc);
   float dx=(float)(cur.x-sc.x),dy=(float)(cur.y-sc.y);
   if(exteriorCam){extYaw+=dx*0.005f;extPitch=clampf(extPitch+dy*0.005f,-0.15f,1.25f);}
   else{yaw+=dx*0.0024f;camPitch=clampf(camPitch-dy*0.0024f,-1.35f,1.35f);}
   SetCursorPos(sc.x,sc.y);}
  if(!paused)update(dt);
  else{static bool pP=false;if(pressed('P',pP))paused=false;
       static bool pR=false;if(pressed('R',pR)){initGame();paused=false;}}
  render();SwapBuffers(hdc);
 }
 wglMakeCurrent(NULL,NULL);wglDeleteContext(hglrc);ReleaseDC(hwnd,hdc);
 return 0;
}
// Latest source: Plane Crash Survival V3 Windows x64 build.
