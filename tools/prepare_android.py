#!/usr/bin/env python3
"""Generate the Android SDL2/OpenGL ES 1.1 build from the single-file source ZIP."""
from __future__ import annotations
import argparse
from pathlib import Path
import zipfile

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"Expected exactly one {label} marker, found {count}")
    return source.replace(old, new, 1)

ANDROID_HEADER = r'''#ifdef __ANDROID__
#include <SDL.h>
#include <GLES/gl.h>
#include <android/log.h>
#include <cstdint>
#include <cctype>
#ifndef GL_QUADS
#define GL_QUADS 0x0007
#endif
#define VK_UP 0x26
#define VK_DOWN 0x28
#define VK_LEFT 0x25
#define VK_RIGHT 0x27
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_SPACE 0x20
#define VK_LBUTTON 0x01
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <GL/gl.h>
#pragma comment(lib,"opengl32.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"user32.lib")
#endif
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
'''

MOBILE_GL = r'''
#ifdef __ANDROID__
struct MobileVertex { GLfloat p[3]; GLfloat c[4]; };
static std::vector<MobileVertex> mobileVertices;
static std::vector<MobileVertex> mobileExpanded;
static GLenum mobileMode = GL_TRIANGLES;
static GLfloat mobileCurrentColor[4] = {1,1,1,1};
static void mobileSetColor(Col c) {
    mobileCurrentColor[0]=c.r; mobileCurrentColor[1]=c.g;
    mobileCurrentColor[2]=c.b; mobileCurrentColor[3]=c.a;
    glColor4f(c.r,c.g,c.b,c.a);
}
static void mobileBegin(GLenum mode) { mobileMode=mode; mobileVertices.clear(); }
static void mobileVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    MobileVertex v{{x,y,z},{mobileCurrentColor[0],mobileCurrentColor[1],mobileCurrentColor[2],mobileCurrentColor[3]}};
    mobileVertices.push_back(v);
}
static void mobileVertex2f(GLfloat x, GLfloat y) { mobileVertex3f(x,y,0.0f); }
static void mobileEnd() {
    if (mobileVertices.empty()) return;
    const MobileVertex* data=mobileVertices.data();
    GLsizei count=(GLsizei)mobileVertices.size();
    GLenum mode=mobileMode;
    if (mode==GL_QUADS) {
        mobileExpanded.clear();
        mobileExpanded.reserve((mobileVertices.size()/4)*6);
        for (size_t i=0;i+3<mobileVertices.size();i+=4) {
            mobileExpanded.push_back(mobileVertices[i]);
            mobileExpanded.push_back(mobileVertices[i+1]);
            mobileExpanded.push_back(mobileVertices[i+2]);
            mobileExpanded.push_back(mobileVertices[i]);
            mobileExpanded.push_back(mobileVertices[i+2]);
            mobileExpanded.push_back(mobileVertices[i+3]);
        }
        data=mobileExpanded.data(); count=(GLsizei)mobileExpanded.size(); mode=GL_TRIANGLES;
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3,GL_FLOAT,sizeof(MobileVertex),data->p);
    glColorPointer(4,GL_FLOAT,sizeof(MobileVertex),data->c);
    glDrawArrays(mode,0,count);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}
#define glBegin mobileBegin
#define glEnd mobileEnd
#define glVertex3f mobileVertex3f
#define glVertex2f mobileVertex2f
#endif
'''

