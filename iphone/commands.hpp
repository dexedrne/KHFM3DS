#pragma once
#include <atomic>

namespace smc {
inline std::atomic<unsigned> commands;
inline unsigned hudAge;
inline void expireHud() {
    if (hudAge && !--hudAge) commands=0;
}

// Mirror only the root command list. The game keeps input, special actions
// and all submenu drawing. A nonzero result suppresses this list's PS2 pass.
inline unsigned hud(unsigned menu, unsigned list, unsigned active, unsigned opacity) {
    using namespace ps2;
    if (menu || !active || list!=0x2e2fd8 || ld32(0x2e3174) || opacity!=0x3f800000) return commands=0;
    unsigned n=ld32(list+16), cursor=ld32(list+12), ids=ld32(list+20);
    if (n<1 || n>4 || cursor>=n) return commands=0;
    unsigned flags=(1u<<31) | (cursor<<16) | (n<<18) | ((ld32(list+4)&15)<<21);
    for (unsigned i=0;i<n;i++) {
        unsigned id=(ids>>(8*i))&255;
        if (id==66) id=0;
        else if (id==54) id=7;
        else if (id>6) return commands=0;
        flags|=id<<(4*i);
    }
    if (ld32(0x2c5958)&1) flags|=1u<<25;
    hudAge=6;
    commands=flags;
    return flags;
}
}
