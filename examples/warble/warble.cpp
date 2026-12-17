#include "build_r6e_card.h"
#include "sine.h"
typedef unsigned u32;
enum { N=32768, MASK=N-1, Q=4096, MIN_DELAY=64*Q, HISTORY=512, VIEW=256 };
struct RandomHead {u32 phase,seed;int from,to,rate;};
struct Coefficients {
    u32 controls, settings, step, fs, ds;
    int amp, fa, drift_amp, width, surge, surge_blend;
};
struct State {
    int left[N], right[N];
    u32 at, filled, fade, phase, flutter_phase, drift_phase;
    RandomHead heads[2];
    Coefficients target;
    int amp, flutter_amp, drift_amp, surge_q16, width_q16, last_delay, last_right;
};
static_assert(sizeof(State)<=262400,"recipe memory");
extern "C" const Op1fCard op1f_card_warble OP1F_NAMED("op1f_card_warble");
static volatile u32 shown_where, shown_how, generation;
struct ModSnapshot {
    u32 phase, flutter_phase, drift_phase;
    RandomHead heads[2];
};
struct Scope {
    volatile u32 generation, place, count, blocks;
    volatile int pitch[HISTORY], right[HISTORY], drift[HISTORY], flutter[HISTORY], flutter_right[HISTORY];
    volatile u32 shape[HISTORY]; // per-point WOW and DRIFT controls, packed as in coefficients
    volatile u32 stereo;
    ModSnapshot start;
    u32 samples, window_blocks;
};
static Scope scope;
// Shift settings use one aligned 32-bit word per effect place.
// All four 7-bit values are published together from the display thread.
// The top bit distinguishes a stored word from untouched BSS.
// Saved Shift field order stays WOW RATE, SURGE, FLUT RATE, STEREO.
// v18 swaps the middle physical encoders without changing serialized words.
static inline unsigned shift_field(unsigned knob){return knob==1?2:knob==2?1:knob;}
static const int EXTRA_LOW[4]={1,0,1,0}, EXTRA_HIGH[4]={60,100,40,100};
static volatile u32 place_extra[128];
static const u32 DEFAULT_EXTRA=0x80000000u|20u|(50u<<7)|(30u<<14)|(50u<<21);
static u32 extra_word(unsigned place){
    u32 n=place<128?place_extra[place]:0;
    return n?n:DEFAULT_EXTRA;
}
static int extra_value(u32 word,unsigned i){return (int)((word>>(i*7u))&127u);}
static int get_extra(unsigned place,unsigned i){return extra_value(extra_word(place),i);}
static void put_extra(unsigned place,unsigned i,int value){
    if(place>=128||i>=4)return;
    u32 shift=i*7u,mask=127u<<shift;
    place_extra[place]=(extra_word(place)&~mask)|((u32)value<<shift);
}
static int pending[4];static unsigned pending_place;
// Frame-thread only persistence. The audio thread sees just place_extra,
// as before. A hosted place's settings belong to the wagon, not its rack slot.
enum { KEEP_IDLE, KEEP_LOAD, KEEP_SAVE, KEEP_UNAVAILABLE };
static unsigned char keep_pending[128];
static const char KEEP_KEY[]="warble_shift";
static bool keep_address(unsigned place,unsigned& where,unsigned& which){
    if(place<8){where=OP1F_KEEP_SYNTH;which=place;}
    else if(place<16){where=OP1F_KEEP_DRUM;which=place-8;}
    else if(place==16){where=OP1F_KEEP_MASTER;which=0;}
    else if(place>=32&&place<96){where=OP1F_KEEP_HOSTED;which=place-32;}
    else return false;
    return true;
}
// One decimal JSON integer, with a version nibble above the 28 control bits.
// {"warble_shift":536870911} is 26 bytes, below the 44-byte wagon budget.
static const u32 KEEP_VERSION=0x10000000u, EXTRA_BITS=0x0fffffffu;
static u32 decode_extra(const char* text,unsigned size){
    if(!size||size>9)return DEFAULT_EXTRA;
    u32 n=0;
    for(unsigned i=0;i<size;++i){
        unsigned digit=(unsigned)(text[i]-'0');
        if(digit>9)return DEFAULT_EXTRA;
        n=n*10u+digit;
    }
    if((n&~EXTRA_BITS)!=KEEP_VERSION)return DEFAULT_EXTRA;
    for(unsigned i=0;i<4;++i){
        int v=extra_value(n,i);
        if(v<EXTRA_LOW[i]||v>EXTRA_HIGH[i])return DEFAULT_EXTRA;
    }
    return 0x80000000u|(n&EXTRA_BITS);
}
static void encode_extra(char* text,u32 word){
    u32 n=KEEP_VERSION|(word&EXTRA_BITS);
    // At most nine digits; no division helper dependency on Blackfin.
    for(u32 power=100000000u;power;){
        unsigned digit=0;
        while(n>=power){n-=power;++digit;}
        *text++=(char)('0'+digit);
        switch(power){
        case 100000000u: power=10000000u;break;
        case 10000000u: power=1000000u;break;
        case 1000000u: power=100000u;break;
        case 100000u: power=10000u;break;
        case 10000u: power=1000u;break;
        case 1000u: power=100u;break;
        case 100u: power=10u;break;
        case 10u: power=1u;break;
        default: power=0;break;
        }
    }
    *text=0;
}
extern "C" void wf_changed(unsigned where,unsigned which,unsigned how) OP1F_NAMED("wf_changed");
extern "C" void wf_changed(unsigned where,unsigned which,unsigned how){
    unsigned place;
    if(where==OP1F_KEEP_HOSTED&&which<64&&how==0)place=32+which;
    else if(how==OP1F_KEPT_LOADED||how==OP1F_KEPT_START||how==OP1F_KEPT_DROPPED){
        if(where==OP1F_KEEP_SYNTH&&which<8)place=which;
        else if(where==OP1F_KEEP_DRUM&&which<8)place=8+which;
        else if(where==OP1F_KEEP_MASTER&&which==0)place=16;
        else return;
    }else return;
    // Discard uncommitted edits from the old sound/wagon at this place.
    unsigned was=op1f_mask();
    if(pending_place==place)for(unsigned i=0;i<4;++i)pending[i]=0;
    op1f_unmask(was);
    keep_pending[place]=KEEP_LOAD;
}
static void read_extra(unsigned place){
    unsigned where,which;
    if(!keep_address(place,where,which))return;
    char text[16];
    int got=op1f_value_get(&op1f_card_warble,where,which,KEEP_KEY,text,sizeof text);
    if(got==OP1F_NOT_NOW)return; // retry next frame
    place_extra[place]=got>0?decode_extra(text,(unsigned)got):DEFAULT_EXTRA;
    keep_pending[place]=(got>=0||got==OP1F_NO_FILE)?KEEP_IDLE:KEEP_UNAVAILABLE;
}
static void write_extra(unsigned place){
    unsigned where,which;
    if(!keep_address(place,where,which))return;
    char text[10];encode_extra(text,extra_word(place));
    int result=op1f_value_set(&op1f_card_warble,where,which,KEEP_KEY,text);
    if(result!=OP1F_NOT_NOW)keep_pending[place]=result==0?KEEP_IDLE:KEEP_UNAVAILABLE;
}
static void* document;static bool stood;