MOBILE_FONT = r'''static const unsigned char* mobileGlyph(char ch) {
    static const unsigned char blank[7]={0,0,0,0,0,0,0};
    static const unsigned char question[7]={14,17,1,2,4,0,4};
    static const unsigned char letters[36][7]={
      {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
      {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
      {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
      {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
      {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
      {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
      {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
      {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
      {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
      {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
      {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
      {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
      {14,17,17,15,1,1,14}
    };
    static const unsigned char dot[7]={0,0,0,0,0,4,4};
    static const unsigned char colon[7]={0,4,4,0,4,4,0};
    static const unsigned char dash[7]={0,0,0,31,0,0,0};
    static const unsigned char slash[7]={1,2,2,4,8,8,16};
    static const unsigned char bang[7]={4,4,4,4,4,0,4};
    static const unsigned char percent[7]={17,2,4,8,17,0,0};
    static const unsigned char lbracket[7]={14,8,8,8,8,8,14};
    static const unsigned char rbracket[7]={14,2,2,2,2,2,14};
    static const unsigned char apostrophe[7]={4,4,2,0,0,0,0};
    static const unsigned char plus[7]={0,4,4,31,4,4,0};
    static const unsigned char comma[7]={0,0,0,0,4,4,8};
    static const unsigned char questionMark[7]={14,17,1,2,4,0,4};
    unsigned char c=(unsigned char)std::toupper((unsigned char)ch);
    if(c>='A'&&c<='Z') return letters[c-'A'];
    if(c>='0'&&c<='9') return letters[26+c-'0'];
    switch(c) {
      case ' ': return blank; case '.': return dot; case ':': return colon; case '-': return dash;
      case '/': return slash; case '!': return bang; case '%': return percent; case '[': return lbracket;
      case ']': return rbracket; case '\'': return apostrophe; case '+': return plus; case ',': return comma;
      case '?': return questionMark; default: return question;
    }
}
static void text2(float x,float y,const std::string& s,Col c,bool big=false) {
    const float scale=big?2.45f:1.85f;
    setCol(c); glBegin(GL_QUADS);
    float pen=x;
    for(char ch:s) {
        const unsigned char* rows=mobileGlyph(ch);
        for(int row=0;row<7;row++) for(int col=0;col<5;col++) {
            if(rows[row]&(1u<<(4-col))) {
                float px=pen+col*scale, py=y+row*scale;
                glVertex2f(px,py); glVertex2f(px+scale,py);
                glVertex2f(px+scale,py+scale); glVertex2f(px,py+scale);
            }
        }
        pen+=6.0f*scale;
    }
    glEnd();
}
'''

