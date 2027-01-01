// Included after PS2PadView so both layouts share its touch lifetime,
// gamepad detection, idle timer and latched PS2 input.
#include "Touch.h"

@interface KHControlPad : PS2PadView
@property(nonatomic) unsigned pressed;
@property(nonatomic) BOOL field;
@property(nonatomic) CGRect previousArea;
@end

@implementation KHControlPad
- (CGRect)area {
    return UIEdgeInsetsInsetRect(self.bounds,self.safeAreaInsets);
}
- (KHLayout)layout {
    CGSize s=self.area.size;
    NSInteger size=[self.settings[@"touch_size"] integerValue];
    return kh_layout(s.width,s.height,size ?: 100,
                     ![self.settings[@"kh_arrows"] isEqual:@"0"],
                     ![self.settings[@"kh_slots"] isEqual:@"0"]);
}
- (CGFloat)radius {
    NSString *size=self.settings[@"touch_analog_size"];
    return self.layout.size*.85*([size isEqual:@"standard"] ? .84 : [size isEqual:@"extra_large"] ? 1.18 : 1);
}
- (CGPoint)center:(PadGroup)group {
    KHPoint c=kh_home(self.layout,group==RightStick);
    return CGPointMake(self.area.origin.x+c.x,self.area.origin.y+c.y);
}
- (int)keyAt:(CGPoint)p {
    CGRect a=self.area;
    return kh_at(self.layout,p.x-a.origin.x,p.y-a.origin.y);
}
- (PadGroup)groupAt:(CGPoint)p {
    if ([self keyAt:p]>=0) return Face;
    PadGroup group=p.x<CGRectGetMidX(self.area) ? LeftStick : RightStick;
    for (PS2Finger *other in self.fingers.objectEnumerator)
        if (other.group==group) return GroupCount;
    if ([self.settings[@"touch_stick"] isEqual:@"fixed"]) {
        CGPoint c=[self center:group];
        if (hypot(p.x-c.x,p.y-c.y)>self.radius) return GroupCount;
    }
    return group;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    if (!CGRectEqualToRect(self.previousArea,self.area)) {
        self.previousArea=self.area;
        [self clear];
    }
}
- (void)clear {
    self.pressed=0;
    [super clear];
}
- (void)publish {
    static const uint16_t masks[KHKeys]={
        PS2Up,PS2Down,PS2Left,PS2Right,PS2Cross,PS2Circle,PS2Square,PS2Triangle,
        PS2L2,PS2L1,PS2L3,PS2Start,PS2Select,PS2R3,PS2R1,PS2R2,
        PS2L1|PS2Cross,PS2L1|PS2Circle,PS2L1|PS2Square,PS2L1|PS2Triangle
    };
    unsigned pressed=0;
    PS2TouchPad next={.enabled=!self.hidden};
    for (PS2Finger *finger in self.fingers.objectEnumerator) {
        if (finger.group==Face) {
            int key=[self keyAt:finger.point];
            if (key>=0) {
                pressed|=1u<<key;
                next.buttons|=masks[key];
            }
        } else if (finger.group==LeftStick || finger.group==RightStick) {
            int side=finger.group==RightStick;
            KHPoint origin={finger.origin.x,finger.origin.y}, p={finger.point.x,finger.point.y};
            CGFloat sensitivity=side ? [self.settings[@"kh_look"] doubleValue] : 100;
            KHPoint v=kh_drag(&origin,p,self.radius*100/(sensitivity ?: 100),
                              [self.settings[@"touch_stick"] isEqual:@"fixed"]);
            finger.origin=CGPointMake(origin.x,origin.y);
            next.active[side]=true;
            next.x[side]=v.x; next.y[side]=v.y;
        }
    }
    if (pressed & ~self.pressed)
        [[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight] impactOccurred];
    self.pressed=pressed;
    [self commitState:next];
}
- (void)drawControls {
    KHLayout a=self.layout;
    if (a.size<=0) return;
    CGFloat idle=clamp([self.settings[@"touch_opacity"] doubleValue]/100,.15,1);
    CGFloat active=idle+.7*(1-idle);
    NSArray *labels=@[@"↑",@"↓",@"←",@"→",
        self.field ? @"A\nJump" : @"A\nCancel",self.field ? @"B\nAttack" : @"B\nConfirm",
        self.field ? @"X\nEvade" : @"X",self.field ? @"Y\nInteract" : @"Y",
        @"L2",@"L1",@"L3",@"Menu",@"Select",@"R3",@"R1",@"R2",@"L1+A",@"L1+B",@"L1+X",@"L1+Y"];
    NSArray *colors=@[UIColor.systemRedColor,UIColor.systemTealColor,UIColor.systemBlueColor,UIColor.systemGreenColor];
    NSShadow *shadow=[NSShadow new];
    shadow.shadowOffset=CGSizeMake(0,1);
    shadow.shadowColor=[UIColor.blackColor colorWithAlphaComponent:.7];
    for (int i=0;i<KHKeys;i++) {
        if (!kh_visible(a,i)) continue;
        BOOL down=(self.pressed & (1u<<i))!=0;
        CGFloat alpha=down ? active : idle;
        KHPoint p=kh_center(a,i);
        CGPoint c=CGPointMake(self.area.origin.x+p.x,self.area.origin.y+p.y);
        UIBezierPath *cap=[UIBezierPath bezierPathWithOvalInRect:circle(c,a.size/2)];
        UIColor *accent=i>=KHFace && i<KHShoulders ? colors[i-KHFace] : nil;
        UIColor *fill=down ? (accent ?: UIColor.systemBrownColor) : UIColor.blackColor;
        [[fill colorWithAlphaComponent:.7*alpha] setFill];
        [[(accent ?: UIColor.whiteColor) colorWithAlphaComponent:accent ? .4+.6*alpha : alpha] setStroke];
        cap.lineWidth=down ? 2.5 : 1;
        [cap fill]; [cap stroke];
        UIFont *font=[UIFont boldSystemFontOfSize:MIN(14,a.size*(accent ? .22 : .25))];
        NSDictionary *attrs=@{NSFontAttributeName:font,NSShadowAttributeName:shadow,
            NSForegroundColorAttributeName:[(down ? UIColor.systemYellowColor : UIColor.whiteColor)
                                              colorWithAlphaComponent:.3+.7*alpha]};
        NSArray *lines=[labels[i] componentsSeparatedByString:@"\n"];
        CGFloat y=c.y-font.lineHeight*lines.count/2;
        for (NSString *line in lines) {
            [line drawAtPoint:CGPointMake(c.x-[line sizeWithAttributes:attrs].width/2,y) withAttributes:attrs];
            y+=font.lineHeight;
        }
    }
    CGFloat r=self.radius;
    for (int side=0;side<2;side++) {
        BOOL held=self.visual.active[side];
        if (!held && ![self.settings[@"touch_stick"] isEqual:@"fixed"]) continue;
        PadGroup g=side ? RightStick : LeftStick;
        CGPoint center=[self center:g];
        for (PS2Finger *finger in self.fingers.objectEnumerator)
            if (finger.group==g) center=finger.origin;
        CGPoint knob=CGPointMake(center.x+r*self.visual.x[side],center.y+r*self.visual.y[side]);
        CGFloat alpha=held ? active : idle;
        for (int j=0;j<2;j++) {
            UIBezierPath *ring=[UIBezierPath bezierPathWithOvalInRect:circle(j ? knob : center,j ? .35*r : r)];
            [[UIColor.blackColor colorWithAlphaComponent:alpha*(j ? .6 : .12)] setFill];
            [[UIColor.whiteColor colorWithAlphaComponent:alpha] setStroke];
            ring.lineWidth=1.5;
            [ring fill]; [ring stroke];
        }
    }
}
@end
