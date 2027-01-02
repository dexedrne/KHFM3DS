#pragma once
// PS2 guest addresses mirror host/ovr/action.c. All accesses stay in guest RAM.
#include "arena_drive.h"
#include <atomic>
#include <bit>
#include <algorithm>

namespace smc {
using namespace ps2;
inline std::atomic<unsigned> meter;
inline struct Battle {
    unsigned player, held, tap, repeat, buffer, burst, bars, mover, hitStats, before;
    uint64_t tick, lastGain;
    ArenaDrive drive;
    bool used, restore, chaining;
} b;

inline bool actor(unsigned p) { return p>=0x100000 && p<0x1fff000 && !(p&3); }
inline bool playing() {
    return ld32(0x2bbde0)==3 && !ld32(0x37a378) && !ld32(0x4d9330) && !ld32(0x4d9340) &&
        (ld32(0x2c5958)&0x8104005)==1 && !(ld32(0x2c5960)&4) && ld32(0x2e27a8)!=2 &&
        actor(ld32(0x2e26a0));
}
inline void command() {
    const auto player=ld32(0x2e26a0);
    if(!playing()) { b={}; meter=0; return; }
    if(player!=b.player) { b={}; b.player=player; }
    auto hud=drive_display(&b.drive,++b.tick);
    meter=0x8000u | (hud.kind ? hud.seconds : b.bars) | (hud.kind<<8) | (hud.progress<<10);
    constexpr unsigned jump=4, context=8, evade=16, attack=0x10000;
    const auto state=ld32(player+0x70);
    if(!state) b.used=false;
    if(state!=2) b.burst=0;
    else if(b.burst) --b.burst;
    unsigned held=b.held=ld32(0x2c5bb4), press=b.tap=ld32(0x2c5bb8);
    const auto table=ld32(0x547bac);
    const auto cmd=table+ld8(0x2e2fec)*16;
    if(ld32(0x524f40)!=0x2e3170 || ld32(0x2e3170)!=0x2e2fd8 || ld32(0x2e2fe4) ||
       !ld32(0x2e2fe8) || !actor(table) || ld8(cmd+6)!=1 || ld8(cmd+8) || (held&0x40000)) {
        b.buffer=b.repeat=0;
        b.chaining=false;
        return;
    }
    // A held menu confirm must not start a fresh attack chain on return.
    if(!(held&attack)) b.chaining=false;
    if(press&attack) b.chaining=true;
    if((held&context) && (press&(attack|evade)) &&
       drive_start(&b.drive,press&evade ? DRIVE_SHADOW : DRIVE_LIGHT,b.tick,b.bars)) {
        b.bars-=DRIVE_COST;
        b.chaining=false;
        b.buffer=b.repeat=0;
        held&=~(context|attack|evade);
        press&=~(context|attack|evade);
    }
    if(press&(evade|jump)) {
        b.buffer=b.repeat=0;
        if((press&evade) && state==2 && !b.used && !b.burst) {
            b.used=true;
            b.burst=6;
            press&=~evade;
            drive_evaded(&b.drive,b.tick,b.tick+b.burst);
        }
    } else if(b.chaining || b.buffer) {
        if(press&attack) b.buffer=6;
        if(b.repeat) --b.repeat;
        if(!(ld32(0x2e2fe0)&1) && (!b.repeat || b.buffer)) {
            press|=attack;
            b.buffer=0;
            b.repeat=9;
        } else if(b.buffer) --b.buffer;
    } else b.repeat=0;
    st32(0x2c5bb4,held);
    st32(0x2c5bb8,press);
    b.restore=true;
}
inline void restore() {
    if(b.restore) { st32(0x2c5bb4,b.held); st32(0x2c5bb8,b.tap); b.restore=false; }
}
inline void motion(unsigned v) {
    if(b.burst && b.mover==b.player && playing() && ld32(b.player+0x70)==2 && actor(v)) {
        float speed=std::bit_cast<float>(ld32(v+12));
        if(speed>0) st32(v+12,std::bit_cast<unsigned>(speed*(1.f+0.25f*b.burst)));
    }
}
inline void beginHit(unsigned target,unsigned msg) {
    b.hitStats=0;
    if(!playing() || b.player!=ld32(0x2e26a0) || !actor(target) || !actor(msg) ||
       ld32(msg+4)!=b.player || target==b.player) return;
    auto info=ld32(target+0x130), stats=ld32(target+0x6c);
    if(!actor(info) || !actor(stats) || stats==0x304c70 || (ld32(info+0x4c)&65535)<10) return;
    b.hitStats=stats;
    b.before=ld32(stats+0x3c);
}
// Use the same HP slot, dirty flag and save mirror as partystat's func_00141468.
inline void hp(unsigned stats,unsigned value) {
    st32(stats+0x3c,value);
    st32(stats,ld32(stats)&~4u);
    unsigned mirror=ld32(stats+0xc8);
    if(mirror>=0x100000 && mirror<0x1fffffe) st8(mirror+1,value);
}
inline void finishHit(unsigned stats) {
    if(!stats || stats!=b.hitStats) return;
    b.hitStats=0;
    auto after=ld32(stats+0x3c);
    if(after>=b.before || b.before>0xffff) return;
    if(!drive_active(&b.drive,b.tick)) {
        if(b.bars<DRIVE_COST && (!b.lastGain || b.tick-b.lastGain>=DRIVE_HIT_SPACING)) {
            b.lastGain=b.tick;
            ++b.bars;
        }
        return;
    }
    int heal=0,damage=b.before-after;
    unsigned extra=drive_hit(&b.drive,b.tick,damage,&heal)-damage;
    if(extra && after) hp(stats,after-std::min(after,extra));
    auto hero=ld32(b.player+0x6c);
    if(heal && actor(hero) && hero!=0x304c70 && ld32(hero+0x3c))
        hp(hero,std::min(ld32(hero+0x40),ld32(hero+0x3c)+heal));
}
}
