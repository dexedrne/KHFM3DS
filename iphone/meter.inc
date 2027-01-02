    extern unsigned smc_meter(void);
    extern unsigned kh_commands(void);
    KHCommands *list = [KHCommands new];
    list.userInteractionEnabled = NO;
    list.backgroundColor = UIColor.clearColor;
    list.hidden = YES;
    list.contentMode = UIViewContentModeRedraw;
    [ui addSubview:list];
    __weak KHCommands *weakList = list;
    UILabel *drive = [UILabel new];
    drive.textColor = UIColor.systemYellowColor;
    drive.backgroundColor = [UIColor colorWithRed:.035 green:.055 blue:.12 alpha:.86];
    drive.font = [UIFont monospacedDigitSystemFontOfSize:14 weight:UIFontWeightBold];
    drive.layer.cornerRadius = 7;
    drive.clipsToBounds = YES;
    drive.hidden = YES;
    drive.translatesAutoresizingMaskIntoConstraints = NO;
    [ui addSubview:drive];
    [NSLayoutConstraint activateConstraints:@[
        [drive.centerXAnchor constraintEqualToAnchor:ui.centerXAnchor],
        [drive.topAnchor constraintEqualToAnchor:ui.safeAreaLayoutGuide.topAnchor constant:28]
    ]];
    extern unsigned kh_menu(void);
    extern void kh_press(unsigned);
    // The game draws its own menu and card picker. Transparent hit targets
    // follow the three native rows in the 512 by 384 title coordinate space.
    UIView *targets=[[UIView alloc] initWithFrame:ui.bounds];
    targets.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    targets.hidden=YES;
    [ui addSubview:targets];
    NSArray *names=@[@"Start",@"New Game",@"Load",@"Special Movie"];
    for (unsigned i=0;i<names.count;i++) {
        UIButton *key=[UIButton buttonWithType:UIButtonTypeCustom];
        key.accessibilityLabel=names[i];
        [key addAction:[UIAction actionWithHandler:^(UIAction *a) { kh_press(i+1); }]
            forControlEvents:UIControlEventTouchUpInside];
        [targets addSubview:key];
    }
    __weak UIView *weakTargets=targets;
    __weak UILabel *weakDrive = drive;
    __block unsigned lastMeter=0;
    [NSTimer scheduledTimerWithTimeInterval:1.0/30 repeats:YES block:^(NSTimer *time) {
        UILabel *bar = weakDrive;
        if (!bar || !bar.window) { [time invalidate]; return; }
        KHCommands *panel=weakList;
        unsigned state=kh_commands();
        if (panel.snapshot!=state) {
            panel.snapshot=state;
            panel.hidden=!state;
            [panel setNeedsDisplay];
        }
        if (state) {
            UIView *surface=panel.superview;
            CGRect bounds=UIEdgeInsetsInsetRect(surface.bounds,surface.safeAreaInsets);
            CGFloat w=MIN(166,MAX(104,MIN(bounds.size.width*.28,bounds.size.height*.3)));
            CGFloat h=w*.8;
            CGFloat y=CGRectGetMaxY(bounds)-h-8;
            if (surface.bounds.size.height>surface.bounds.size.width)
                y=(surface.bounds.size.height-surface.bounds.size.width*.75)*.18+surface.bounds.size.width*.75-h-6;
            else if (!playingPad.hidden) y=CGRectGetMinY(bounds)+5;
            panel.frame=CGRectIntegral(CGRectMake(bounds.origin.x+5,y,w,h));
        }
        unsigned menu = kh_menu();
        UIView *title=weakTargets;
        title.hidden=!menu;
        playingPad.artwork.hidden=menu!=0;
        if (menu) {
            CGFloat w=title.bounds.size.width, h=title.bounds.size.height;
            CGFloat vw=w, vh=h, y=0;
            if (h>w) { vh=w*.75; y=(h-vh)*.18; }
            else if (![options[@"DHD_ASPECT"] isEqual:@"stretch"]) {
                CGFloat aspect=[options[@"DHD_ASPECT"] isEqual:@"16:9"] ? 16.0/9 : 4.0/3;
                vw=MIN(w,h*aspect); vh=vw/aspect; y=(h-vh)/2;
            }
            unsigned i=0;
            for (UIView *key in title.subviews) {
                key.hidden=(menu==1)!=(i==0);
                key.frame=i ? CGRectMake((w-vw)/2,y+vh*(270+36*(i-1))/384,vw*.5,vh*36/384)
                            : title.bounds;
                ++i;
            }
        }
        unsigned m = smc_meter(), kind = m>>8 & 3;
        if ([playingPad isKindOfClass:KHControlPad.class]) {
            KHControlPad *controls=(KHControlPad *)playingPad;
            if (controls.field != (m != 0)) {
                controls.field = (m != 0);
                [controls.artwork setNeedsDisplay];
            }
        }
        if (m==lastMeter) return;
        lastMeter=m;
        bar.hidden = !m;
        if (!m) return;
        if (kind) bar.text = [NSString stringWithFormat:@"  %@  %us  %@  ", kind == 1 ? @"SHADOW" : @"LIGHT",
            m & 255, kind == 1 ? (m & 1024 ? @"Counter" : @"Air dash") :
            [NSString stringWithFormat:@"%u/3", m>>10 & 3]];
        else bar.text = (m & 255) == 3 ? @"  Y + B  Light    Y + X  Shadow  " :
            [NSString stringWithFormat:@"  DRIVE  %u/3  ", m & 255];
    }];
