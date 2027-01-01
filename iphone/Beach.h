#pragma once
#import <UIKit/UIKit.h>

// The same layout is used for the local disc picker and the game's start prompt.
static UIView *KHBeach(UIView *parent, UIButton *start, UILabel *status, UILabel *help) {
    UIView *page = [[UIView alloc] initWithFrame:parent.bounds];
    page.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    page.backgroundColor = UIColor.whiteColor;
    page.clipsToBounds = YES;
    [parent addSubview:page];
    UIImageView *sea = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Beach.jpg"]];
    sea.translatesAutoresizingMaskIntoConstraints = NO;
    [page addSubview:sea];
    UIColor *ink = [UIColor colorWithRed:.07 green:.15 blue:.27 alpha:1];
    UILabel *title = [UILabel new];
    title.text = @"KHSMC";
    title.textColor = ink;
    title.font = [UIFont fontWithName:@"Baskerville-Bold" size:78] ?: [UIFont boldSystemFontOfSize:72];
    title.adjustsFontSizeToFitWidth = YES;
    title.minimumScaleFactor = .34;
    title.accessibilityTraits = UIAccessibilityTraitHeader;
    UILabel *crown = [UILabel new];
    crown.text = @"♛";
    crown.font = [UIFont systemFontOfSize:32];
    crown.textColor = [UIColor colorWithRed:.76 green:.52 blue:.18 alpha:1];
    UIButtonConfiguration *style = [UIButtonConfiguration filledButtonConfiguration];
    style.baseBackgroundColor = ink;
    style.baseForegroundColor = UIColor.whiteColor;
    style.cornerStyle = UIButtonConfigurationCornerStyleCapsule;
    style.title = @"Start";
    style.image = [UIImage systemImageNamed:@"play.fill"];
    style.imagePadding = 10;
    start.configuration = style;
    for (UILabel *label in @[help,status]) {
        label.font = [UIFont systemFontOfSize:13 weight:UIFontWeightMedium];
        label.textColor = ink;
        label.numberOfLines = 2;
        label.adjustsFontSizeToFitWidth = YES;
        label.minimumScaleFactor = .76;
    }
    for (UILabel *label in @[title,crown,help,status]) label.textAlignment = NSTextAlignmentCenter;
    UIStackView *buttons = [[UIStackView alloc] initWithArrangedSubviews:@[start]];
    buttons.axis = UILayoutConstraintAxisVertical;
    buttons.spacing = 4;
    UIStackView *menu = [[UIStackView alloc] initWithArrangedSubviews:@[crown,title,buttons,help,status]];
    menu.translatesAutoresizingMaskIntoConstraints = NO;
    menu.axis = UILayoutConstraintAxisVertical;
    menu.spacing = 5;
    [menu setCustomSpacing:16 afterView:title];
    [menu setCustomSpacing:12 afterView:buttons];
    [page addSubview:menu];
    UILayoutGuide *safe = page.safeAreaLayoutGuide;
    NSLayoutConstraint *startHeight = [start.heightAnchor constraintEqualToConstant:48];
    startHeight.priority = 999;
    [NSLayoutConstraint activateConstraints:@[
        [sea.topAnchor constraintEqualToAnchor:page.topAnchor],
        [sea.heightAnchor constraintEqualToAnchor:page.heightAnchor],
        [sea.widthAnchor constraintEqualToAnchor:sea.heightAnchor],
        [NSLayoutConstraint constraintWithItem:sea attribute:NSLayoutAttributeCenterX relatedBy:NSLayoutRelationEqual
            toItem:page attribute:NSLayoutAttributeCenterX multiplier:1.44 constant:0],
        [menu.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:22],
        [menu.widthAnchor constraintEqualToAnchor:safe.widthAnchor multiplier:.37],
        [menu.centerYAnchor constraintEqualToAnchor:safe.centerYAnchor],
        [menu.heightAnchor constraintLessThanOrEqualToAnchor:safe.heightAnchor constant:-12],
        startHeight
    ]];
    return page;
}
