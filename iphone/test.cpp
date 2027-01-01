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
using namespace ps2;
using namespace smc;
int main() {
    st32(0xf2c708,26); title(); assert(visible==logo);
    request=logo; title(); assert(ld32(0x2c5ad4)==8);
    st32(0xf2c708,27); st32(0xf2c704,2); request=loadGame; title();
    assert(!visible && !ld32(0x2c5ad8));
    st32(0x2bc07c,128); title(); assert(visible==newGame && !ld32(0x2c5ad8));
    request=loadGame; title(); assert(ld32(0xf2c700)==1 && ld32(0x2c5ad8)==0x2000);
    st32(0x2c5ad8,0); st32(0xf2c704,3); request=newGame; title();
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
    command(); assert(ld32(0x2c5bb8)==0x10000); restore(); assert(!ld32(0x2c5bb8));
    command(); assert(!ld32(0x2c5bb8)); restore();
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
