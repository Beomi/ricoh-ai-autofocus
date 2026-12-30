// SPDX-License-Identifier: AGPL-3.0-only
// Q8 on the upright input. This is a request to inspect a fresh crop,
// never by itself a live-view target or a metering suggestion.
#ifndef TENAF6_SEARCH_H
#define TENAF6_SEARCH_H
#include "policy.h"

enum {
    T6_STOCK_FACE=56,T6_SEARCH,T6_HINT,T6_LOCAL,T6_NEW,T6_CONTINUED,T6_REJECT,
    T6_EYE,T6_FROM_NATIVE,T6_MISSING_Y,T6_BAD_FACE
};
enum { T6_NONE, T6_PROPOSAL, T6_NATIVE, T6_TRACKED };
typedef struct {
    TenRect box;
    u32 origin,at;
    tn_i score;
} T6Track;
#ifndef T6_FIRST_CROP
#define T6_FIRST_CROP 130
#define T6_TRACK_CROP 110
#endif

static inline void t6_forget(T6Track *p) {
    p->origin=T6_NONE;
    p->box.w=0;
    p->score=0;
}
static inline tn_i t6_edge(TenRect f) {return tn_max(f.w,f.h);}
static inline u32 t6_usable(TenRect f,u32 turn) {
    return f.w>=12*256 && f.h>=12*256 && f.w<=t10_w(turn)*256 && f.h<=t10_h(turn)*256 &&
        f.x>=0 && f.y>=0 && f.x<=t10_w(turn)*256-f.w && f.y<=t10_h(turn)*256-f.h;
}

// The FD task owns the source at this point. Search binds a crop only
// while the candidate is recent. Clear stale stock eye fields unconditionally.
static u32 t6_input(T6Track *p,TenInput *in,u32 when) {
    if(in->face.w || !p->origin || when-p->at>TN_MAX_AGE || !t6_usable(p->box,in->turn))return 0;
    TenRect r=p->box;
    tn_i edge=t6_edge(r);
    // tn_copy expands by 1.23x. A confirmed track has a narrower crop for the eyes.
    tn_i proxy=edge*(edge<44*256 ? 124 : p->origin==T6_TRACKED ? T6_TRACK_CROP:T6_FIRST_CROP)/100;
    in->face=(TenRect){tn_x(r)-proxy/2,tn_y(r)-proxy/2,proxy,proxy};
    in->eye[0]=in->eye[1]=(TenRect){0,0,0,0};
    in->track=0x60000001u;
    return 1;
}

static inline TenRect t6_clip(tn_i cx,tn_i cy,tn_i w,tn_i h,u32 turn) {
    tn_i l=tn_max(cx-w/2,0),t=tn_max(cy-h/2,0);
    tn_i r=tn_min(cx+(w+1)/2,t10_w(turn)*256),b=tn_min(cy+(h+1)/2,t10_h(turn)*256);
    return (TenRect){l,t,tn_max(0,r-l),tn_max(0,b-t)};
}

#endif
