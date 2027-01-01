"""Insert command, movement and damage hooks into the translated game units."""
from pathlib import Path
import shutil
from launcher import replace

def install(root, generated, backend):
    for source in [root/'iphone/action.hpp',root/'host/ovr/arena_drive.h']:
        shutil.copy2(source,generated)
    for unit, hooks in {
        '000B': {'12E4B0':'command()', '12E940':'restore()'},
        '0009': {'126E80':'b.mover=c.r[4].w[0]', '126F08':'motion(c.r[16].w[0])'},
        '000D': {'1349D0':'beginHit(c.r[4].w[0],c.r[5].w[0])', '134B88':'finishHit(c.r[3].w[0])'},
    }.items():
        path=generated/f'unit_{unit}.cpp'
        replace(path,'#include "units.hpp"','#include "units.hpp"\n#include "action.hpp"')
        for pc, hook in hooks.items():
            label=f'L_00{pc}:'
            replace(path,label,label+f'\n    smc::{hook};')
    with (generated/'unit_000B.cpp').open('a') as stream:
        stream.write('\nextern "C" unsigned smc_meter() { return smc::meter.load(); }\n')
    title(root,generated,backend)

def title(root,generated,backend):
    shutil.copy2(root/'iphone/title.hpp',generated)
    overlay, = [p for p in generated.glob('m_00F20000_*_unit_0000.cpp') if 'L_00F228C8:' in p.read_text()]
    replace(overlay,'#include "units.hpp"','#include "units.hpp"\n#include "title.hpp"')
    replace(overlay,'L_00F228C8:', 'L_00F228C8:\n    smc::title();')
    with overlay.open('a') as stream:
        stream.write('''
extern "C" unsigned kh_menu() { return smc::visible.load(); }
extern "C" void kh_press(unsigned choice) { smc::request.store(choice); }
extern "C" void kh_vblank() { smc::vblank(); }
''')
    interface(root,backend)

def interface(root,backend):
    host=backend/'ports/generic/ios/main.mm'
    replace(host,'void register_generated_code();','''void register_generated_code();
extern "C" void kh_vblank();''')
    replace(host, 'ps2::g_options.on_vblank = [&] {', 'ps2::g_options.on_vblank = [&] {\n        kh_vblank();')
    hud=(root/'iphone/meter.inc').read_text()
    pad=backend/'ios/PS2Touch.m'
    replace(pad,'#import "PS2AppleUI.h"','#import "PS2AppleUI.h"\n#import "Beach.h"')
    replace(pad,'    playingPad = pad;', '    playingPad = pad;\n'+hud)

if __name__=='__main__':
    install(Path('kh'),Path('stage/Generated'),Path('ps/Backend'))
