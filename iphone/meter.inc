    extern unsigned smc_meter(void);
    UILabel *drive = [UILabel new];
    drive.textColor = UIColor.systemYellowColor;
    drive.backgroundColor = [UIColor colorWithWhite:0 alpha:0.72];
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
    UIButton *start = [UIButton buttonWithType:UIButtonTypeSystem];
    UILabel *hint = [UILabel new];
    hint.text = @"Ⓑ Confirm     Ⓐ Back";
    UIView *beach = KHBeach(ui, start, [UILabel new], hint);
    UIStackView *buttons = (UIStackView *)start.superview;
    NSArray *titles = @[@"Start",@"New Game",@"Load",@"Special Movie"];
    for (unsigned i = 0; i < titles.count; i++) {
        UIButton *key = i ? [UIButton buttonWithType:UIButtonTypeSystem] : start;
        if (i) {
            [buttons addArrangedSubview:key];
            NSLayoutConstraint *height = [key.heightAnchor constraintEqualToConstant:44];
            height.priority = 999; height.active = YES;
        }
        [key addAction:[UIAction actionWithHandler:^(UIAction *a) { kh_press(i+1); }]
            forControlEvents:UIControlEventTouchUpInside];
    }
    beach.hidden = YES;
    __weak UIView *weakBeach = beach;
    __weak UIStackView *weakButtons = buttons;
    __block unsigned previous = 0;
    __weak UILabel *weakDrive = drive;
    [NSTimer scheduledTimerWithTimeInterval:0.08 repeats:YES block:^(NSTimer *time) {
        UILabel *bar = weakDrive;
        if (!bar || !bar.window) { [time invalidate]; return; }
        unsigned menu = kh_menu();
        if (menu != previous) {
            previous = menu;
            weakBeach.hidden = !menu;
            unsigned i = 0;
            for (UIButton *key in weakButtons.arrangedSubviews) {
                BOOL selected = menu == i+1;
                key.hidden = (menu == 1) != (i == 0);
                UIButtonConfiguration *style = selected ? [UIButtonConfiguration filledButtonConfiguration]
                                                        : [UIButtonConfiguration plainButtonConfiguration];
                style.baseBackgroundColor = [UIColor colorWithRed:.07 green:.15 blue:.27 alpha:1];
                style.baseForegroundColor = selected ? UIColor.whiteColor : style.baseBackgroundColor;
                style.cornerStyle = UIButtonConfigurationCornerStyleCapsule;
                style.title = titles[i++];
                if (selected) style.image = [UIImage systemImageNamed:@"play.fill"];
                style.imagePadding = 10;
                key.configuration = style;
                key.accessibilityTraits = UIAccessibilityTraitButton | (selected ? UIAccessibilityTraitSelected : 0);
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
        bar.hidden = !m;
        if (!m) return;
        if (kind) bar.text = [NSString stringWithFormat:@"  %@  %us  %@  ", kind == 1 ? @"SHADOW" : @"LIGHT",
            m & 255, kind == 1 ? (m & 1024 ? @"Counter" : @"Air dash") :
            [NSString stringWithFormat:@"%u/3", m>>10 & 3]];
        else bar.text = (m & 255) == 3 ? @"  Y + B  Light    Y + X  Shadow  " :
            [NSString stringWithFormat:@"  DRIVE  %u/3  ", m & 255];
    }];
