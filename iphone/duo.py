"""Adapt PS2Apple's landscape controller for Final Mix on the unfolded phone."""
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
    replace(launcher,'        if (saved) [controller.values addEntriesFromDictionary:saved];','''        if (saved) [controller.values addEntriesFromDictionary:saved];
        if (!controller.values[@"KHSMC2"]) {
            controller.values[@"KHSMC2"] = @"1";
            controller.values[@"touch_auto_hide"] = @"0";
            controller.values[@"touch_opacity"] = @"80";
            controller.values[@"output_resolution"] = @"display";
            controller.values[@"stick_dead_zone"] = @"10";
        }
        if (!controller.values[@"KHSMC3"]) {
            controller.values[@"KHSMC3"] = @"1";
            controller.values[@"DHD_ASPECT"] = @"stretch";
            controller.values[@"touch_opacity"] = @"60";
        }''')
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

if __name__=='__main__':
    apply(Path('ps/Backend'))