static inline int clamp(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static inline int approach(int x,int target,int limit){return x+clamp(target-x,-limit,limit);}
static u32 divide(u32 a,u32 b){
    u32 q=0,r=0;
    for(int i=31;i>=0;--i){r=(r<<1)|((a>>i)&1u);if(r>=b){r-=b;q|=1u<<i;}}
    return q;
}
// Exact coefficient tables for bounded user parameters (generated from v10 formulas).
static const unsigned short PERCENT_Q16[101]={
    0,655,1310,1966,2621,3276,3932,4587,5242,5898,6553,7208,
    7864,8519,9174,9830,10485,11140,11796,12451,13107,13762,14417,15073,
    15728,16383,17039,17694,18349,19005,19660,20315,20971,21626,22281,22937,
    23592,24247,24903,25558,26214,26869,27524,28180,28835,29490,30146,30801,
    31456,32112,32767,33422,34078,34733,35388,36044,36699,37354,38010,38665,
    39321,39976,40631,41287,41942,42597,43253,43908,44563,45219,45874,46529,
    47185,47840,48495,49151,49806,50461,51117,51772,52428,53083,53738,54394,
    55049,55704,56360,57015,57670,58326,58981,59636,60292,60947,61602,62258,
    62913,63568,64224,64879,65535
};
static const unsigned short PERCENT_Q12[101]={
    0,40,81,122,163,204,245,286,327,368,409,450,
    491,532,573,614,655,696,737,778,819,860,901,942,
    983,1024,1064,1105,1146,1187,1228,1269,1310,1351,1392,1433,
    1474,1515,1556,1597,1638,1679,1720,1761,1802,1843,1884,1925,
    1966,2007,2048,2088,2129,2170,2211,2252,2293,2334,2375,2416,
    2457,2498,2539,2580,2621,2662,2703,2744,2785,2826,2867,2908,
    2949,2990,3031,3072,3112,3153,3194,3235,3276,3317,3358,3399,
    3440,3481,3522,3563,3604,3645,3686,3727,3768,3809,3850,3891,
    3932,3973,4014,4055,4096
};
static const unsigned char PERCENT_Q8[101]={
    0,2,5,7,10,12,15,17,20,22,25,28,
    30,33,35,38,40,43,45,48,51,53,56,58,
    61,63,66,68,71,73,76,79,81,84,86,89,
    91,94,96,99,102,104,107,109,112,114,117,119,
    122,124,127,130,132,135,137,140,142,145,147,150,
    153,155,158,160,163,165,168,170,173,175,178,181,
    183,186,188,191,193,196,198,201,204,206,209,211,
    214,216,219,221,224,226,229,232,234,237,239,242,
    244,247,249,252,255
};
struct RateScale {u32 wow,flutter;unsigned short reciprocal;unsigned char wow_rem,flutter_rem;};
// ceil(65536/rate), except rate 1 (remainder is zero, so no reciprocal needed).
static const RateScale RATE_SCALE[61]={
    {0,0,0,0,0},
    {166052,16605,0,0,0},
    {83026,8302,32768,0,1},
    {55350,5535,21846,2,0},
    {41513,4151,16384,0,1},
    {33210,3321,13108,2,0},
    {27675,2767,10923,2,3},
    {23721,2372,9363,5,1},
    {20756,2075,8192,4,5},
    {18450,1845,7282,2,0},
    {16605,1660,6554,2,5},
    {15095,1509,5958,7,6},
    {13837,1383,5462,8,9},
    {12773,1277,5042,3,4},
    {11860,1186,4682,12,1},
    {11070,1107,4370,2,0},
    {10378,1037,4096,4,13},
    {9767,976,3856,13,13},
    {9225,922,3641,2,9},
    {8739,873,3450,11,18},
    {8302,830,3277,12,5},
    {7907,790,3121,5,15},
    {7547,754,2979,18,17},
    {7219,721,2850,15,22},
    {6918,691,2731,20,21},
    {6642,664,2622,2,5},
    {6386,638,2521,16,17},
    {6150,615,2428,2,0},
    {5930,593,2341,12,1},
    {5725,572,2260,27,17},
    {5535,553,2185,2,15},
    {5356,535,2115,16,20},
    {5189,518,2048,4,29},
    {5031,503,1986,29,6},
    {4883,488,1928,30,13},
    {4744,474,1873,12,15},
    {4612,461,1821,20,9},
    {4487,448,1772,33,29},
    {4369,436,1725,30,37},
    {4257,425,1681,29,30},
    {4151,415,1639,12,5},
    {4050,405,1599,2,0},
    {3953,395,1561,26,15},
    {3861,386,1525,29,7},
    {3773,377,1490,40,17},
    {3690,369,1457,2,0},
    {3609,360,1425,38,45},
    {3533,353,1395,1,14},
    {3459,345,1366,20,45},
    {3388,338,1338,40,43},
    {3321,332,1311,2,5},
    {3255,325,1286,47,30},
    {3193,319,1261,16,17},
    {3133,313,1237,3,16},
    {3075,307,1214,2,27},
    {3019,301,1192,7,50},
    {2965,296,1171,12,29},
    {2913,291,1150,11,18},
    {2862,286,1130,56,17},
    {2814,281,1111,26,26},
    {2767,276,1093,32,45},
};
// n is a small remainder times a parameter (at most 59*300). The rounded-up
// reciprocal produces the exact quotient or one too high; correct the latter.
static inline int rate_amp(int value,int rate,bool is_flutter){
    const RateScale& r=RATE_SCALE[rate];
    u32 n=(u32)value*(is_flutter?r.flutter_rem:r.wow_rem);
    u32 q=(n*r.reciprocal)>>16;
    if(q*(u32)rate>n)--q;
    return (int)((u32)value*(is_flutter?r.flutter:r.wow)+q);
}
// Q23 sine, interpolated with 15 phase-fraction bits.
// Unlike the former Q15/8-bit phase lookup, low rates advance on every sample.
static inline int wave(u32 p){
    u32 i=p>>22,f=(p>>7)&32767u;
    int a=SINE[i],b=SINE[(i+1)&1023];
    return a+(((b-a)*(int)f)>>15);
}
// Exact signed Q15 scaling using only bounded 32-bit products.
static inline int mul_q15(int x,int g){
    return (x>>16)*g*2+(((x&65535)*g)>>15);
}
// A Q23 multiplier, split into Q15 coarse and eight extra fraction bits.
// Delay resolution stays Q12 and no compiler 64-bit helper is needed.
static inline int mul_wave(int amp,int sin){
    return mul_q15(amp,sin>>8)+(((amp>>8)*(sin&255))>>15);
}
static inline u32 rng(RandomHead& h){
    u32 r=h.seed;r^=r<<13;r^=r>>17;r^=r<<5;h.seed=r;return r;
}
static void init_head(RandomHead& h,u32 seed,u32 phase,int from,int to){
    h.seed=seed;h.phase=phase;h.from=from;h.to=to;h.rate=256;
}
// At low SURGE, regular alternate endpoints and uniform timing. High SURGE
// permits long hesitations, fast segments, small excursions and same-side targets.
static inline int random_value(const RandomHead& h){
    int ease=(8388607-wave((h.phase>>1)+0x40000000u))>>1;
    return h.from*256+mul_wave((h.to-h.from)*256,ease);
}
static inline int random_wave(RandomHead& h,u32 step,int surge,bool calculate=true){
    u32 old=h.phase;
    h.phase+=((step>>7)*(u32)h.rate);
    if(h.phase<old){
        h.from=h.to;
        u32 r=rng(h);
        int variable=1500+(int)(r&32767u);
        if(variable>32767)variable=32767;
        int mag=30000+(((variable-30000)*surge)>>8);
        bool negative=h.from>0;
        if((int)((r>>16)&255u)<(surge>>1))negative=!negative;
        h.to=negative?-mag:mag;
        int rate_target=80+(int)((r>>24)&255u)+ (int)((r>>8)&127u);
        h.rate=256+(((rate_target-256)*surge)>>8);
    }
    if(!calculate)return 0;
    return random_value(h);
}
static inline int interp(int a,int b,int frac){
    int keep=Q-frac;
    return (a>>12)*keep+(b>>12)*frac+(((a&4095)*keep+(b&4095)*frac)>>12);
}
static inline int tap(const int* line,u32 at,int delay){
    u32 whole=(u32)delay>>12;u32 i=(at-whole)&MASK;
    return interp(line[i],line[(i-1)&MASK],delay&4095);
}
static inline int delay_cents(int delta,u32 samples){
    // Tenths of a cent, small-signal approximation (read-head speed).
    // For high depths this is intentionally a linearized pitch display.
    u32 a=(u32)(delta<0?-delta:delta);
    int v=(int)(samples==512?(a*17u)>>11:samples==256?(a*17u)>>10:divide(a*17u,samples*4u));
    return delta>0?-v:v;
}
// MIX is a modulation intensity, not a parallel dry/wet blend.
static inline int intensity(int excursion,int percent){
    return percent==100?excursion:mul_q15(excursion,(PERCENT_Q16[percent]+1)>>1);
}
// Scope-only phase snapshots. Evaluate both ends of each window with
// identical CURRENT modulation amounts; changes in knobs/center delay
// therefore cannot appear as a spurious pitch impulse in the graph.
static inline void capture(ModSnapshot& out,const State& s){
    out.phase=s.phase;out.flutter_phase=s.flutter_phase;out.drift_phase=s.drift_phase;
    out.heads[0]=s.heads[0];out.heads[1]=s.heads[1];
}
struct ModOffsets {int wow, wow_right, drift, flutter, flutter_right;};
static inline ModOffsets modulation_at(const State& s,const ModSnapshot& m){
    ModOffsets o={};
    int width=s.width_q16>>1,surge=s.surge_q16>>1;
    if(s.drift_amp)o.drift=mul_wave(s.drift_amp,wave(m.drift_phase));
    if(s.amp){
        int w=wave(m.phase);
        if(surge)w+=mul_q15(random_value(m.heads[0])-w,surge);
        o.wow=mul_wave(s.amp,w);o.wow_right=o.wow;
        if(width){
            int w2=wave(m.phase+0x40000000u);
            if(surge)w2+=mul_q15(random_value(m.heads[1])-w2,surge);
            w2=w+mul_q15(w2-w,width);
            o.wow_right=mul_wave(s.amp,w2);
        }
    }
    if(s.flutter_amp){
        int f=wave(m.flutter_phase);
        o.flutter=mul_wave(s.flutter_amp,f);o.flutter_right=o.flutter;
        if(width){
            int f2=wave(m.flutter_phase+0x55555555u);
            f2=f+mul_q15(f2-f,width);
            o.flutter_right=mul_wave(s.flutter_amp,f2);
        }
    }
    return o;
}
static inline void clear_scope(){
    scope.count=scope.blocks=scope.samples=scope.window_blocks=0;
}
extern "C" void wf_process(const Op1fEffectBlock* b) OP1F_NAMED("wf_process");
extern "C" void wf_process(const Op1fEffectBlock* b){
    if(!b || b->bytes<44 || !b->state || !b->values || !b->on || !b->left || !b->right || !b->frames)return;
    State& s=*(State*)b->state;
    int depth=clamp(b->values[0],0,300), drift=clamp(b->values[2],0,100);
    int flutter=clamp(b->values[1],0,100), mix_value=clamp(b->values[3],0,100);
    u32 settings=extra_word(b->place);
    u32 controls=(u32)depth|((u32)drift<<9)|((u32)flutter<<16)|((u32)mix_value<<23);
    Coefficients& coeff=s.target;
    if(b->fresh || coeff.controls!=controls || coeff.settings!=settings){
        int e[4];
        for(unsigned i=0;i<4;++i)e[i]=clamp(extra_value(settings,i),EXTRA_LOW[i],EXTRA_HIGH[i]);
        int rate=e[0];
        coeff.controls=controls;coeff.settings=settings;
        coeff.surge=PERCENT_Q8[e[1]];
        coeff.width=PERCENT_Q16[e[3]];
        coeff.amp=intensity(rate_amp(depth,rate,false),mix_value);
        coeff.fa=intensity(rate_amp(flutter,e[2],true),mix_value);
        coeff.surge_blend=PERCENT_Q16[e[1]];
        coeff.step=(u32)rate*9739u;coeff.fs=(u32)e[2]*97392u;
        // Drift is a separate pitch-center oscillation at one quarter WOW RATE,
        // with a 0.05 Hz floor. Reserve sufficient headroom for all three
        // motions at their simultaneous maximum without growing the ring.
        coeff.ds=rate==1?4869u:coeff.step>>2;
        int max_drift=rate_amp(80,rate,false)*(rate==1?2:4);
        max_drift=clamp(max_drift,0,3300*Q);
        coeff.drift_amp=intensity(drift==100?max_drift:mul_q15(max_drift,PERCENT_Q16[drift]>>1),mix_value);
    }
    const int amp=coeff.amp,fa=coeff.fa,da=coeff.drift_amp,width=coeff.width,surge=coeff.surge,surge_blend=coeff.surge_blend;
    const u32 step=coeff.step,fs=coeff.fs,ds=coeff.ds;
    if(b->fresh){
        s.at=s.filled=s.fade=0;
        s.phase=0;s.flutter_phase=0x40000000u;s.drift_phase=0;
        init_head(s.heads[0],0x19ab76d3u^(b->place+1),0,20000,-28000);
        init_head(s.heads[1],0x5147dd83u^(b->place+1),0x62000000u,-21000,26000);
        s.amp=amp;s.flutter_amp=fa;s.drift_amp=da;s.surge_q16=surge_blend;s.width_q16=width;
        int w=wave(s.phase),weight=surge_blend>>1;
        w+=mul_q15(s.heads[0].from*256-w,weight);
        s.last_delay=MIN_DELAY+amp+fa+da+mul_wave(amp,w)+mul_wave(fa,wave(s.flutter_phase))+mul_wave(da,wave(s.drift_phase));
        s.last_right=s.last_delay;
    }
    const u32 gen=generation;
    const bool visible=(shown_how&OP1F_SHOWN_UP) && !(shown_how&OP1F_SHOWN_OFF) && b->place==shown_where;
    if(visible){
        if(scope.generation!=gen||scope.place!=b->place||b->fresh){
            clear_scope();scope.place=b->place;scope.generation=gen;
        }
        if(!scope.window_blocks)capture(scope.start,s);
    }
    u32 frames=b->frames>64?64:b->frames;
    const bool ramping=s.amp!=amp||s.flutter_amp!=fa||s.drift_amp!=da||s.surge_q16!=surge_blend||s.width_q16!=width;
    for(u32 i=0;i<frames;++i){
        if(ramping){
            s.amp=approach(s.amp,amp,256);
            s.flutter_amp=approach(s.flutter_amp,fa,128);
            s.drift_amp=approach(s.drift_amp,da,256);
            s.surge_q16=approach(s.surge_q16,surge_blend,8);
            s.width_q16=approach(s.width_q16,width,1);
        }
        s.phase+=step;s.flutter_phase+=fs;s.drift_phase+=ds;
        int surge_weight=s.surge_q16>>1,width_weight=s.width_q16>>1;
        bool slow_active=s.amp!=0;
        int rw=random_wave(s.heads[0],step,surge,slow_active&&surge_weight);
        int rw2=random_wave(s.heads[1],step,surge,slow_active&&surge_weight&&width_weight);
        int center=MIN_DELAY+s.amp+s.flutter_amp+s.drift_amp;
        if(s.drift_amp)center+=mul_wave(s.drift_amp,wave(s.drift_phase));
        int target=center,target_r=center;
        if(slow_active){
            int w=wave(s.phase);
            if(surge_weight)w+=mul_q15(rw-w,surge_weight);
            int off=mul_wave(s.amp,w);target+=off;
            if(width_weight){
                int w2=wave(s.phase+0x40000000u);
                if(surge_weight)w2+=mul_q15(rw2-w2,surge_weight);
                w2=w+mul_q15(w2-w,width_weight);
                target_r+=mul_wave(s.amp,w2);
            }else target_r+=off;
        }
        if(s.flutter_amp){
            int f=wave(s.flutter_phase),off=mul_wave(s.flutter_amp,f);
            target+=off;
            if(width_weight){
                int f2=wave(s.flutter_phase+0x55555555u);
                f2=f+mul_q15(f2-f,width_weight);
                target_r+=mul_wave(s.flutter_amp,f2);
            }else target_r+=off;
        }
        int d=approach(s.last_delay,clamp(target,Q,(N-2)*Q),1638);
        int dr=approach(s.last_right,clamp(target_r,Q,(N-2)*Q),1638);
        s.last_delay=d;s.last_right=dr;
        int l=b->left[i],r=b->right[i];u32 at=s.at;
        s.left[at]=l;s.right[at]=r;
        unsigned maxdelay=(u32)(d>dr?d:dr);
        if(s.filled>=(maxdelay>>12)+1u){
            if(s.fade<Q)s.fade+=16;
            int wet=(int)s.fade; // startup fade only, always fully wet when ready
            if(wet){
                int dl=tap(s.left,at,d),rr=tap(s.right,at,dr);
                if(wet==Q){b->left[i]=dl;b->right[i]=rr;}
                else {b->left[i]=interp(l,dl,wet);b->right[i]=interp(r,rr,wet);}
            }
        }else{s.fade=0;}
        if(s.filled<N)++s.filled;
        s.at=(at+1)&MASK;
    }
    if(visible && gen==generation){
        if(s.fade!=Q){scope.window_blocks=scope.samples=0;return;}
        scope.stereo=s.width_q16!=0;
        scope.samples+=frames;
        ++scope.window_blocks;
        if(scope.window_blocks==8u){
            ModSnapshot end;capture(end,s);
            ModOffsets a=modulation_at(s,scope.start),z=modulation_at(s,end);
            // Phase-only velocity: exclude the temporary change in mean
            // delay or amplitude that occurs when any parameter is adjusted.
            int wp=delay_cents(z.wow-a.wow,scope.samples);
            int wr=delay_cents(z.wow_right-a.wow_right,scope.samples);
            int dp=delay_cents(z.drift-a.drift,scope.samples);
            int fp=delay_cents(z.flutter-a.flutter,scope.samples);
            int fr=delay_cents(z.flutter_right-a.flutter_right,scope.samples);
            // A rate turn can change how much phase a window traverses
            // while the audio excursion is still slewing. Bound the scope
            // by the selected musical depths so this cannot draw an impulse.
            int wow_cap=intensity(depth*10,mix_value);
            wow_cap+=((wow_cap*surge)>>8)+((wow_cap+31)>>5);
            int drift_cap=intensity(intensity(800,drift),mix_value);
            drift_cap+=((drift_cap+31)>>5);
            int flutter_cap=intensity(flutter*10,mix_value);
            flutter_cap+=((flutter_cap+31)>>5);
            wp=clamp(wp,-wow_cap,wow_cap);wr=clamp(wr,-wow_cap,wow_cap);
            dp=clamp(dp,-drift_cap,drift_cap);
            fp=clamp(fp,-flutter_cap,flutter_cap);fr=clamp(fr,-flutter_cap,flutter_cap);
            u32 n=scope.count&(HISTORY-1);
            scope.pitch[n]=wp+dp+fp;scope.right[n]=wr+dp+fr;
            scope.drift[n]=dp;scope.flutter[n]=fp;scope.flutter_right[n]=fr;
            scope.shape[n]=controls;
            scope.count=scope.count+1;
            scope.window_blocks=scope.samples=0;
        }
        scope.blocks=scope.blocks+1;
    }
}
extern "C" void wf_shown(unsigned where,unsigned how) OP1F_NAMED("wf_shown");
extern "C" void wf_shown(unsigned where,unsigned how){
    if(shown_where!=where || shown_how!=how)++generation;
    shown_where=where;shown_how=how;
}
extern "C" int wf_input(const Op1fInput* in) OP1F_NAMED("wf_input");
extern "C" int wf_input(const Op1fInput* in){
    if(!in||in->bytes<36||!in->mine||!in->shift||in->what!=OP1F_TURN||in->key>=4||!(shown_how&OP1F_SHOWN_UP))return 0;
    int steps=in->turn>>10;
    if(!steps&&in->turn)steps=in->turn>0?1:-1;
    steps=clamp(steps,-32,32);
    unsigned was=op1f_mask();
    if(pending_place!=shown_where){for(unsigned i=0;i<4;++i)pending[i]=0;pending_place=shown_where;}
    unsigned field=shift_field(in->key);
    pending[field]=clamp(pending[field]+steps,-128,128);
    op1f_unmask(was);
    return 1;
}
static const unsigned TRACE=OP1F_COLOUR(120,172,222), RIGHT_TRACE=OP1F_COLOUR(175,181,187);
static void integer(char* out,int n,const char* suffix){
    int at=0;
    int h=0,t=0;while(n>=100){n-=100;++h;}while(n>=10){n-=10;++t;}
    if(h)out[at++]=(char)('0'+h);
    if(h||t)out[at++]=(char)('0'+t);
    out[at++]=(char)('0'+n);
    while(*suffix)out[at++]=*suffix++;
    out[at]=0;
}
static void decimal(char* out,int n,const char* suffix){
    int t=0;while(n>=10){n-=10;++t;}
    out[0]=(char)('0'+t);out[1]='.';out[2]=(char)('0'+n);
    int i=3;while(*suffix)out[i++]=*suffix++;out[i]=0;
}
// Display heights are intentionally perceptual, not a calibrated cents axis.
static inline int pitch_height(int value){
    value=clamp(value,-4500,4500);
    int mag=value<0?-value:value;
    int h=mag<=1000?((mag*2359)>>16):36+(((mag-1000)*786)>>16);
    return value<0?-h:h;
}
static inline int scope_height(int total,int drift,u32 shape){
    int original=pitch_height(total);
    int wow=(int)(shape&511u), strength=clamp((int)((shape>>9)&127u),0,100);
    // At up to 30% WOW keep exactly the existing display. Between 30%
    // and maximum WOW progressively reserve vertical room for the baseline.
    int emphasis=clamp(((wow-90)*5)>>2,0,256);
    if(!emphasis||!strength)return original;
    int fast=pitch_height(total-drift),slow=pitch_height(drift);
    // Fast oscillation gets up to half its original vertical scale.
    // Drift keeps its sign and timing, with up to 1.5x visual emphasis.
    int fast_scale=256-(PERCENT_Q8[strength]>>1);
    fast=fast<0?-(((-fast)*fast_scale)>>8):(fast*fast_scale)>>8;
    slow=clamp(slow+slow/2,-42,42);
    int separated=fast+slow;
    return clamp((original*(256-emphasis)+separated*emphasis)>>8,-82,82);
}
// Flutter uses its own screen-space scale. At isolated 100% FLUTTER,
// 100 cents maps to 72 px (twice the old 36 px). The other components
// share available headroom, rather than hard-clipping summed peaks.
static const unsigned short SCOPE_GAIN[161]={
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,252,249,246,244,241,238,235,233,230,228,225,223,220,
    218,216,214,212,209,207,205,203,201,199,198,196,194,192,190,189,
    187,185,184,182,180,179,177,176,174,173,172,170,169,167,166,165,
    164,162,161,160,159,157,156,155,154,153,152,151,149,148,147,146,
    145,144,143,142,141,140,139,139,138,137,136,135,134,133,132,132,
    131
};
static inline int visual_height_base(int total,int drift,int flutter,u32 shape){
    unsigned mix=(shape>>23)&127u;
    unsigned wow=shape&511u,drift_pct=(shape>>9)&127u,flut_pct=(shape>>16)&127u;
    // Visual budgets follow effective modulation, not the unscaled knob values.
    int mix_weight=PERCENT_Q8[clamp((int)mix,0,100)]+(mix==100?1:0);
    int w=(int)((wow*mix_weight)>>8),d=(int)((drift_pct*mix_weight)>>8);
    u32 effective_shape=(u32)w|((u32)d<<9);
    if(!flut_pct||!mix)return scope_height(total,drift,effective_shape);
    int base=scope_height(total-flutter,drift,effective_shape);
    int fl=clamp(pitch_height(flutter)*2,-72,72);
    int base_budget=scope_height(w*10+d*8,d*8,effective_shape);
    int fl_budget=(int)((72u*flut_pct*mix_weight)>>8);
    // fl_budget above is in hundredths of pixels; divide via bounded reciprocal.
    fl_budget=(int)(((u32)fl_budget*656u)>>16);
    int budget=clamp(base_budget+fl_budget,0,160);
    int combined=base+fl;
    int gain=SCOPE_GAIN[budget];
    return clamp(combined<0?-(((-combined)*gain)>>8):(combined*gain)>>8,-82,82);
}
static const unsigned short SCOPE_RECIP[161]={
    0,65535,32768,21845,16384,13107,10922,9362,8192,7281,6553,5957,5461,5041,4681,4369,
    4096,3855,3640,3449,3276,3120,2978,2849,2730,2621,2520,2427,2340,2259,2184,2114,
    2048,1985,1927,1872,1820,1771,1724,1680,1638,1598,1560,1524,1489,1456,1424,1394,
    1365,1337,1310,1285,1260,1236,1213,1191,1170,1149,1129,1110,1092,1074,1057,1040,
    1024,1008,992,978,963,949,936,923,910,897,885,873,862,851,840,829,
    819,809,799,789,780,771,762,753,744,736,728,720,712,704,697,689,
    682,675,668,661,655,648,642,636,630,624,618,612,606,601,595,590,
    585,579,574,569,564,560,555,550,546,541,537,532,528,524,520,516,
    512,508,504,500,496,492,489,485,481,478,474,471,468,464,461,458,
    455,451,448,445,442,439,436,434,431,428,425,422,420,417,414,412,
    409
};
static inline int visual_height(int total,int drift,int flutter,u32 shape){
    int base=visual_height_base(total,drift,flutter,shape);
    int wow=(int)(shape&511u),d=(int)((shape>>9)&127u);
    int f=(int)((shape>>16)&127u),mix=clamp((int)((shape>>23)&127u),0,100);
    // Use the WOW knob itself to trigger emphasis, not MIX-scaled WOW.
    // Reserve DRIFT height FIRST; flutter and wow share the remaining room.
    int emphasis=clamp(((wow-90)*5)>>2,0,256);
    if(!emphasis||!d||!mix)return base;
    int m=PERCENT_Q8[mix]+(mix==100?1:0);
    int dw=(d*m)>>8,ww=(wow*m)>>8,fw=(f*m)>>8;
    int slow=pitch_height(drift);
    slow=clamp(slow+(slow*3)/4,-48,48);
    int reserve=clamp((pitch_height(dw*8)*7)>>2,0,48);
    int fast_budget=clamp(pitch_height(ww*10)+((fw*72*656)>>16),1,160);
    int gain=clamp(((82-reserve)*(int)SCOPE_RECIP[fast_budget])>>8,0,256);
    int fast=pitch_height(total-drift-flutter)+clamp(pitch_height(flutter)*2,-72,72);
    fast=fast<0?-(((-fast)*gain)>>8):(fast*gain)>>8;
    fast=clamp(fast,-82+reserve,82-reserve);
    int separated=clamp(slow+fast,-82,82);
    return clamp((base*(256-emphasis)+separated*emphasis)>>8,-82,82);
}
// The native SVG renders before the frame's scope. Keep the trace outside
// the notice rectangle, including a two-pixel margin for line width.
static bool crosses_notice(int x0,int y0,int x1,int y1){
    return x1>=154&&x0<=326&&(y0>=87||y1>=87)&&(y0<=137||y1<=137);
}
static void graph(void* c,u32 count,const volatile int* data,const volatile int* flutter_data,unsigned color,bool mask_notice){
    const int x=6,w=468,mid=137;
    u32 available=count<(u32)VIEW?count:(u32)VIEW;
    int px=0,py=0;
    for(u32 i=0;i<available;++i){
        u32 index=(count-available+i)&(HISTORY-1);
        int xx=x+(int)(((VIEW-available+i)*(u32)w)>>8);
        int yy=mid-visual_height(data[index],scope.drift[index],flutter_data[index],scope.shape[index]);
        if(i&&(!mask_notice||!crosses_notice(px,py,xx,yy)))op1f_paint_line(c,px,py,xx,yy,2,color);
        px=xx;py=yy;
    }
}
// The firmware owns the toggle. Its effect stand-in reports the real bypass
// state but may not draw a stock bypass popup; show our own short notice.
// This is display-thread state only; no DSP or input changes.
struct FxNotice {
    unsigned place, began;
    bool up, off, active;
};
static FxNotice fx_notice;
static const unsigned FX_NOTICE_MS=1000;
static void update_fx_notice(unsigned place,unsigned how,unsigned ms){
    bool up=(how&OP1F_SHOWN_UP)!=0,off=(how&OP1F_SHOWN_OFF)!=0;
    if(!up||!fx_notice.up||place!=fx_notice.place){
        fx_notice.active=false;
    }else if(off!=fx_notice.off){
        fx_notice.began=ms;
        fx_notice.active=true;
    }
    fx_notice.place=place;fx_notice.up=up;fx_notice.off=off;
    if(fx_notice.active&&ms-fx_notice.began>=FX_NOTICE_MS)fx_notice.active=false;
}
// Convert the SVG placeholder to the OP-1 Field's native text, as for
// the parameter values. The parent group hides both box and text.
static void* fx_notice_group;
static bool fx_notice_visible;
static unsigned fx_notice_label; // 0 not initialized, 1 on, 2 off
static void init_notice_document(){
    if(!document||fx_notice_group)return;
    fx_notice_group=op1f_node(document,"fx_notice");
    if(fx_notice_group){
        if(op1f_text_set(document,"fx_status","FX OFF",150,OP1F_CENTRE))fx_notice_label=2;
        op1f_show(fx_notice_group,0); // before registering the stand-in
    }
}
static bool sync_notice_document(bool wanted){
    // The frame canvas may still contain the previously rendered state.
    // Reserve space on the transition frame as well to avoid overpainting.
    bool mask=fx_notice_visible;
    if(!fx_notice_group)return false;
    if(wanted){
        unsigned label=fx_notice.off?2u:1u;
        if(fx_notice_label!=label){
            if(op1f_text_set(document,"fx_status",fx_notice.off?"FX OFF":"FX ON",150,OP1F_CENTRE))
                fx_notice_label=label;
            else wanted=false; // never show a stale/wrong message
        }
    }
    if(wanted!=fx_notice_visible){
        op1f_show(fx_notice_group,wanted?1:0);
        fx_notice_visible=wanted;
    }
    return mask||fx_notice_visible;
}
extern "C" void wf_frame(const Op1fFrame* now) OP1F_NAMED("wf_frame");
extern "C" void wf_frame(const Op1fFrame* now){
    if(!now||now->bytes<40)return;
    update_fx_notice(shown_where,shown_how,now->ms);
    // Loads and retries run even when WARBLE's own page is not visible.
    const unsigned current_place=shown_where;
    if((shown_how&OP1F_SHOWN_UP)&&current_place<96&&!place_extra[current_place]){
        unsigned where,which;
        if(keep_address(current_place,where,which))keep_pending[current_place]=KEEP_LOAD;
    }
    for(unsigned p=0;p<96;++p){
        if(keep_pending[p]==KEEP_LOAD)read_extra(p);
        else if(keep_pending[p]==KEEP_SAVE)write_extra(p);
    }
    if(!document)document=op1f_picture(&op1f_card_warble,"warble.svg");
    init_notice_document();
    if(document&&!stood)stood=op1f_page_stand_in(&op1f_card_warble,0,document)!=0;
    bool own_page=now->page==&op1f_card_warble&&(shown_how&OP1F_SHOWN_UP)&&stood;
    bool mask_notice=sync_notice_document(own_page&&now->canvas&&fx_notice.active&&!(shown_how&OP1F_SHOWN_COVERED)&&!now->popup);
    if(!own_page||!now->canvas)return;
    void* c=now->canvas;
    unsigned was=op1f_mask(),place=shown_where;int delta[4];
    bool loading=place<96&&keep_pending[place]==KEEP_LOAD;
    for(unsigned i=0;i<4;++i){
        delta[i]=!loading&&pending_place==place?pending[i]:0;
        if(!loading||pending_place!=place)pending[i]=0;
    }
    op1f_unmask(was);
    u32 previous=extra_word(place);
    for(unsigned i=0;i<4;++i)if(delta[i]){
        int old=get_extra(place,i);
        put_extra(place,i,clamp(old+delta[i],EXTRA_LOW[i],EXTRA_HIGH[i]));
    }
    if(place<96&&previous!=extra_word(place)&&keep_pending[place]!=KEEP_UNAVAILABLE){
        unsigned where,which;
        if(keep_address(place,where,which)){keep_pending[place]=KEEP_SAVE;write_extra(place);}
    }
    const char* labels[4]={"wow","flutter","drift","mix"};
    const char* shiftlabels[4]={"wow rate","flut rate","surge","stereo"};
    const char* lids[4]={"l0","l1","l2","l3"},*vids[4]={"v0","v1","v2","v3"};
    bool shift=now->shift!=0;char buf[16];
    static u32 text_gen;
    static bool text_shift, text_ready;
    static unsigned label_valid,value_valid;
    static int last_values[4];
    u32 current_gen=generation;
    if(!text_ready||text_gen!=current_gen||text_shift!=shift){
        label_valid=value_valid=0;
        text_gen=current_gen;text_shift=shift;text_ready=true;
    }
    for(unsigned i=0;i<4;++i){
        int value=0;const char* txt="-";
        int ok=0;
        if(shift){
            value=get_extra(place,shift_field(i));
        }else ok=op1f_param_heard(&op1f_card_warble,0,place,i,&value);
        unsigned bit=1u<<i;
        if(!(label_valid&bit)&&op1f_text_set(document,lids[i],shift?shiftlabels[i]:labels[i],110,OP1F_CENTRE))
            label_valid|=bit;
        // Any negative value is invalid for every displayed parameter, so -1
        // is the cache key for an unavailable value (shown as a dash).
        int key=ok==0?value:-1;
        if((value_valid&bit)&&last_values[i]==key)continue;
        if(ok==0){
            if(shift&&i==0)decimal(buf,clamp(value,1,60)," HZ");
            else if(shift&&i==1)integer(buf,clamp(value,1,40)," HZ");
            else if(!shift&&i==0)integer(buf,(int)divide((u32)clamp(value,0,300)+1u,3u),"%");
            else integer(buf,clamp(value,0,100),"%");
            txt=buf;
        }
        if(op1f_text_set(document,vids[i],txt,110,OP1F_CENTRE)){
            last_values[i]=key;value_valid|=bit;
        }else value_valid&=~bit;
    }
    bool off=(shown_how&OP1F_SHOWN_OFF)!=0;
    static u32 prev_blocks,prev_gen,changed_ms;
    u32 blocks=scope.blocks,gen=scope.generation;
    if(blocks!=prev_blocks||gen!=prev_gen){changed_ms=now->ms;prev_blocks=blocks;prev_gen=gen;}
    bool live=!off && gen==generation && scope.place==shown_where && blocks && now->ms-changed_ms<250;
    if(live){u32 count=scope.count;if(scope.stereo)graph(c,count,scope.right,scope.flutter_right,RIGHT_TRACE,mask_notice);graph(c,count,scope.pitch,scope.flutter,TRACE,mask_notice);}
}
