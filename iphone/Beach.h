#pragma once
#import <UIKit/UIKit.h>

static UIColor *KHInk(void) {
    return [UIColor colorWithRed:.055 green:.13 blue:.23 alpha:1];
}

@interface KHBeachView : UIView
@property(nonatomic,strong) UIImageView *sea;
@property(nonatomic,strong) UIStackView *menu;
@property(nonatomic,strong) UILabel *wordmark;
@end

@implementation KHBeachView
- (void)layoutSubviews {
    [super layoutSubviews];
    CGRect safe = UIEdgeInsetsInsetRect(self.bounds,self.safeAreaInsets);
    CGFloat w=safe.size.width, h=safe.size.height;
    BOOL portrait = h>w;
    CGFloat width = MIN(360,portrait ? w-36 : w*.45);
    self.wordmark.font = [UIFont fontWithName:@"Baskerville-BoldItalic" size:MIN(width*.24,h*.16)];
    self.menu.spacing = h<400 ? 2 : 7;
    CGFloat height = [self.menu systemLayoutSizeFittingSize:CGSizeMake(width,0)
        withHorizontalFittingPriority:UILayoutPriorityRequired
        verticalFittingPriority:UILayoutPriorityFittingSizeLevel].height;
    height = MIN(height,h);
    CGFloat side = portrait ? MIN(w*1.12,h-height-8) : h;
    CGFloat x = portrait ? CGRectGetMidX(safe) : safe.origin.x+w*.74;
    CGFloat y = portrait ? safe.origin.y+(h-side-height)*.4 : safe.origin.y;
    self.sea.frame = CGRectMake(x-side*.5,y,side,side);
    CGFloat cx = portrait ? x : safe.origin.x+w*.255;
    CGFloat top = portrait ? y+side+4 : CGRectGetMidY(safe)-height*.5;
    self.menu.frame = CGRectIntegral(CGRectMake(cx-width*.5,top,width,height));
}
@end

static UIView *KHBeach(UIView *parent, UIButton *start, UILabel *status, UILabel *help) {
    KHBeachView *page = [[KHBeachView alloc] initWithFrame:parent.bounds];
    page.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    page.backgroundColor = UIColor.whiteColor;
    page.clipsToBounds = YES;
    [parent addSubview:page];
    page.sea = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Beach.jpg"]];
    [page addSubview:page.sea];

    UILabel *title = [UILabel new];
    page.wordmark = title;
    title.text = @"KHSMC";
    title.textColor = KHInk();
    title.adjustsFontSizeToFitWidth = YES;
    title.minimumScaleFactor = .55;
    title.textAlignment = NSTextAlignmentCenter;
    title.accessibilityTraits = UIAccessibilityTraitHeader;
    UIView *rule = [UIView new];
    rule.backgroundColor = [UIColor colorWithRed:.18 green:.63 blue:.68 alpha:.8];
    [rule.heightAnchor constraintEqualToConstant:1].active = YES;
    UIButtonConfiguration *play=[UIButtonConfiguration plainButtonConfiguration];
    play.baseForegroundColor=KHInk();
    play.attributedTitle=[[NSAttributedString alloc] initWithString:@"PLAY" attributes:@{
        NSFontAttributeName:[UIFont boldSystemFontOfSize:18], NSKernAttributeName:@3}];
    start.configuration=play;
    for (UILabel *label in @[help,status]) {
        label.font = [UIFont systemFontOfSize:12 weight:UIFontWeightMedium];
        label.textColor = [KHInk() colorWithAlphaComponent:.75];
        label.textAlignment = NSTextAlignmentCenter;
        label.numberOfLines = 2;
        label.adjustsFontSizeToFitWidth = YES;
        label.minimumScaleFactor = .75;
    }
    UIStackView *buttons = [[UIStackView alloc] initWithArrangedSubviews:@[start]];
    buttons.axis = UILayoutConstraintAxisVertical;
    NSLayoutConstraint *startHeight = [start.heightAnchor constraintEqualToConstant:48];
    startHeight.priority = 999;
    startHeight.active = YES;
    page.menu = [[UIStackView alloc] initWithArrangedSubviews:@[title,rule,buttons,help,status]];
    page.menu.axis = UILayoutConstraintAxisVertical;
    [page addSubview:page.menu];
    return page;
}
