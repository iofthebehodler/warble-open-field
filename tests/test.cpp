#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <cmath>
#include <climits>
#include <cstring>
#include <algorithm>
#include "../examples/warble/warble.cpp"
extern "C" const Op1fCard op1f_card_warble={};
static int values[4]={150,50,50,50};
static char storage[96][16];
static bool reject_once=false;
static unsigned get_calls,set_calls;
static unsigned storage_place(unsigned where,unsigned which){
    if(where==OP1F_KEEP_HOSTED){assert(which<64);return 32+which;}
    if(where==OP1F_KEEP_MASTER){assert(which==0);return 16;}
    assert(which<8);
    assert(where==OP1F_KEEP_SYNTH||where==OP1F_KEEP_DRUM);
    return where==OP1F_KEEP_SYNTH?which:8+which;
}
extern "C" int op1f_value_get(const Op1fCard*,unsigned where,unsigned which,const char* key,char* out,unsigned room){
    ++get_calls;assert(!strcmp(key,"warble_shift"));
    const char* t=storage[storage_place(where,which)];
    if(!*t)return OP1F_NO_FILE;
    assert(strlen(t)<room);strcpy(out,t);return (int)strlen(t);
}
extern "C" int op1f_value_set(const Op1fCard*,unsigned where,unsigned which,const char* key,const char* in){
    ++set_calls;assert(!strcmp(key,"warble_shift"));
    if(reject_once){reject_once=false;return OP1F_NOT_NOW;}
    assert(strlen(in)==9&&strlen(in)+strlen(key)+7<=44);
    strcpy(storage[storage_place(where,which)],in);return 0;
}
static FILE* svg=nullptr;
static unsigned lines,texts,notice_boxes,notice_texts;
static char notice_message[16];
static bool native_notice_visible;
static unsigned notice_updates;
static bool shift_preview;
static char saved_text[2][4][16];
extern "C" int op1f_param_heard(const Op1fCard*,unsigned,unsigned,unsigned i,int* out){*out=values[i];return 0;}
extern "C" unsigned op1f_mask(){return 0;}
extern "C" void op1f_unmask(unsigned){}
extern "C" void* op1f_picture(const Op1fCard*,const char* p){assert(!strcmp(p,"warble.svg"));return (void*)1;}
extern "C" int op1f_page_stand_in(const Op1fCard*,unsigned,void* p){assert(p);return 1;}
extern "C" void op1f_paint_line(void*,int x,int y,int x1,int y1,int w,unsigned c){
    ++lines;assert(x>=0&&x1>=0&&x<480&&x1<480&&y>=54&&y1>=54&&y<224&&y1<224);
    if(svg)fprintf(svg,"<line x1='%d' y1='%d' x2='%d' y2='%d' stroke='#%06x' stroke-width='%d' stroke-linecap='round'/>\n",x,y,x1,y1,c,w);
}
extern "C" void* op1f_node(void* d,const char* id){assert(d==(void*)1&&!strcmp(id,"fx_notice"));return (void*)2;}
extern "C" void op1f_show(void* node,int visible){assert(node==(void*)2);native_notice_visible=visible!=0;}
extern "C" int op1f_text_set(void*,const char* id,const char* txt,int width,unsigned align){
    if(!strcmp(id,"fx_status")){
        ++notice_updates;assert(width==150&&align==OP1F_CENTRE);
        assert(!strcmp(txt,"FX OFF")||!strcmp(txt,"FX ON"));
        strcpy(notice_message,txt);return 1;
    }
    ++texts;assert(width==110&&align==OP1F_CENTRE);
    int i=id[1]-'0';assert(i>=0&&i<4);
    const char* main_labels[4]={"wow","flutter","drift","mix"};
    const char* shift_labels[4]={"wow rate","flut rate","surge","stereo"};
    if(id[0]=='l')assert(!strcmp(txt,(shift_preview?shift_labels:main_labels)[i]));
    int row=id[0]=='l'?0:1;assert(strlen(txt)<16);strcpy(saved_text[row][i],txt);
    return 1;
}
static void draw(const char* path,unsigned ms,bool shift){
    svg=fopen(path,"w");assert(svg);
    fprintf(svg,"<svg xmlns='http://www.w3.org/2000/svg' width='480' height='224' viewBox='0 0 480 224'><rect width='480' height='224' fill='black'/>\n");
    Op1fFrame f={};f.bytes=40;f.page=&op1f_card_warble;f.canvas=(void*)1;f.ms=ms;f.shift=shift;
    shift_preview=shift;lines=texts=notice_boxes=notice_texts=0;wf_frame(&f);assert(texts<=8);assert(lines<=510);
    if(native_notice_visible){
        notice_boxes=2;notice_texts=1;
        fprintf(svg,"<rect x='156' y='89' width='168' height='46' fill='#94979a'/>\n<rect x='157' y='90' width='166' height='44' fill='#141414'/>\n<text x='240' y='122' text-anchor='middle' fill='#e6e6e6' font-family='sans-serif' font-size='20'>%s</text>\n",notice_message);
    }
    const unsigned colors[4]={0x5890bc,0xbe9150,0xa2a4a6,0xd14d43};
    for(int i=0;i<4;++i)for(int row=0;row<2;++row){
        assert(saved_text[row][i][0]);
        fprintf(svg,"<text x='%d' y='%d' text-anchor='middle' fill='#%06x' font-family='monospace' font-size='%d'>%s</text>\n",60+120*i,row?45:14,colors[i],row?20:10,saved_text[row][i]);
    }
    fprintf(svg,"</svg>");fclose(svg);svg=nullptr;
}
static int l[64],r[64],dry[64];
static State state;
static void run(unsigned place,unsigned block,bool fresh,bool mono){
    for(int i=0;i<64;++i){dry[i]=l[i]=(int)(1000000000.0*sin((block*64+i)*2*3.141592653589793*440/44100));r[i]=mono?l[i]:0;}
    Op1fEffectBlock b={44,place,64,l,r,values,1,(unsigned)fresh,0,0,&state};
    wf_process(&b);
    if(!mono)for(int i=0;i<64;++i)assert(r[i]==0);
    assert(state.last_delay>=Q&&state.last_delay<(N-2)*Q);
    assert(state.last_right>=Q&&state.last_right<(N-2)*Q);
}
static void set(int a,int b,int c,int d){values[0]=a;values[1]=c;values[2]=b;values[3]=d;}
static int peak(){
    int max=0;unsigned count=std::min((unsigned)scope.count,256u);
    for(unsigned i=0;i<count;++i)max=std::max(max,abs(scope.pitch[(scope.count-1-i)&511]));
    return max;
}
int main(){
    for(unsigned i=0;i<=100;++i){
        assert(PERCENT_Q16[i]==i*65535u/100u);
        assert(PERCENT_Q12[i]==i*4096u/100u);
        assert(PERCENT_Q8[i]==i*255u/100u);
    }
    for(int rate=1;rate<=60;++rate)for(int value=0;value<=300;++value)
        assert(rate_amp(value,rate,false)==value*166052/rate);
    for(int rate=1;rate<=40;++rate)for(int value=0;value<=100;++value)
        assert(rate_amp(value,rate,true)==value*16605/rate);
    puts("PASS: all 22,403 percent and rate coefficient combinations match original division exactly.");
    for(int f=0;f<=4096;++f){
        long long ref=((long long)INT_MIN*(4096-f)+(long long)INT_MAX*f)>>12;
        assert(interp(INT_MIN,INT_MAX,f)==ref);
    }
    assert(get_extra(0,0)==20&&get_extra(0,1)==50&&get_extra(0,2)==30&&get_extra(0,3)==50);
    wf_shown(0,OP1F_SHOWN_UP);
    for(unsigned j=0;j<2600;++j)run(0,j,j==0,false);
    assert(scope.count>256&&peak()>250);
    draw("preview-default.svg",3800,false);for(int i=0;i<4;++i)assert(!strcmp(saved_text[1][i],"50%"));
    draw("preview-shift.svg",3820,true);assert(texts==8);
    assert(!strcmp(saved_text[1][0],"2.0 HZ")&&!strcmp(saved_text[1][1],"30 HZ")&&!strcmp(saved_text[1][2],"50%")&&!strcmp(saved_text[1][3],"50%"));
    draw("preview-shift-steady.svg",3821,true);assert(texts==0);
    assert(lines==510);
    // Shift input changes only the extra values; unshifted input passes through.
    Op1fInput in={40,OP1F_TURN,0,1024,0,0,1,1,0,1};
    assert(wf_input(&in)==1);draw("preview-shift-turn.svg",3840,true);assert(get_extra(0,0)==21&&values[0]==150&&texts==1);
    in.key=1;in.turn=-32768;assert(wf_input(&in)==1);draw("preview-flut-min.svg",3860,true);assert(get_extra(0,2)==1);
    in.key=0;in.turn=-32768;assert(wf_input(&in)==1);draw("preview-min-rates.svg",3880,true);assert(get_extra(0,0)==1);
    in.shift=0;assert(wf_input(&in)==0);
    // Rate changes affect actual modulation frequency; measure positive zero crossings in summed telemetry.
    set(0,0,100,100);put_extra(0,3,0);
    for(int rate: {1,3,9,25,26,30,40}){
        put_extra(0,2,rate);unsigned crosses=0,last_count=0;int last=0;
        for(unsigned j=0;j<4000;++j){
            run(0,j,j==0,true);
            if(j>300&&scope.count&&scope.count!=last_count){int v=scope.pitch[(scope.count-1)&511];if(last<0&&v>=0)++crosses;last=v;last_count=scope.count;}
            if(j>300)for(int i=0;i<64;++i)assert(l[i]==r[i]);
        }
        printf("Flutter %d Hz: %u positive crossings; peak %.1f cents\\n",rate,crosses,peak()/10.0);
        assert(crosses>(unsigned)(rate*4)&&crosses<(unsigned)(rate*7));
        assert(scope.count>256&&scope.count<=500);
    }
    // Stereo widening is actual left/right pitch motion, not cross-feed.
    set(80,90,50,100);put_extra(0,0,8);put_extra(0,2,9);put_extra(0,3,100);
    unsigned diff=0;
    for(unsigned j=0;j<3000;++j){run(0,j,j==0,true);if(j>300)for(int i=0;i<64;++i)diff+=l[i]!=r[i];}
    assert(diff>100000);draw("preview-wide.svg",16000,false);
    put_extra(0,3,0);
    for(unsigned j=0;j<2500;++j){run(0,j,false,true);if(j>1500)for(int i=0;i<64;++i)assert(l[i]==r[i]);}
    assert(scope.stereo==0);
    // MIX now controls the amount of modulation, not a dry/wet ratio.
    // At zero we still read one fixed, unmodulated 64-sample delayed signal.
    set(80,90,50,0);
    for(unsigned j=0;j<1500;++j){
        run(0,j,false,true);
        if(j>1000){
            assert(state.last_delay==MIN_DELAY&&state.last_right==MIN_DELAY&&state.fade==Q);
            assert(l[63]==tap(state.left,(state.at-1)&MASK,MIN_DELAY));
            assert(r[63]==tap(state.right,(state.at-1)&MASK,MIN_DELAY));
        }
    }
    // Quantify one-half excursion at every block with all modulators active.
    static int full[3000];
    set(80,60,25,100);put_extra(0,0,8);put_extra(0,1,0);put_extra(0,2,9);put_extra(0,3,0);
    for(unsigned j=0;j<3000;++j){run(0,j,j==0,true);full[j]=state.last_delay-MIN_DELAY;}
    set(80,60,25,50);
    unsigned wet_samples=0;
    for(unsigned j=0;j<3000;++j){
        run(0,j,j==0,true);
        assert(abs((state.last_delay-MIN_DELAY)*2-full[j])<500);
        if(j>300){
            assert(state.fade==Q);
            assert(l[63]==tap(state.left,(state.at-1)&MASK,state.last_delay));
            assert(r[63]==tap(state.right,(state.at-1)&MASK,state.last_right));
            wet_samples+=l[63]!=dry[63];
        }
    }
    assert(wet_samples>2500);
    puts("PASS: MIX 50 gives half excursion, fully wet samples; MIX 0 gives fixed delay.");
    // Older v6 drift trajectory: low SURGE has regular alternate endpoints;
    // high SURGE varies both segment length and direction.
    RandomHead a={},b={};init_head(a,0x12345678u,0,30000,-30000);init_head(b,0x12345678u,0,30000,-30000);
    int armin=256,armax=256,brmin=256,brmax=256;bool stays=false;
    for(unsigned j=0;j<400000;++j){
        int old=b.to;random_wave(a,584340u,0);random_wave(b,584340u,255);
        armin=std::min(armin,a.rate);armax=std::max(armax,a.rate);
        brmin=std::min(brmin,b.rate);brmax=std::max(brmax,b.rate);
        if(old!=b.to&&((old<0)==(b.to<0)))stays=true;
    }
    assert(armin==256&&armax==256&&brmax-brmin>200&&stays);
    printf("SURGE max: segment speed %.2fx..%.2fx; same-side targets observed\n",brmin/256.0,brmax/256.0);
    // Additive drift: at 0.8 Hz WOW RATE the independent drift is 0.2 Hz.
    // Compare isolated and summed delay trajectories, including half depth.
    static int wow[5000],drift_half[5000],drift_full[5000];
    put_extra(0,0,8);put_extra(0,1,0);put_extra(0,3,0);
    set(80,0,0,100);
    for(unsigned j=0;j<5000;++j){run(0,j,j==0,true);wow[j]=state.last_delay;}
    set(0,50,0,100);
    for(unsigned j=0;j<5000;++j){run(0,j,j==0,true);drift_half[j]=state.last_delay;}
    set(0,100,0,100);
    unsigned wraps=0;
    for(unsigned j=0;j<5000;++j){
        unsigned old=state.drift_phase;
        run(0,j,j==0,true);drift_full[j]=state.last_delay;
        if(j&&state.drift_phase<old)++wraps;
        assert(abs((drift_full[j]-MIN_DELAY)-2*(drift_half[j]-MIN_DELAY))<2000);
    }
    int drift_peak=peak();assert(drift_peak>750&&drift_peak<850&&wraps==1);
    printf("DRIFT alone at WOW RATE 0.8: %.1f cents peak, %.2f Hz drift\n",drift_peak/10.0,state.target.ds*44100.0/4294967296.0);
    set(80,100,0,100);
    for(unsigned j=0;j<5000;++j){
        run(0,j,j==0,true);
        assert(abs(state.last_delay-(wow[j]+drift_full[j]-MIN_DELAY))<=1);
    }
    draw("preview-additive-drift.svg",20000,false);
    // SURGE independently changes WOW but not drift-only motion.
    set(80,0,0,100);put_extra(0,1,100);
    unsigned changed=0;
    for(unsigned j=0;j<5000;++j){run(0,j,j==0,true);changed+=state.last_delay!=wow[j];}
    assert(changed>4000);
    set(0,100,0,100);
    for(unsigned j=0;j<5000;++j){run(0,j,j==0,true);assert(state.last_delay==drift_full[j]);}
    // Full-rate bounds and clock relation, including the very slow floor.
    for(int rate: {1,2,8,60}){
        put_extra(0,0,rate);run(0,0,true,true);
        assert(state.target.ds==(rate==1?4869u:state.target.step/4));
        assert(state.target.ds<state.target.step);
        assert(state.target.drift_amp<=3300*Q);
    }
    // Combined extremes, changes in primary rate, maximum stereo.
    set(300,100,100,100);put_extra(0,0,1);put_extra(0,1,100);put_extra(0,2,1);put_extra(0,3,100);
    for(unsigned j=0;j<10000;++j){
        if(j==4000)put_extra(0,0,60);
        if(j==6000)put_extra(0,0,1);
        run(0,j,j==0,false);
    }
    // Rate 0.1 Hz at full depth, over more than one complete cycle.
    set(300,0,0,100);put_extra(0,0,1);put_extra(0,1,0);put_extra(0,3,0);
    unsigned maxd=0;int mind=INT_MAX;
    for(unsigned j=0;j<8000;++j){
        run(0,j,j==0,true);
        maxd=std::max(maxd,(unsigned)state.last_delay);mind=std::min(mind,state.last_delay);
        if(j>500)for(int i=0;i<64;++i)assert(l[i]==r[i]);
    }
    assert(maxd>(unsigned)(24000*Q)&&mind<100*Q&&maxd<(N-2)*Q);
    printf("0.1 Hz / 300 cents: delays %.1f..%.1f frames\n",mind/4096.0,maxd/4096.0);
    // Compare read-head velocity error against analytic sine with v5 quantization.
    for(unsigned rate : {1u,2u,8u}){
        unsigned phase=0,step=rate*9739u;int amp=(int)divide(300u*166052u,rate);
        double old_prev=0,new_prev=0,ref_prev=0,old_sq=0,new_sq=0;
        int oldtable[256];for(int j=0;j<256;++j)oldtable[j]=(int)lround(32767*sin(j*2*3.141592653589793/256));
        for(unsigned j=0;j<44100;++j){
            phase+=step;
            unsigned ix=phase>>24, frac=(phase>>16)&255;
            int w=oldtable[ix]+(((oldtable[(ix+1)&255]-oldtable[ix])*(int)frac)>>8);
            double old=((amp>>12)*w>>3)+(((amp&4095)*w)>>15);
            double now=mul_wave(amp,wave(phase));
            double ref=amp*sin(phase*2.0*3.141592653589793/4294967296.0);
            if(j){double a=(old-old_prev)-(ref-ref_prev),b=(now-new_prev)-(ref-ref_prev);old_sq+=a*a;new_sq+=b*b;}
            old_prev=old;new_prev=now;ref_prev=ref;
        }
        double olderr=sqrt(old_sq/44099)/4096,newerr=sqrt(new_sq/44099)/4096;
        printf("%.1f Hz velocity RMS error: v5 %.6f, v10 %.6f frames/sample\n",rate/10.0,olderr,newerr);
        assert(newerr<olderr/10);
    }
    // Scope emphasis preserves low-WOW and zero-DRIFT rendering exactly.
    for(int wow_value: {0,30,90,150,300})
        for(int dv: {-800,-400,0,400,800})
            for(int fast: {-4500,-3000,-1000,0,1000,3000,4500}){
                int total=fast+dv;
                int y=scope_height(total,dv,(u32)wow_value|(100u<<9));
                assert(y>=-82&&y<=82);
                if(wow_value<=90)assert(y==pitch_height(total));
                assert(scope_height(total,0,(u32)wow_value)==pitch_height(total));
            }
    // At peak WOW, compare the vertical shift produced by a +/-80-cent baseline.
    int original_span=pitch_height(3800)-pitch_height(2200);
    int enhanced_span=scope_height(3800,800,300u|(100u<<9))-scope_height(2200,-800,300u|(100u<<9));
    printf("High WOW baseline movement: %d px old, %d px new\n",original_span,enhanced_span);
    assert(enhanced_span>=original_span*3&&enhanced_span>=65);
    set(300,100,0,100);put_extra(0,0,16);put_extra(0,1,0);put_extra(0,3,0);
    for(unsigned j=0;j<5000;++j)run(0,j,j==0,true);
    int min_drift=0,max_drift=0;
    for(unsigned i=0;i<VIEW;++i){
        unsigned pos=(scope.count-1-i)&(HISTORY-1);
        min_drift=std::min(min_drift,(int)scope.drift[pos]);
        max_drift=std::max(max_drift,(int)scope.drift[pos]);
        assert(scope.shape[pos]==(300u|(100u<<9)|(100u<<23)));
    }
    assert(min_drift<-750&&max_drift>750);
    draw("preview-high-wow-drift.svg",28000,false);assert(lines==255);
    // Display uses percent for the 0..300 internal WOW range; no truncated unit.
    set(0,0,0,100);draw("preview-wow-zero.svg",30000,false);assert(!strcmp(saved_text[1][0],"0%"));
    set(150,0,0,100);draw("preview-wow-half.svg",30001,false);assert(!strcmp(saved_text[1][0],"50%"));
    set(300,0,0,100);draw("preview-wow-full.svg",30002,false);assert(!strcmp(saved_text[1][0],"100%"));
    for(int rate=1;rate<=60;++rate){
        put_extra(0,0,rate);draw("preview-rate-all.svg",31000+rate,true);
        char expected[16];snprintf(expected,sizeof(expected),"%d.%d HZ",rate/10,rate%10);
        assert(!strcmp(saved_text[1][0],expected));
    }
    put_extra(0,0,1);
    // Isolated flutter doubles the previously rendered amplitude, with
    // proportional height at intermediate amounts and bounded summed output.
    for(int flutter_amount: {0,25,50,75,100}){
        int cents=flutter_amount*10;
        u32 shape=(u32)flutter_amount<<16|(100u<<23);
        assert(visual_height(cents,0,cents,shape)==pitch_height(cents)*2);
        assert(visual_height(-cents,0,-cents,shape)==pitch_height(-cents)*2);
    }
    for(int w: {0,80,300})for(int d: {0,50,100})for(int f: {0,50,100})for(int m: {0,50,100}){
        u32 shape=(u32)w|((u32)d<<9)|((u32)f<<16)|((u32)m<<23);
        for(int v: {-1000,0,1000}){
            int y=visual_height(w*10+d*8+v,d*8,v,shape);
            assert(y>=-82&&y<=82);
        }
    }
    put_extra(0,2,40);put_extra(0,0,8);put_extra(0,3,0);set(0,0,100,100);
    for(unsigned j=0;j<4000;++j)run(0,j,j==0,true);
    assert(scope.count>256&&scope.count<=500&&peak()>650);
    draw("preview-flutter40.svg",33100,false);
    draw("preview-flutter40-shift.svg",33101,true);assert(!strcmp(saved_text[1][1],"40 HZ"));
    in.shift=1;in.key=1;in.turn=32768;assert(wf_input(&in)==1);
    draw("preview-flutter40-clamp.svg",33102,true);assert(get_extra(0,2)==40);
    put_extra(0,0,1);
    // Fixed eight-block scope: no reset, zoom, or sampling change at 25 Hz.
    set(300,100,100,100);put_extra(0,0,16);put_extra(0,1,0);put_extra(0,2,25);put_extra(0,3,0);
    for(unsigned j=0;j<4000;++j)run(0,j,j==0,true);
    unsigned before=scope.count,slot=(before-1)&(HISTORY-1);
    int saved=scope.pitch[slot];assert(before>VIEW);
    for(int rate : {26,25,40,1}){
        put_extra(0,2,rate);before=scope.count;
        for(unsigned j=0;j<80;++j){unsigned prev=scope.count;run(0,j,false,true);assert(scope.count>=prev);}
        assert(scope.count==before+10&&scope.pitch[slot]==saved);
    }
    draw("preview-fixed-timebase.svg",34000,false);assert(lines==255);
    // Phase-only telemetry is bounded by selected depths even while
    // all native and shift controls are changing, without history resets.
    for(unsigned j=0;j<2000;++j){
        if(j%9==0){
            set((j*31)%301,(j*17)%101,(j*23)%101,(j*13)%101);
            put_extra(0,0,1+(j*3)%60);put_extra(0,1,(j*7)%101);
            put_extra(0,2,1+(j*11)%40);put_extra(0,3,(j*19)%101);
        }
        unsigned prev=scope.count;run(0,j,false,true);assert(scope.count>=prev);
        if(scope.count==prev)continue;
        unsigned n=(scope.count-1)&(HISTORY-1),shape=scope.shape[n];
        int mix=(shape>>23)&127u,fl=(shape>>16)&127u,dr=(shape>>9)&127u,w=shape&511u;
        int fc=intensity(fl*10,mix);fc+=(fc+31)>>5;
        int dc=intensity(intensity(800,dr),mix);dc+=(dc+31)>>5;
        int wc=intensity(w*10,mix);wc+=((wc*state.target.surge)>>8)+((wc+31)>>5);
        assert(abs(scope.flutter[n])<=fc&&abs(scope.flutter_right[n])<=fc);
        assert(abs(scope.drift[n])<=dc);
        assert(abs(scope.pitch[n]-scope.drift[n]-scope.flutter[n])<=wc);
        assert(abs(scope.right[n]-scope.drift[n]-scope.flutter_right[n])<=wc);
    }
    // DRIFT remains prominent with max WOW, including nonzero flutter
    // and lower MIX. A fixed fast component must ride the moving baseline.
    for(int m: {50,100})for(int f: {0,15,100}){
        int amplitude=m*8;
        u32 shape=300u|(100u<<9)|((u32)f<<16)|((u32)m<<23);
        int fast=m*30,flutter_pitch=f*m/10;
        int span=visual_height(fast+flutter_pitch+amplitude,amplitude,flutter_pitch,shape)
                -visual_height(fast+flutter_pitch-amplitude,-amplitude,flutter_pitch,shape);
        printf("WOW 100, DRIFT 100, FLUTTER %d, MIX %d: baseline span %d px\n",f,m,span);
        assert(span>=(m==100?80:42));
    }
    set(300,100,15,100);put_extra(0,0,16);put_extra(0,1,0);put_extra(0,2,9);put_extra(0,3,0);
    for(unsigned j=0;j<5000;++j)run(0,j,j==0,true);
    draw("preview-high-wow-drift-flutter.svg",34500,false);
    put_extra(0,0,1);
    // Hosted controls use a separate session value, don't alter native extras.
    wf_shown(95,OP1F_SHOWN_UP);in.shift=1;in.key=0;in.turn=2048;assert(wf_input(&in)==1);
    draw("preview-host-shift.svg",35000,true);assert(get_extra(95,0)==22&&get_extra(0,0)==1);
    set(0,0,0,100);for(unsigned j=0;j<2500;++j)run(95,j,j==0,true);
    assert(get_extra(0,0)==1&&get_extra(95,0)==22&&get_extra(16,0)==20);
    assert(scope.place==95&&peak()==0&&state.last_delay==MIN_DELAY&&state.last_right==MIN_DELAY);
    wf_shown(95,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);draw("preview-off.svg",39000,false);assert(lines==0);
    // A host loads a saved wagon even while WARBLE's page is closed.
    // Restoring the same physical place must replace prior wagon values.
    Op1fFrame hidden={};hidden.bytes=40;
    u32 word_a=0x80000000u|1u|(100u<<7)|(40u<<14)|(0u<<21);
    u32 word_b=0x80000000u|60u|(0u<<7)|(1u<<14)|(100u<<21);
    encode_extra(storage[32],word_a);encode_extra(storage[95],word_b);
    wf_shown(95,0);
    unsigned old_get=get_calls;wf_changed(OP1F_KEEP_HOSTED,0,0);wf_changed(OP1F_KEEP_HOSTED,63,0);
    assert(get_calls==old_get); // no API call from callback
    wf_frame(&hidden);
    assert(extra_word(32)==word_a&&extra_word(95)==word_b);
    // Native preset and master settings are isolated too.
    encode_extra(storage[8],word_a);encode_extra(storage[16],word_b);
    wf_changed(OP1F_KEEP_DRUM,0,OP1F_KEPT_LOADED);
    wf_changed(OP1F_KEEP_MASTER,0,OP1F_KEPT_START);wf_frame(&hidden);
    assert(extra_word(8)==word_a&&extra_word(16)==word_b&&get_extra(0,0)==1);
    // Opening and closing does not mutate the delay state.
    wf_shown(32,OP1F_SHOWN_UP);run(32,0,true,true);run(32,1,false,true);
    unsigned at=state.at,phase_before=state.phase;
    draw("preview-host-shift.svg",40000,true);
    assert(state.at==at&&state.phase==phase_before);
    in.shift=1;in.key=0;in.turn=1024;
    assert(wf_input(&in)==1);reject_once=true;
    draw("preview-host-shift.svg",40001,true);
    assert(get_extra(32,0)==2&&keep_pending[32]==KEEP_SAVE);
    wf_shown(32,0);wf_frame(&hidden);
    assert(keep_pending[32]==KEEP_IDLE&&decode_extra(storage[32],9)==extra_word(32));
    assert(extra_word(95)==word_b);
    assert(state.at==at&&state.phase==phase_before);
    // Reuse wagon place with no settings; old settings must not leak.
    storage[32][0]=0;wf_changed(OP1F_KEEP_HOSTED,0,0);wf_frame(&hidden);
    assert(extra_word(32)==DEFAULT_EXTRA&&extra_word(95)==word_b);
    strcpy(storage[95],"999999999");wf_changed(OP1F_KEEP_HOSTED,63,0);wf_frame(&hidden);
    assert(extra_word(95)==DEFAULT_EXTRA);
    // Saved values round-trip even at every control's upper and lower bounds.
    char packed[10];
    for(int i=0;i<4;++i)for(int v=EXTRA_LOW[i];v<=EXTRA_HIGH[i];++v){
        u32 field=127u<<(7*i),word=(DEFAULT_EXTRA&~field)|((u32)v<<(7*i));
        encode_extra(packed,word);assert(decode_extra(packed,9)==word);
    }
    // Stable frames do not read/write the keep store.
    old_get=get_calls;unsigned old_set=set_calls;
    for(int i=0;i<10;++i)wf_frame(&hidden);
    assert(get_calls==old_get&&set_calls==old_set);
    // Check the new physical order with distinguishable settings.
    wf_shown(32,OP1F_SHOWN_UP);
    set(150,23,76,50);
    draw("preview-new-main.svg",41000,false);
    assert(!strcmp(saved_text[0][1],"flutter")&&!strcmp(saved_text[1][1],"76%"));
    assert(!strcmp(saved_text[0][2],"drift")&&!strcmp(saved_text[1][2],"23%"));
    // Load a v17 word: old stored order is deliberately preserved.
    encode_extra(storage[32],word_a);
    wf_changed(OP1F_KEEP_HOSTED,0,0);wf_frame(&hidden);
    draw("preview-new-shift.svg",41001,true);
    assert(!strcmp(saved_text[1][1],"40 HZ")&&!strcmp(saved_text[1][2],"100%"));
    in.shift=1;in.key=1;in.turn=-1024;assert(wf_input(&in)==1);
    draw("preview-new-shift.svg",41002,true);
    assert(get_extra(32,2)==39&&get_extra(32,1)==100);
    in.key=2;in.turn=-1024;assert(wf_input(&in)==1);
    draw("preview-new-shift.svg",41003,true);
    assert(get_extra(32,1)==99&&get_extra(32,2)==39);
    assert(!strcmp(saved_text[1][1],"39 HZ")&&!strcmp(saved_text[1][2],"99%"));
    assert(decode_extra(storage[32],9)==extra_word(32));
    // Native bypass transitions depend on reported status, not key presses.
    wf_shown(0,OP1F_SHOWN_UP);draw("preview-notice-initial.svg",42000,false);
    assert(!notice_texts);
    wf_shown(0,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);draw("preview-notice-off.svg",42010,false);
    assert(notice_boxes==2&&notice_texts==1&&!strcmp(notice_message,"FX OFF")&&lines==0);
    unsigned before_updates=notice_updates;
    draw("preview-notice-off.svg",43009,false);assert(notice_texts==1&&notice_updates==before_updates);
    draw("preview-notice-expired.svg",43010,false);assert(notice_texts==0);
    wf_shown(0,OP1F_SHOWN_UP);draw("preview-notice-on.svg",43011,false);
    assert(notice_texts==1&&!strcmp(notice_message,"FX ON"));
    // While active, graph segments cannot overdraw the SVG notice.
    assert(crosses_notice(155,110,157,110));
    assert(crosses_notice(320,86,322,90));
    assert(!crosses_notice(10,110,12,110));
    assert(!crosses_notice(170,160,172,160));
    // A quick second toggle replaces the previous notice immediately.
    wf_shown(0,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);draw("preview-notice-off.svg",43020,false);
    assert(notice_texts==1&&!strcmp(notice_message,"FX OFF"));
    // Do not duplicate a native covered notice or carry messages to another wagon.
    wf_shown(0,OP1F_SHOWN_UP|OP1F_SHOWN_OFF|OP1F_SHOWN_COVERED);
    draw("preview-notice-covered.svg",43021,false);assert(!notice_texts);
    wf_shown(95,OP1F_SHOWN_UP);draw("preview-notice-new-place.svg",43022,false);assert(!notice_texts);
    wf_shown(95,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);draw("preview-notice-host.svg",43023,false);
    assert(notice_texts==1&&!strcmp(notice_message,"FX OFF"));
    wf_shown(95,0);wf_frame(&hidden);
    wf_shown(95,OP1F_SHOWN_UP);draw("preview-notice-reopen.svg",43024,false);assert(!notice_texts);
    // Opening an already bypassed page must not falsely report a new toggle.
    wf_shown(95,0);wf_frame(&hidden);
    wf_shown(95,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);draw("preview-notice-open-off.svg",43025,false);assert(!notice_texts);
    // Unsigned clock arithmetic preserves duration across timer wrap.
    update_fx_notice(95,OP1F_SHOWN_UP,0xfffffff0u);assert(fx_notice.active);
    update_fx_notice(95,OP1F_SHOWN_UP,0x00000020u);assert(fx_notice.active);
    update_fx_notice(95,OP1F_SHOWN_UP,0x000003d8u);assert(!fx_notice.active);
    puts("PASS: bypass notices, rapid toggles, expiry, native cover, wagon isolation and clock wrap");
    puts("PASS: new physical middle-knob order, asymmetric labels, preserved v17 Shift words");
    puts("PASS: hosted settings load offscreen, independent wagons, native recall, slot reuse, retry and page continuity");
    puts("PASS: legacy level-10 label/shift logic, flutter rate, independent stereo, modulation amount, hosted settings, extreme DSP and channel isolation");
}
