// This view never synthesizes inputs or intercepts the player's touches.
@interface KHCommands : UIView
@property(nonatomic) unsigned snapshot;
@end

@implementation KHCommands
- (void)drawRect:(CGRect)rect {
    unsigned v=self.snapshot;
    if (!v) return;
    NSArray *names=@[@"—",@"Attack",@"Magic",@"Items",@"Talk",@"Open",@"Summon",@"Save"];
    UIColor *gold=[UIColor colorWithRed:1 green:.81 blue:.20 alpha:1];
    UIColor *accent=(v&(1u<<25)) ? [UIColor colorWithRed:.86 green:.16 blue:.08 alpha:1] :
        [UIColor colorWithRed:.09 green:.43 blue:.71 alpha:1];
    CGContextRef ctx=UIGraphicsGetCurrentContext();
    CGFloat scale=CGRectGetWidth(self.bounds)/160;
    CGContextScaleCTM(ctx,scale,scale);
    [accent setFill];
    UIRectFill(CGRectMake(4,0,142,20));
    [[UIColor.blackColor colorWithAlphaComponent:.24] setFill];
    for (int i=0;i<8;i++) for (int j=0;j<4;j++)
        if ((i+j)%2) UIRectFill(CGRectMake(106+5*i,5*j,5,5));
    [@"COMMAND" drawAtPoint:CGPointMake(12,1) withAttributes:@{
        NSForegroundColorAttributeName:UIColor.whiteColor, NSKernAttributeName:@1,
        NSFontAttributeName:[UIFont italicSystemFontOfSize:14]}];
    for (unsigned i=0;i<((v>>18)&7);i++) {
        BOOL hot=i==((v>>16)&3), dim=v&(1u<<(21+i));
        CGFloat y=21+i*26, x=hot ? 9 : 4;
        UIBezierPath *path=[UIBezierPath bezierPath];
        [path moveToPoint:CGPointMake(x,y)];
        [path addLineToPoint:CGPointMake(x+146,y)];
        [path addLineToPoint:CGPointMake(x+139,y+24)];
        [path addLineToPoint:CGPointMake(x,y+24)];
        [path closePath];
        [(hot ? gold : [UIColor colorWithRed:.035 green:.055 blue:.12 alpha:.92]) setFill];
        [path fill];
        [[UIColor colorWithWhite:1 alpha:hot ? 1 : .42] setStroke];
        [path stroke];
        [accent setFill];
        UIRectFill(CGRectMake(x+2,y+2,4,20));
        NSString *text=names[(v>>(4*i))&15];
        UIColor *ink=hot ? UIColor.blackColor : UIColor.whiteColor;
        [text drawAtPoint:CGPointMake(x+15,y+1) withAttributes:@{
            NSFontAttributeName:[UIFont boldSystemFontOfSize:17],
            NSForegroundColorAttributeName:dim ? [ink colorWithAlphaComponent:.55] : ink}];
    }
}
@end