MOBILE_PLATFORM = r'''#ifdef __ANDROID__
// ---------- Android touch input ----------
enum MobileButton { MB_USE, MB_SPRAY, MB_BRACE, MB_RUN, MB_JUMP, MB_CAMERA, MB_PAUSE, MB_RESTART, MB_COUNT };
static bool mobileButtons[MB_COUNT]={};
static SDL_FingerID mobileButtonFinger[MB_COUNT]={};
static bool mobileJoyActive=false, mobileLookActive=false;
static SDL_FingerID mobileJoyFinger=0, mobileLookFinger=0;
static float mobileJoyStartX=0, mobileJoyStartY=0, mobileJoyX=0, mobileJoyY=0;
static bool mobileMouseDown=false;
static bool mobileKeyDown(int k) {
    const Uint8* keys=SDL_GetKeyboardState(nullptr);
    auto key=[&](SDL_Scancode sc){return keys && keys[sc]!=0;};
    switch(k) {
      case 'W': return key(SDL_SCANCODE_W)||key(SDL_SCANCODE_UP)||mobileJoyY<-0.22f;
      case 'S': return key(SDL_SCANCODE_S)||key(SDL_SCANCODE_DOWN)||mobileJoyY>0.22f;
      case 'A': return key(SDL_SCANCODE_A)||key(SDL_SCANCODE_LEFT)||mobileJoyX<-0.22f;
      case 'D': return key(SDL_SCANCODE_D)||key(SDL_SCANCODE_RIGHT)||mobileJoyX>0.22f;
      case VK_UP: return key(SDL_SCANCODE_UP)||mobileJoyY<-0.22f;
      case VK_DOWN: return key(SDL_SCANCODE_DOWN)||mobileJoyY>0.22f;
      case VK_LEFT: return key(SDL_SCANCODE_LEFT)||mobileJoyX<-0.22f;
      case VK_RIGHT: return key(SDL_SCANCODE_RIGHT)||mobileJoyX>0.22f;
      case VK_SHIFT: return key(SDL_SCANCODE_LSHIFT)||key(SDL_SCANCODE_RSHIFT)||mobileButtons[MB_RUN];
      case VK_CONTROL: return key(SDL_SCANCODE_LCTRL)||key(SDL_SCANCODE_RCTRL)||mobileButtons[MB_BRACE];
      case VK_SPACE: return key(SDL_SCANCODE_SPACE)||mobileButtons[MB_JUMP];
      case VK_LBUTTON: return mobileMouseDown||mobileButtons[MB_SPRAY];
      case 'E': return key(SDL_SCANCODE_E)||mobileButtons[MB_USE];
      case 'F': return key(SDL_SCANCODE_F)||mobileButtons[MB_SPRAY];
      case 'C': return key(SDL_SCANCODE_C)||mobileButtons[MB_BRACE];
      case 'V': return key(SDL_SCANCODE_V)||mobileButtons[MB_CAMERA];
      case 'P': return key(SDL_SCANCODE_P)||mobileButtons[MB_PAUSE];
      case 'R': return key(SDL_SCANCODE_R)||mobileButtons[MB_RESTART];
      default: return false;
    }
}
static void applyLookDelta(float dx,float dy) {
    if(exteriorCam) { extYaw+=dx*0.0065f; extPitch=clampf(extPitch+dy*0.0065f,-0.15f,1.25f); }
    else { yaw+=dx*0.0060f; camPitch=clampf(camPitch-dy*0.0060f,-1.35f,1.35f); }
}
static void mobileButtonRect(int id,float&x,float&y,float&w,float&h) {
    float s=clampf((float)winH/720.0f,0.58f,1.25f),m=12.0f*s;
    w=76.0f*s; h=56.0f*s;
    switch(id) {
      case MB_USE:     x=winW-2*w-2*m; y=winH-2*h-2*m; break;
      case MB_SPRAY:   x=winW-w-m;     y=winH-3*h-3*m; break;
      case MB_BRACE:   x=winW-w-m;     y=winH-h-m; break;
      case MB_RUN:     x=winW-3*w-3*m; y=winH-h-m; break;
      case MB_JUMP:    x=winW-3*w-3*m; y=winH-2*h-2*m; break;
      case MB_CAMERA:  x=winW-w-m;     y=winH-4*h-4*m; break;
      case MB_PAUSE:   x=winW-w-m;     y=m; break;
      default:         x=winW-2*w-2*m; y=m; break;
    }
}
static int mobileHitButton(float x,float y) {
    for(int i=0;i<MB_COUNT;i++) { float bx,by,bw,bh; mobileButtonRect(i,bx,by,bw,bh);
      if(x>=bx&&x<=bx+bw&&y>=by&&y<=by+bh)return i; }
    return -1;
}
static void mobileTouchEvent(const SDL_TouchFingerEvent& f,bool down,bool up) {
    float x=f.x*winW,y=f.y*winH;
    if(down) {
        int button=mobileHitButton(x,y);
        if(button>=0) { mobileButtons[button]=true; mobileButtonFinger[button]=f.fingerId; return; }
        if(x<winW*0.43f && y>winH*0.42f && !mobileJoyActive) {
            mobileJoyActive=true; mobileJoyFinger=f.fingerId; mobileJoyStartX=x; mobileJoyStartY=y; mobileJoyX=mobileJoyY=0; return;
        }
        if(x>winW*0.40f && !mobileLookActive) { mobileLookActive=true; mobileLookFinger=f.fingerId; return; }
    }
    if(up) {
        for(int i=0;i<MB_COUNT;i++) if(mobileButtons[i]&&mobileButtonFinger[i]==f.fingerId) mobileButtons[i]=false;
        if(mobileJoyActive&&mobileJoyFinger==f.fingerId){mobileJoyActive=false;mobileJoyX=mobileJoyY=0;}
        if(mobileLookActive&&mobileLookFinger==f.fingerId)mobileLookActive=false;
        return;
    }
    if(mobileJoyActive&&mobileJoyFinger==f.fingerId) {
        float radius=70.0f*clampf((float)winH/720.0f,0.58f,1.25f);
        mobileJoyX=clampf((x-mobileJoyStartX)/radius,-1,1);
        mobileJoyY=clampf((y-mobileJoyStartY)/radius,-1,1);
    } else if(mobileLookActive&&mobileLookFinger==f.fingerId) {
        applyLookDelta(f.dx*winW,f.dy*winH);
    }
}
static void mobileDrawCircle(float cx,float cy,float radius,Col color) {
    setCol(color);glBegin(GL_TRIANGLE_FAN);glVertex2f(cx,cy);
    for(int i=0;i<=28;i++){float a=(float)i*6.2831853f/28.0f;glVertex2f(cx+cosf(a)*radius,cy+sinf(a)*radius);}glEnd();
}
static void drawMobileControls() {
    float s=clampf((float)winH/720.0f,0.58f,1.25f);
    float jx=92.0f*s,jy=winH-94.0f*s,jr=65.0f*s;
    mobileDrawCircle(jx,jy,jr,Col(0.03f,0.06f,0.09f,0.42f));
    mobileDrawCircle(jx,jy,jr*0.72f,Col(0.45f,0.62f,0.75f,0.20f));
    mobileDrawCircle(jx+mobileJoyX*jr*0.62f,jy+mobileJoyY*jr*0.62f,jr*0.28f,Col(0.78f,0.88f,0.98f,0.58f));
    const char* labels[MB_COUNT]={"USE","SPRAY","BRACE","RUN","JUMP","CAM","PAUSE","RESET"};
    for(int i=0;i<MB_COUNT;i++) {
        float x,y,w,h;mobileButtonRect(i,x,y,w,h);
        bool active=mobileButtons[i];
        rect2(x,y,w,h,active?Col(0.12f,0.54f,0.72f,0.82f):Col(0.02f,0.05f,0.08f,0.55f));
        text2(x+7.0f*s,y+19.0f*s,labels[i],Col(1,1,1),false);
    }
    text2(18.0f*s,winH-185.0f*s,"MOVE",Col(1,1,1,0.72f),false);
    text2(winW*0.43f,winH-28.0f*s,"DRAG RIGHT SIDE TO LOOK",Col(1,1,1,0.65f),false);
}
#else
'''

