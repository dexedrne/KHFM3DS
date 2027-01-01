#pragma once
#include <math.h>
#include <stdbool.h>

// Relative to the safe area. The D-pad and ABXY share a baseline.
typedef struct {
    double width, height, size;
    bool arrows, shortcuts;
} KHLayout;
typedef struct { double x, y; } KHPoint;
enum { KHFace=4, KHShoulders=8, KHSlots=16, KHKeys=20 };

static inline KHLayout kh_layout(double w, double h, int scale, bool arrows, bool shortcuts) {
    double d = scale<100 ? 44 : scale>100 ? 56 : 50;
    return (KHLayout){w,h,fmin(d,fmin((w-8)/8.6,h/9)),arrows,shortcuts};
}
static inline bool kh_visible(KHLayout a, int key) {
    return (key>=KHFace || a.arrows) && (key<KHSlots || a.shortcuts);
}
static inline KHPoint kh_center(KHLayout a, int key) {
    double d=a.size;
    if (key<KHShoulders) {
        static const int dx[]={0,0,-1,1,0,1,-1,0}, dy[]={-1,1,0,0,1,0,0,-1};
        double cx=key<KHFace ? 1.8*d : a.width-1.8*d;
        return (KHPoint){cx+dx[key]*1.08*d,a.height+(dy[key]*1.08-2.95)*d};
    }
    int count=key<KHSlots ? 8 : 4;
    int index=key-(key<KHSlots ? KHShoulders : KHSlots);
    bool left=index<count/2;
    double offset=(.75+1.04*(left ? index : count-1-index))*d;
    return (KHPoint){left ? offset : a.width-offset,a.height-(key<KHSlots ? 5.2 : 6.27)*d};
}
static inline int kh_at(KHLayout a, double x, double y) {
    int hit=-1;
    double best=INFINITY, reach=fmax(22,.6*a.size);
    for (int i=0;i<KHKeys;i++) {
        if (!kh_visible(a,i)) continue;
        KHPoint c=kh_center(a,i);
        double dx=x-c.x,dy=y-c.y,d=dx*dx+dy*dy;
        if (fabs(dx)<=reach && fabs(dy)<=reach && d<best) { hit=i; best=d; }
    }
    return hit;
}
static inline KHPoint kh_home(KHLayout a, int side) {
    double inset=fmin(4.4*a.size,.43*a.width);
    return (KHPoint){side ? a.width-inset : inset,a.height-1.2*a.size};
}
// UIKit and the PS2 runtime both use positive Y for down. Keep a circular
// dead zone and let a floating stick follow when the thumb drifts.
static inline KHPoint kh_drag(KHPoint *origin, KHPoint p, double radius, bool fixed) {
    double dx=p.x-origin->x,dy=p.y-origin->y,len=hypot(dx,dy);
    if (len<=.16*radius || radius<=0) return (KHPoint){0,0};
    if (len>radius && !fixed) {
        origin->x=p.x-radius*dx/len;
        origin->y=p.y-radius*dy/len;
    }
    double gain=(fmin(1,len/radius)-.16)/(.84*len);
    return (KHPoint){dx*gain,dy*gain};
}
