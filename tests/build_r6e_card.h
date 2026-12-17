#pragma once
// Minimal host-only stand-in for the API used by this pack. Target builds use the real SDK.
#define OP1F_NAMED(x)
#define OP1F_COLOUR(r,g,b) (((unsigned)(r)<<16)|((unsigned)(g)<<8)|(unsigned)(b))
enum {OP1F_SHOWN_UP=1, OP1F_SHOWN_OFF=2};
struct Op1fCard {};
struct Op1fFrame {unsigned bytes, frame, ms, mode, screen, shift, popup; const Op1fCard* page; unsigned disk; void* canvas;};
struct Op1fEffectBlock { unsigned bytes, place, frames; int* left; int* right; const int* values; unsigned on,fresh,period,playing; void* state; };
extern "C" void op1f_paint_line(void*,int,int,int,int,int,unsigned);
extern "C" void op1f_paint_box(void*,int,int,int,int,unsigned);
extern "C" int op1f_paint_text(void*,int,int,const char*,unsigned,int);
extern "C" int op1f_param_heard(const Op1fCard*,unsigned,unsigned,unsigned,int*);
enum {OP1F_TURN=4,OP1F_CENTRE=1};
struct Op1fInput {unsigned bytes,what,key;int turn;unsigned mode,screen,shift,mine;const unsigned* record;unsigned thread;};
extern "C" unsigned op1f_mask();
extern "C" void op1f_unmask(unsigned);
extern "C" void* op1f_picture(const Op1fCard*,const char*);
extern "C" int op1f_page_stand_in(const Op1fCard*,unsigned,void*);
extern "C" int op1f_text_set(void*,const char*,const char*,int,unsigned);
enum {OP1F_KEEP_SYNTH=1,OP1F_KEEP_DRUM=2,OP1F_KEEP_MASTER=8,OP1F_KEEP_HOSTED=16};
enum {OP1F_KEPT_LOADED=1,OP1F_KEPT_ENGINE=2,OP1F_KEPT_SAVED=3,OP1F_KEPT_START=4,OP1F_KEPT_DROPPED=5};
enum {OP1F_NO_FILE=-1,OP1F_TOO_LARGE=-2,OP1F_NOT_NOW=-3,OP1F_BAD_NAME=-5};
extern "C" int op1f_value_get(const Op1fCard*,unsigned,unsigned,const char*,char*,unsigned);
extern "C" int op1f_value_set(const Op1fCard*,unsigned,unsigned,const char*,const char*);