ANDROID_LOOP = r'''#ifdef __ANDROID__
int main(int argc,char** argv) {
    (void)argc;(void)argv;
    SDL_SetHint(SDL_HINT_ORIENTATIONS,"LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON,"1");
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS|SDL_INIT_TIMER)!=0) return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,16);
    SDL_Window* window=SDL_CreateWindow("Plane Crash Survival",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
        1280,720,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN|SDL_WINDOW_ALLOW_HIGHDPI|SDL_WINDOW_SHOWN);
    if(!window){SDL_Quit();return 2;}
    SDL_GLContext context=SDL_GL_CreateContext(window);
    if(!context){SDL_DestroyWindow(window);SDL_Quit();return 3;}
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(window,&winW,&winH);
    glViewport(0,0,winW,winH);
    glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    srand((unsigned)SDL_GetTicks());
    initGame();
    Uint64 last=SDL_GetPerformanceCounter();
    const double freq=(double)SDL_GetPerformanceFrequency();
    bool running=true;
    static bool pP=false,pR=false;
    while(running) {
        SDL_Event ev;
        while(SDL_PollEvent(&ev)) {
            if(ev.type==SDL_QUIT) running=false;
            else if(ev.type==SDL_WINDOWEVENT) {
                if(ev.window.event==SDL_WINDOWEVENT_SIZE_CHANGED||ev.window.event==SDL_WINDOWEVENT_RESIZED) {
                    SDL_GL_GetDrawableSize(window,&winW,&winH);glViewport(0,0,winW,winH);
                }
            } else if(ev.type==SDL_FINGERDOWN) mobileTouchEvent(ev.tfinger,true,false);
            else if(ev.type==SDL_FINGERMOTION) mobileTouchEvent(ev.tfinger,false,false);
            else if(ev.type==SDL_FINGERUP) mobileTouchEvent(ev.tfinger,false,true);
            else if(ev.type==SDL_MOUSEBUTTONDOWN&&ev.button.button==SDL_BUTTON_LEFT) mobileMouseDown=true;
            else if(ev.type==SDL_MOUSEBUTTONUP&&ev.button.button==SDL_BUTTON_LEFT) mobileMouseDown=false;
            else if(ev.type==SDL_MOUSEMOTION&&!(ev.motion.which==SDL_TOUCH_MOUSEID)) applyLookDelta((float)ev.motion.xrel,(float)ev.motion.yrel);
            else if(ev.type==SDL_APP_WILLENTERBACKGROUND) paused=true;
        }
        Uint64 now=SDL_GetPerformanceCounter();
        float dt=clampf((float)((double)(now-last)/freq),0.0001f,0.033f);last=now;
        if(!paused) update(dt);
        else { if(pressed('P',pP))paused=false; if(pressed('R',pR)){initGame();paused=false;} }
        render();
        SDL_GL_SwapWindow(window);
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
    return 0;
}
#else
'''

