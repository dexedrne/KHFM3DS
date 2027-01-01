/* Exercise the handheld overrides against small in-memory field and hit records. */
#include <assert.h>
#include <string.h>
#include "../../host/ovr/action.c"
#include "../../host/ovr/action_hud.h"

int D_002BBDE0=3, D_0037A378, D_004D9330, D_004D9340, D_002E27A8;
uint32_t D_002C5958=1, D_002C5960, D_002C5BB0[3], D_002E2FD8[14]={0,0,0,0,4};
static unsigned char actor[2][0x500], stats[2][0x100], info[0x80], hit[32], cmd[16]={ [6]=1 };
void *D_002E26A0[]={actor[0]}, *D_002E3170[]={D_002E2FD8}, **D_00524F40=D_002E3170;
static unsigned seen, sounds;
static void ptr(void *p, int offset, void *obj) { memcpy((char *)p+offset,&obj,sizeof obj); }
static void put(void *p, int offset, int v) { memcpy((char *)p+offset,&v,4); }
unsigned char *func_001478c8(int id) { assert(!id); return cmd; }
void kh1c_func_00162058(void *p) { (void)p; }
int kh1c_func_0012e4b0(void) { seen=D_002C5BB0[2]; return 77; }
void func_0011d768(int id) { assert(id==6); sounds++; }
int func_00141468(void *target,int delta) {
    void *s=pointer(target,0x6c);
    int hp=word(s,0x3c)+delta;
    if(hp<0) hp=0;
    if(hp>100) hp=100;
    put(s,0x3c,hp);
    return hp;
}
int kh1c_func_001349d0(void *target,void *m) { return func_00141468(target,-word(m,16)); }
void kh1c_func_00126e80(void *p,void *pad,float *v) { (void)p; (void)pad; v[3]=2; }
static void frame(unsigned held,unsigned tap) {
    D_002C5BB0[1]=held;
    D_002C5BB0[2]=tap;
    assert(func_0012e4b0()==77 && held==D_002C5BB0[1] && tap==D_002C5BB0[2]);
}
static void wait_frames(int n) { while(n--) frame(0,0); }
static void strike(int expected) {
    put(stats[1],0x3c,100);
    assert(func_001349d0(actor[1],hit)==100-expected);
}
int main(void) {
    char label[20];
    float v[4]={0};
    ptr(actor[0],0x6c,stats[0]);
    ptr(actor[1],0x6c,stats[1]);
    ptr(actor[1],0x130,info);
    put(info,0x4c,12);
    put(stats[0],0x3c,50);
    frame(ATTACK,0);
    assert(!seen && !kh1_action_label(label,sizeof label));
    kh1_action=1;
    frame(ATTACK,0);
    assert(seen==ATTACK);
    for(int i=0;i<8;i++) {
        frame(ATTACK,0);
        assert(!seen);
    }
    frame(ATTACK,0);
    assert(seen==ATTACK);
    frame(0,0);
    cmd[6]=4;
    frame(ATTACK,0);
    assert(!seen);
    cmd[6]=1;
    D_002E2FD8[2]=1;
    frame(ATTACK,ATTACK);
    wait_frames(5);
    D_002E2FD8[2]=0;
    frame(0,0);
    assert(!seen);
    kh1_action=2;
    frame(ATTACK,0);
    assert(seen==ATTACK);
    frame(ATTACK,0);
    assert(!seen);
    D_002E2FD8[2]=1;
    frame(ATTACK,ATTACK);
    wait_frames(4);
    D_002E2FD8[2]=0;
    frame(0,0);
    assert(seen==ATTACK);
    D_002E2FD8[3]=1;
    frame(ATTACK,0);
    assert(!seen);
    D_002E2FD8[3]=0;
    frame(ATTACK|SHORTCUT,0);
    assert(!seen);
    put(hit,16,10);
    strike(10);
    assert(!battle.bars);
    ptr(hit,4,actor[0]);
    put(hit,16,0);
    strike(0);
    assert(!battle.bars);
    put(hit,16,10);
    strike(10); strike(10);
    assert(battle.bars==1);
    wait_frames(12); strike(10);
    wait_frames(12); strike(10);
    assert(sounds==1);
    frame(CONTEXT|ATTACK,ATTACK);
    assert(!seen && !battle.bars && sounds==2);
    frame(0,0);
    assert(kh1_action_label(label,sizeof label) && !strcmp(label,"LIGHT 8s 0"));
    strike(10); wait_frames(12); strike(10); wait_frames(12); strike(14);
    assert(word(stats[0],0x3c)==56);
    wait_frames(480);
    assert(!drive_active(&battle.drive,battle.tick));
    battle.bars=3;
    frame(CONTEXT|EVADE,EVADE);
    strike(10);
    put(actor[0],0x70,2);
    frame(EVADE,EVADE);
    assert(!seen);
    func_00126e80(actor[0],0,v);
    assert(v[3]>2);
    strike(15); strike(10);
    assert(!battle.used);
    frame(EVADE,EVADE);
    assert(seen==EVADE);
    wait_frames(10);
    frame(EVADE,EVADE);
    assert(!seen && battle.used);
    wait_frames(10);
    frame(EVADE,EVADE);
    assert(seen==EVADE);
    func_00126e80(actor[0],0,v);
    assert(v[3]==2);
    put(actor[0],0x70,0);
    wait_frames(1);
    put(actor[0],0x70,2);
    frame(EVADE,EVADE);
    assert(!seen);
    wait_frames(90);
    strike(10);
    D_0037A378=2;
    frame(ATTACK,0);
    assert(!seen && !battle.player && !kh1_action_label(label,sizeof label));
    puts("Handheld action overrides passed");
}
