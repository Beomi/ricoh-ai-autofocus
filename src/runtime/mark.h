// SPDX-License-Identifier: AGPL-3.0-only
// The native focus frame may be drawn over the ordinary module layer.
// Repaint only the small registration marks from this same live draw.
#ifndef TENAF7_MARK_H
#define TENAF7_MARK_H
static void t7_marks(const Surface *sf,TenState *s,const TenTarget *t,u32 corners) {
    u32 f=s->press.flags;
    u32 bad=f&(T7_CLOSED|T7_DIFFERENT|T7_UNCERTAIN|T7_LIMIT);
    if((s->press.path&T8_SKIPPED) && !(f&T7_MATCH))bad=1u;
    u32 mark=!t?0xff969696U:bad?0xff5555ffU:(f&T7_MATCH)?0xff42ff82U:
                   (f&T7_METER)?0xff30d0ffU:0xffffffffU;
    tn_fill(sf,48,65,6,10,mark);
    if(!t)return;
    TenRect box=t->box;
    tn_i cx=tn_x(box),cy=tn_y(box);
    tn_fill(sf,cx-4,cy-1,9,3,0xb0000000U);
    tn_fill(sf,cx-1,cy-4,3,9,0xb0000000U);
    tn_fill(sf,cx-3,cy,7,1,mark);
    tn_fill(sf,cx,cy-3,1,7,mark);
    if(!corners)return;
    u32 color=t->kind==TN_EYE?0xffffeb2cU:t->kind==TN_FACE?0xff30dbffU:0xffff82e6U;
    for(u32 j=0;j<2;++j)for(u32 i=0;i<2;++i) {
        tn_fill(sf,box.x+(i?box.w-7:0),box.y+(j?box.h-2:0),7,2,color);
        tn_fill(sf,box.x+(i?box.w-2:0),box.y+(j?box.h-7:0),2,7,color);
    }
}
static void t7_after(volatile u32 *h,const Surface *sf) {
    TenState *s=tn_state(h);
    u32 id=s->press.paint;
    s->press.paint=0;
    if(!id || id!=s->press.id || !SHUTTER_HALF_PRESSED())return;
    u32 now=tn_clock();
    if(tn_mode(h,s,now)!=4u)return;
    TenTarget target;
    if(t7_snapshot(s,now,&target) && id==s->press.id)t7_marks(sf,s,&target,1);
}
#endif
