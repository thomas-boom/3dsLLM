#pragma once
#include "3ds.h"
typedef unsigned int u32;
typedef struct { int dummy; } C3D_RenderTarget;
typedef struct { int dummy; } C2D_TextBuf;
typedef struct { int dummy; } C2D_Text;
typedef void* C2D_Font;
#define C2D_DEFAULT_MAX_OBJECTS 4096
#define C3D_DEFAULT_CMDBUF_SIZE 0x40000
#define C2D_WithColor 1
#define C2D_WordWrap 2
static inline u32 C2D_Color32(u8 r,u8 g,u8 b,u8 a){return (u32)r|((u32)g<<8)|((u32)b<<16)|((u32)a<<24);}
static inline void C2D_TextBufClear(C2D_TextBuf b){(void)b;}
static inline void C2D_TextFontParse(C2D_Text*t,C2D_Font f,C2D_TextBuf b,const char*s){(void)t;(void)f;(void)b;(void)s;}
static inline void C2D_TextParse(C2D_Text*t,C2D_TextBuf b,const char*s){(void)t;(void)b;(void)s;}
static inline void C2D_TextOptimize(C2D_Text*t){(void)t;}
static inline void C2D_DrawText(const C2D_Text*t,u32 f,float x,float y,float z,float sx,float sy,...){(void)t;(void)f;(void)x;(void)y;(void)z;(void)sx;(void)sy;}
static inline void C2D_DrawRectSolid(float x,float y,float z,float w,float h,u32 c){(void)x;(void)y;(void)z;(void)w;(void)h;(void)c;}
static inline C2D_TextBuf C2D_TextBufNew(size_t s){C2D_TextBuf b={0};(void)s;return b;}
static inline void C2D_TextBufDelete(C2D_TextBuf b){(void)b;}
static inline C2D_Font C2D_FontLoad(const char*p){(void)p;return (void*)0;}
static inline void C2D_FontFree(C2D_Font f){(void)f;}
static inline void gfxInitDefault(void){}
static inline void gfxExit(void){}
static inline bool C3D_Init(size_t s){(void)s;return true;}
static inline void C3D_Fini(void){}
static inline bool C2D_Init(size_t s){(void)s;return true;}
static inline void C2D_Fini(void){}
static inline void C2D_Prepare(void){}
static inline C3D_RenderTarget* C2D_CreateScreenTarget(int s,int side){(void)s;(void)side;return (C3D_RenderTarget*)1;}
static inline void C2D_TargetClear(C3D_RenderTarget*t,u32 c){(void)t;(void)c;}
static inline void C2D_SceneBegin(C3D_RenderTarget*t){(void)t;}
static inline void C3D_FrameBegin(int f){(void)f;}
static inline void C3D_FrameEnd(int f){(void)f;}
#define C3D_FRAME_SYNCDRAW 0
typedef struct {int dummy;} SwkbdState;
typedef enum {SWKBD_TYPE_NORMAL=0} SwkbdType;
typedef enum {SWKBD_BUTTON_LEFT=0,SWKBD_BUTTON_MIDDLE,SWKBD_BUTTON_RIGHT,SWKBD_BUTTON_CONFIRM} SwkbdButton;
#define SWKBD_DARKEN_TOP_SCREEN 0
#define SWKBD_PREDICTIVE_INPUT 0
static inline void swkbdInit(SwkbdState*s,SwkbdType t,int n,int m){(void)s;(void)t;(void)n;(void)m;}
static inline void swkbdSetHintText(SwkbdState*s,const char*t){(void)s;(void)t;}
static inline void swkbdSetInitialText(SwkbdState*s,const char*t){(void)s;(void)t;}
static inline void swkbdSetButton(SwkbdState*s,SwkbdButton b,const char*t,bool submit){(void)s;(void)b;(void)t;(void)submit;}
static inline void swkbdSetFeatures(SwkbdState*s,u32 f){(void)s;(void)f;}
static inline SwkbdButton swkbdInputText(SwkbdState*s,char*buf,size_t len){(void)s;if(len)buf[0]=0;return SWKBD_BUTTON_LEFT;}
