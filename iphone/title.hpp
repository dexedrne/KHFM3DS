#pragma once
#include <atomic>
namespace smc {
// dktitle.x func_00f228c8 owns the start prompt (26) and menu (27).
enum Title { hidden, logo, newGame, loadGame, movie };
inline std::atomic<unsigned> visible, request;
inline unsigned lifetime;
inline void vblank() {
    if (lifetime && !--lifetime) { visible=hidden; request=hidden; }
}
inline void title() {
    using namespace ps2;
    const auto state=ld32(0xf2c708), cursor=ld32(0xf2c700);
    const auto tap=request.exchange(hidden);
    unsigned next=hidden;
    if (!ld32(0x2b6774)) {
        if (state==26) {
            next=logo;
            if (tap==logo) st32(0x2c5ad4,ld32(0x2c5ad4)|8);
        }
        // Leave alternative menu layouts and the save picker to the game.
        if (state==27 && ld32(0xf2c704)==2 && cursor<=2 && ld32(0x2bc07c)==128) {
            next=newGame+cursor;
            if (tap>=newGame && tap<=movie) {
                st32(0xf2c700,tap-newGame);
                st32(0x2c5ad8,ld32(0x2c5ad8)|0x2000);
                next=tap;
            }
        }
    }
    visible=next;
    lifetime=5;
}
}
