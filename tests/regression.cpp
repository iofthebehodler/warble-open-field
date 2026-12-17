#include <cstdio>
#include <cstdint>
#include <ctime>
#include "../examples/warble/warble.cpp"
extern "C" const Op1fCard op1f_card_warble={};
extern "C" int op1f_param_heard(const Op1fCard*,unsigned,unsigned,unsigned,int*){return 0;}
extern "C" unsigned op1f_mask(){return 0;}
extern "C" void op1f_unmask(unsigned){}
extern "C" void* op1f_picture(const Op1fCard*,const char*){return nullptr;}
extern "C" int op1f_page_stand_in(const Op1fCard*,unsigned,void*){return 0;}
extern "C" void op1f_paint_line(void*,int,int,int,int,int,unsigned){}
extern "C" int op1f_text_set(void*,const char*,const char*,int,unsigned){return 1;}
extern "C" int op1f_value_get(const Op1fCard*,unsigned,unsigned,const char*,char*,unsigned){return OP1F_NO_FILE;}
extern "C" int op1f_value_set(const Op1fCard*,unsigned,unsigned,const char*,const char*){return 0;}
extern "C" void* op1f_node(void*,const char*){return nullptr;}
extern "C" void op1f_show(void*,int){}
static State s;
static u32 seed=0x34567890;
static u32 random(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static uint64_t hash=1469598103934665603ull;
static void add(u32 n){hash^=n;hash*=1099511628211ull;}
int main(){
    int l[64],r[64],v[4]={150,50,50,50};
    wf_shown(0,OP1F_SHOWN_UP);
    const auto start=clock();
    for(unsigned j=0;j<24000;++j){
        // Constant controls, automation, extremes, zero mix and zero modulation,
        // stereo transitions; reinitialize midway to verify coefficient reset.
        if(j==4000){v[0]=300;v[2]=0;v[1]=100;put_extra(0,0,1);put_extra(0,2,1);}
        if(j==8000){v[3]=0;}
        if(j==10000){v[0]=0;v[1]=0;v[3]=100;put_extra(0,3,0);}
        if(j>=12000&&j<20000&&(j%7)==0){
            v[0]=random()%301;v[2]=random()%101;v[1]=random()%101;v[3]=random()%101;
            put_extra(0,0,1+random()%60);put_extra(0,1,random()%101);
            put_extra(0,2,1+random()%40);put_extra(0,3,random()%101);
        }
        for(int i=0;i<64;++i){l[i]=(int)random();r[i]=(int)random();}
        Op1fEffectBlock b={44,0,64,l,r,v,1,(unsigned)(j==0||j==12000),0,0,&s};
        wf_process(&b);
        for(int i=0;i<64;++i){add((u32)l[i]);add((u32)r[i]);}
        add((u32)s.last_delay);add((u32)s.last_right);add(scope.count);
        if(scope.count){add((u32)scope.pitch[(scope.count-1)&511]);add((u32)scope.right[(scope.count-1)&511]);}
    }
    printf("%016llx\n",(unsigned long long)hash);
    fprintf(stderr,"host seconds: %.3f\n",(clock()-start)/(double)CLOCKS_PER_SEC);
    // Golden output for v16 fixed scope and initialization defaults.
    return hash!=0xab8f78f61d18e4c1ull;
}
