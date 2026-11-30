#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef s32 Result;
#define HTTPC_METHOD_POST 1
#define HTTPC_METHOD_GET 0
#define HTTPC_RESULTCODE_DOWNLOADPENDING (-1)
typedef enum { GFX_TOP=0, GFX_BOTTOM=1, GFX_LEFT=0 } gfxScreen_t;
typedef struct { int dummy; } httpcContext;
static inline int osGetWifiStrength(void){return 3;}
static inline void* linearAlloc(size_t s){(void)s; return (void*)0;}
static inline void linearFree(void* p){(void)p;}
static inline Result APT_CheckNew3DS(bool* out){ if(out)*out=true; return 0; }