def main() -> None:
    ap=argparse.ArgumentParser()
    ap.add_argument("--source",required=True,type=Path)
    ap.add_argument("--output",required=True,type=Path)
    args=ap.parse_args()
    with zipfile.ZipFile(args.source) as z:
        names=[n for n in z.namelist() if n.lower().endswith("main.cpp")]
        if len(names)!=1: raise SystemExit(f"Expected one main.cpp in source archive, got {names}")
        source=z.read(names[0]).decode("utf-8-sig")

    old_header='''#define WIN32_LEAN_AND_MEAN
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
#pragma comment(lib,"user32.lib")'''
    source=replace_once(source,old_header,ANDROID_HEADER,"platform include block")
    source=replace_once(source,
        'static void setCol(Col c){glColor4f(c.r,c.g,c.b,c.a);}',
        '''#ifdef __ANDROID__
static void mobileSetColor(Col c);
#endif
static void setCol(Col c){
#ifdef __ANDROID__
 mobileSetColor(c);
#else
 glColor4f(c.r,c.g,c.b,c.a);
#endif
}'''+MOBILE_GL,
        "color helper")
    source=replace_once(source,
        'static bool keyDown(int k){return (GetAsyncKeyState(k)&0x8000)!=0;}',
        '''#ifdef __ANDROID__
static bool mobileKeyDown(int k);
#endif
static bool keyDown(int k){
#ifdef __ANDROID__
 return mobileKeyDown(k);
#else
 return (GetAsyncKeyState(k)&0x8000)!=0;
#endif
}''',
        "keyboard input helper")
    source=replace_once(source,
        '''static void text2(float x,float y,const std::string&s,Col c,bool big=false){
 setCol(c);glRasterPos2f(x,y);glListBase(big?fontBig:fontBase);
 glCallLists((GLsizei)s.size(),GL_UNSIGNED_BYTE,s.c_str());}''',
        '''#ifdef __ANDROID__
'''+MOBILE_FONT+'''#else
static void text2(float x,float y,const std::string&s,Col c,bool big=false){
 setCol(c);glRasterPos2f(x,y);glListBase(big?fontBig:fontBase);
 glCallLists((GLsizei)s.size(),GL_UNSIGNED_BYTE,s.c_str());}
#endif''',
        "font renderer")
    source=replace_once(source,
        'static void bar(float x,float y,float w,float frac,Col c,const char*label){',
        MOBILE_PLATFORM+'''#endif
static void bar(float x,float y,float w,float frac,Col c,const char*label){''',
        "touch-control helpers")
    source=replace_once(source,
        '  glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);\n  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);',
        '''#ifdef __ANDROID__
  drawMobileControls();
#endif
  glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);''',
        "touch HUD overlay")

    marker='// ---------- Win32 / OpenGL window ----------'
    if source.count(marker)!=1: raise SystemExit("Win32 platform section marker not found exactly once")
    old_platform=source[source.index(marker):]
    source=source[:source.index(marker)]+ANDROID_LOOP+old_platform+"\n#endif\n"
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(source,encoding="utf-8",newline="\n")
    print(f"Generated {args.output} ({len(source)} bytes)")

if __name__=="__main__": main()
