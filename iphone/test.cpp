#include <cassert>
#include <cstring>
#include <cstdint>
namespace ps2 {
static uint8_t ram[0x2000000];
uint32_t ld32(unsigned a) { uint32_t x; assert(a<=sizeof ram-4); memcpy(&x,ram+a,4); return x; }
void st32(unsigned a,unsigned x) { assert(a<=sizeof ram-4); memcpy(ram+a,&x,4); }
uint8_t ld8(unsigned a) { return ram[a]; }
void st8(unsigned a,uint8_t x) { ram[a]=x; }
}
#include "action.hpp"
#include "title.hpp"
#include "commands.hpp"
#include "Touch.h"
#include "Coat.h"
using namespace ps2;
using namespace smc;
int main() {
    static uint8_t outfit[0x83f00], target[0x83f00];
    outfit[0x72300]=7;
    assert(!kh_coat(target,outfit,sizeof(outfit)-1));
    target[0xd0]=1;
    assert(!kh_coat(target,outfit,sizeof outfit) && !target[0x72300]);
    target[0xd0]=0;
    target[0x1f0]=9;
    assert(kh_coat(target,outfit,sizeof outfit) && target[0x72300]==7 && target[0x1f0]==9);

    for (const auto viewport : {KHPoint{669,951}, KHPoint{390,763}, KHPoint{320,568}, KHPoint{951,669}, KHPoint{890,626}, KHPoint{720,326}, KHPoint{568,300}}) {
        for (int size : {85,100,105}) {
            auto a=kh_layout(viewport.x,viewport.y,size,true,true);
            for (int i=0;i<KHKeys;i++) {
                auto c=kh_center(a,i);
                assert(c.x>=a.size/2 && c.x<=a.width-a.size/2);
                assert(c.y>=a.size/2 && c.y<=a.height-a.size/2);
                assert(kh_at(a,c.x,c.y)==i);
                for (int j=0;j<i;j++) {
                    auto other=kh_center(a,j);
                    assert(hypot(other.x-c.x,other.y-c.y)>=a.size);
                }
            }
            for (int side : {0,1}) {
                auto c=kh_home(a,side);
                assert(kh_at(a,c.x,c.y)==-1);
            }
        }
    }
    const auto layout=kh_layout(951,669,100,false,false);
    assert(layout.size==50 && !kh_visible(layout,0) && !kh_visible(layout,KHSlots));
    assert(kh_at(layout,90,467.5)==-1 && kh_at(layout,915,521.5)==KHFace+1);
    KHPoint origin={0,0};
    assert(kh_drag(&origin,{0,8},50,false).y==0);
    auto aim=kh_drag(&origin,{60,-80},50,false);
    assert(origin.x==30 && origin.y==-40 && fabs(aim.y+.8)<1e-6);
    assert(kh_drag(&origin,{-70,-40},50,true).x==-1 && origin.x==30);
    constexpr unsigned top=0x2e2fd8, full=0x3f800000;
    st32(top+16,4); st32(top+20,0x36030201); st32(top+12,2); st32(top+4,2);
    auto menu=hud(0,top,1,full);
    assert((menu&65535)==0x7321 && ((menu>>16)&3)==2 && ((menu>>21)&15)==2);
    assert(!hud(1,top,1,full) && !commands);
    st32(top+20,0xff030201); assert(!hud(0,top,1,full));
    st32(top+20,0x00030204); assert(hud(0,top,1,full));
    for(int i=0;i<6;i++) expireHud();
    assert(!commands);
    st32(top+12,0); st32(top+4,0); st32(top+20,0);
    st32(0xf2c708,26); title(); assert(visible==logo);
    request=logo; title(); assert(ld32(0x2c5ad4)==8);
    st32(0xf2c708,27); st32(0xf2c704,2); request=loadGame; title();
    assert(!visible && !ld32(0x2c5ad8));
    st32(0x2bc07c,128); title(); assert(visible==newGame && !ld32(0x2c5ad8));
    request=loadGame; title(); assert(ld32(0xf2c700)==1 && ld32(0x2c5ad8)==0x2000);
    st32(0x2c5ad8,0);
    for (auto picker : {30,31}) {
        st32(0xf2c708,picker); request=loadGame; title();
        assert(!visible && !request && !ld32(0x2c5ad8));
    }
    st32(0xf2c708,27); st32(0xf2c704,3); request=newGame; title();
    assert(!visible && !ld32(0x2c5ad8));
    st32(0xf2c704,2); title(); assert(visible==loadGame);
    for(int n=0;n<6;n++) vblank();
    assert(!visible);
    constexpr unsigned hero=0x600000,enemy=0x610000,stats=0x620000,msg=0x630000,hpSlot=0x640000;
    st32(0x2e26a0,hero); st32(0x2bbde0,3); st32(0x2c5958,1);
    st32(0x524f40,0x2e3170); st32(0x2e3170,0x2e2fd8); st32(0x2e2fe8,1);
    st32(0x547bac,0x510000); st8(0x510006,1);
    st32(enemy+0x130,0x650000); st32(0x65004c,10); st32(enemy+0x6c,stats);
    st32(stats+0x3c,100); st32(hero+0x6c,hpSlot);
    st32(hpSlot+0x3c,12); st32(hpSlot+0x40,15);
    st32(0x2c5bb4,0x10000);
    command(); assert(!ld32(0x2c5bb8)); restore();
    st32(0x2c5bb8,0x10000); command(); restore();
    st32(0x2c5bb8,0);
    for(int i=0;i<8;i++) { command(); assert(!ld32(0x2c5bb8)); restore(); }
    command(); assert(ld32(0x2c5bb8)==0x10000); restore();
    // Re-tap during recovery. The buffered tap wins over the hold timer.
    st32(top+8,1); st32(0x2c5bb8,0x10000); command(); restore();
    st32(0x2c5bb8,0); st32(0x2c5bb4,0); st32(top+8,0);
    command(); assert(ld32(0x2c5bb8)==0x10000); restore();
    command(); assert(!ld32(0x2c5bb8)); restore();
    st32(0x2c5bb4,0x10000); st32(0x2c5bb8,0x10000);
    command(); restore(); st32(0x2c5bb8,0);
    st32(top+12,1); command(); restore(); st32(top+12,0);
    for(int i=0;i<10;i++) { command(); assert(!ld32(0x2c5bb8)); restore(); }
    auto hit=[] {
        for(int i=0;i<12;i++) { command(); restore(); }
        beginHit(enemy,msg);
        st32(stats+0x3c,ld32(stats+0x3c)-4);
        finishHit(stats);
    };
    hit(); assert(!b.bars);
    st32(msg+4,hero);
    hit(); hit(); hit(); assert(b.bars==3);
    st32(0x2c5bb4,8); st32(0x2c5bb8,0x10000); command(); restore();
    assert(!b.bars && b.drive.kind==DRIVE_LIGHT);
    st32(0x2c5bb4,0); st32(0x2c5bb8,0);
    hit(); hit(); hit(); assert(ld32(stats+0x3c)==68 && ld32(hpSlot+0x3c)==15);
    b.drive={}; b.bars=3;
    st32(0x2c5bb4,8); st32(0x2c5bb8,16); command(); restore();
    st32(0x2c5bb4,0); st32(hero+0x70,2); command(); restore();
    st32(0x2c5bb8,0); b.mover=hero; st32(msg+12,std::bit_cast<unsigned>(2.f));
    motion(msg); assert(std::bit_cast<float>(ld32(msg+12))==5.f);
    hit(); assert(ld32(stats+0x3c)==62);
    st32(0x2bbde0,0); command(); assert(!meter && !b.player);
}
