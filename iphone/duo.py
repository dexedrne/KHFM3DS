"""Adapt PS2Apple's controller for Final Mix on the unfolded phone."""
from pathlib import Path
from launcher import replace

def apply(backend):
    ui=backend/'ios'
    host=backend/'ports/generic/ios/main.mm'
    replace(host, '        MountedDisc mounted;', '''        // Seed only a missing card. Never replace an existing card or its backups.
        NSArray *siblings = [files contentsOfDirectoryAtPath:support.path error:nil];
        BOOL safe = siblings != nil;
        for (NSString *item in siblings)
            if ([item hasPrefix:@"MemoryCard"] && ![item isEqualToString:@"MemoryCard.ps2.lock"]) safe = NO;
        if (safe) {
            NSURL *blank = [NSBundle.mainBundle URLForResource:@"Blank" withExtension:@"ps2"];
            if (![files copyItemAtURL:blank toURL:card error:nil])
                std::fprintf(stderr, "[mc] could not initialize card\\n");
        }
        MountedDisc mounted;''')
    replace(host, 'serial, documents, nil, defaults,', 'serial, documents, @"Beach.jpg", defaults,')
    launcher=ui/'PS2Launcher.m'
    (ui/'Coat.h').write_bytes(Path(__file__).with_name('Coat.h').read_bytes())
    replace(launcher, 'static SDL_JoystickID chosen_gamepad;', '''#include "Coat.h"
void kh_dress(unsigned char *model) {
    static NSData *coat;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSDictionary *settings = [NSUserDefaults.standardUserDefaults dictionaryForKey:SettingsKey];
        if (![settings[@"kh_coat"] isEqual:@"0"]) {
            NSURL *url = [NSBundle.mainBundle URLForResource:@"Coat" withExtension:@"bin"];
            if (url) coat = [NSData dataWithContentsOfURL:url];
        }
    });
    kh_coat(model,coat.bytes,coat.length);
}
static SDL_JoystickID chosen_gamepad;''')
    replace(launcher, '        [self toggle:@"Virtual controller"', '''        if ([NSBundle.mainBundle URLForResource:@"Coat" withExtension:@"bin"])
            [self toggle:@"Black coat" key:@"kh_coat" fallback:@"1"];
        [self toggle:@"Virtual controller"''')
    replace(launcher, 'return UIInterfaceOrientationMaskLandscape;', 'return UIInterfaceOrientationMaskAll;')
    replace(host, '"LandscapeLeft LandscapeRight"', '"LandscapeLeft LandscapeRight Portrait PortraitUpsideDown"')
    # Keep the field above the controls on both presentation paths.
    gpu=backend/'engine/runtime/src/gs/gpu/gpu.cpp'
    replace(gpu, 'if (output == "stretch") return {sw, sh};',
            'if (sh > sw && g_mobile_scanout) return {sw, sw * .75f};\n    if (output == "stretch") return {sw, sh};')
    replace(gpu, '(h - vh) * 0.5f, vw, vh,',
            'h > w && g_mobile_scanout ? (h - vh) * .18f : (h - vh) * .5f, vw, vh,')
    replace(host, 'if (options.screen != PS2Stretch) {',
            'if (outputH > outputW) rh = rw * .75f;\n        else if (options.screen != PS2Stretch) {')
    replace(host, '(outputH - rh) / 2, rw, rh', '(outputH - rh) * (outputH > outputW ? .18f : .5f), rw, rh')
    replace(launcher,'        if (saved) [controller.values addEntriesFromDictionary:saved];','''        if (saved) [controller.values addEntriesFromDictionary:saved];
        if (!controller.values[@"KHSMC2"]) {
            controller.values[@"KHSMC2"] = @"1";
            controller.values[@"touch_auto_hide"] = @"0";
            controller.values[@"touch_opacity"] = @"80";
            controller.values[@"stick_dead_zone"] = @"10";
        }
        if (!controller.values[@"KHSMC3"]) {
            controller.values[@"KHSMC3"] = @"1";
            controller.values[@"DHD_ASPECT"] = @"stretch";
            controller.values[@"touch_opacity"] = @"60";
        }
        if (!controller.values[@"KHSMC4"]) {
            controller.values[@"KHSMC4"] = @"1";
            controller.values[@"touch_opacity"] = @"25";
            controller.values[@"touch_stick"] = @"floating";
            controller.values[@"touch_size"] = @"auto";
            controller.values[@"touch_auto_hide"] = @"0";
        }
        if (!controller.values[@"KHSMC7"]) {
            controller.values[@"KHSMC7"] = @"1";
            controller.values[@"output_resolution"] = @"reduced";
        }''')
    replace(launcher, '        UIButton *edit = [UIButton buttonWithType:UIButtonTypeSystem];', '''        [self choice:@"Layout" key:@"kh_layout" values:@[@"action", @"custom"]
              labels:@[@"Action", @"Custom"] fallback:@"action"];
        BOOL action = ![self.values[@"kh_layout"] isEqual:@"custom"];
        if (action) {
            [self toggle:@"Show D-pad" key:@"kh_arrows" fallback:@"1"];
            [self toggle:@"L1 shortcuts" key:@"kh_slots" fallback:@"1"];
            [self choice:@"Look sensitivity" key:@"kh_look" values:@[@"50",@"75",@"100",@"125",@"150",@"200"]
                  labels:@[@"50%",@"75%",@"100%",@"125%",@"150%",@"200%"] fallback:@"100"];
            [self choice:@"Button size" key:@"touch_size" values:@[@"85",@"auto",@"105"]
                  labels:@[@"Small",@"Medium",@"Large"] fallback:@"auto"];
        } else {
        UIButton *edit = [UIButton buttonWithType:UIButtonTypeSystem];''')
    replace(launcher,'        [self choice:@"Button opacity"', '''        }
        [self choice:@"Button opacity"''')
    replace(launcher,'            weakSelf.values[key] = value;', '''            weakSelf.values[key] = value;
            if ([key isEqual:@"kh_layout"]) [weakSelf changeTab:weakSelf.tabs];''')
    pad=ui/'PS2Touch.m'
    replace(pad, '''    {.265,.43}, {.90,.57}, {.106,.755}, {.777,.82}, {.095,.23}, {.095,.095},
    {.905,.23}, {.905,.095}, {.445,.91}, {.555,.91}, {.30,.845}, {.65,.895}''',
'''    {.085,.325}, {.91,.695}, {.09,.695}, {.915,.325}, {.175,.074}, {.058,.074},
    {.825,.074}, {.942,.074}, {.077,.94}, {.923,.94}, {.184,.94}, {.816,.94}''')
    replace(pad, 'clamp(MIN(a.size.height*.103, a.size.width*.046), 15, 42)',
            'clamp(MIN(a.size.height*.077, a.size.width*.048), 19, 45)')
    replace(pad,'1.95*u :','1.97*u :')
    replace(pad,'1.2 : 1.95','1.3 : 2.05')
    replace(pad,'-.42*u,w,.84*u','-.52*u,w,1.04*u')
    replace(pad,'    self.visual = next;', '''    if ((next.buttons & ~self.visual.buttons) && !self.editing) {
        static UIImpactFeedbackGenerator *feedback;
        if (!feedback) feedback = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleRigid];
        [feedback impactOccurredWithIntensity:(next.buttons & PS2Circle) ? 0.93 : 0.55];
        [feedback prepare];
    }
    [self commitState:next];
}
- (void)commitState:(PS2TouchPad)next {
    self.visual = next;''')
    replace(pad, '    NSArray *symbols = @[@"△",@"○",@"×",@"□"];', '''    NSArray *symbols = @[@"Y",@"B",@"A",@"X"];
    NSArray<UIColor *> *tints = @[[UIColor colorWithRed:1 green:.82 blue:.28 alpha:1],
        [UIColor colorWithRed:1 green:.4 blue:.39 alpha:1],
        [UIColor colorWithRed:.47 green:1 blue:.52 alpha:1],
        [UIColor colorWithRed:.32 green:.79 blue:1 alpha:1]];''')
    replace(pad, '''        CGFloat faceRadius = (edgeLayout ? .61 : .57)*u;
        drawOutline([UIBezierPath bezierPathWithOvalInRect:circle(f,faceRadius)],on,opacity,edgeLayout);
        glyph(symbols[i],f,.80*u,opacity,on);''','''        CGFloat r = (on ? .61 : .72)*u;
        UIBezierPath *cap = [UIBezierPath bezierPathWithOvalInRect:circle(f,r)];
        UIColor *tint = tints[i], *navy = [UIColor colorWithRed:.02 green:.06 blue:.13 alpha:1];
        [[(on ? tint : navy) colorWithAlphaComponent:on ? .96 : opacity] setFill];
        [cap fill];
        [[tint colorWithAlphaComponent:on ? 1 : opacity] setStroke];
        cap.lineWidth = on ? 2.5 : 1.5;
        [cap stroke];
        NSDictionary *attrs = @{NSFontAttributeName:[UIFont boldSystemFontOfSize:.77*u],
            NSForegroundColorAttributeName:on ? navy : [tint colorWithAlphaComponent:MIN(1,opacity+.32)]};
        CGSize size = [symbols[i] sizeWithAttributes:attrs];
        [symbols[i] drawAtPoint:CGPointMake(f.x-size.width/2,f.y-size.height/2) withAttributes:attrs];''')
    replace(pad, '@[@"L1",@"L2",@"R1",@"R2",@"SELECT",@"START",@"L3",@"R3"]',
            '@[@"LB",@"LT",@"RB",@"RT",@"⧉",@"☰",@"LS",@"RS"]')
    replace(pad,'(edgeLayout ? .09 : .23)*u','.52*u')
    replace(pad,'if (!edgeLayout) {','if (!self.visual.active[a]) {')
    replace(pad, 'path.lineWidth = edge ? 1.65 : 1.35;', '''if (edge) {
        [[UIColor colorWithRed:.04 green:.09 blue:.17 alpha:opacity*.65] setFill];
        if (pressed) [[UIColor colorWithRed:1 green:.83 blue:.36 alpha:.95] setFill];
        [[UIColor colorWithRed:.57 green:.80 blue:1 alpha:opacity*.70] setStroke];
    }
    path.lineWidth = edge ? 1.1 : 1.35;''')
    replace(pad,'        // The first tap wakes the overlay without pressing an invisible button.\n        PadGroup g = waking ? GroupCount : [self groupAt:p];','        PadGroup g = [self groupAt:p];')
    replace(pad, 'PS2AnalogAxes(p.x-finger.origin.x, p.y-finger.origin.y, [self analog],', 'PS2AnalogAxes(1.28*(p.x-finger.origin.x), 1.28*(p.y-finger.origin.y), [self analog],')
    replace(pad, 'if (hypot(x-directions[i].x*1.16,y-directions[i].y*1.16) < .78)', 'if (hypot(x-directions[i].x*1.16,y-directions[i].y*1.16) < .81)')
    replace(pad, ' < .72*u) return g;', ' < .81*u) return g;')

    for name in ('Touch.h','Touch.inc'):
        (ui/name).write_bytes(Path(__file__).with_name(name).read_bytes())
    replace(pad, '@interface PS2LayoutEditor : UIViewController',
            '#include "Touch.inc"\n\n@interface PS2LayoutEditor : UIViewController')
    replace(pad, 'PS2PadView *pad = [[PS2PadView alloc] initWithFrame:ui.bounds];',
            '''Class viewClass = [options[@"kh_layout"] isEqual:@"custom"] ? PS2PadView.class : KHControlPad.class;
    PS2PadView *pad = [[viewClass alloc] initWithFrame:ui.bounds];''')

if __name__=='__main__':
    apply(Path('ps/Backend'))
