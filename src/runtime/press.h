// SPDX-License-Identifier: AGPL-3.0-only
// TENAF SD07, GR IV 1.21. No IO in the AF service. The AF object, display
// buffer and physical switch are never retained. Only values are recorded.
#ifndef TENAF7_PRESS_H
#define TENAF7_PRESS_H

static inline int t7_begin(T7Press *p) {
    u32 empty=0;
    return __atomic_compare_exchange_n(&p->busy,&empty,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
}
static inline void t7_end(T7Press *p) {
    __atomic_store_n(&p->busy,0,__ATOMIC_RELEASE);
}

// A reader of the sequential TTL log accepts a slot only if both stamps
// match. A separate increment for every edit prevents mixing two milestones.
static void t7_commit(TenState *s,u32 id) {
    T7Press *p=&s->press;
    volatile u32 *slot=s->stat+T7_RING+((id-1u)&(T7_ROWS-1u))*T7_WORDS;
    u32 version=p->version+1u;
    if(!version)version=1;
    slot[0]=0;slot[6]=0;
    TN_FENCE();
    slot[1]=id;
    slot[2]=p->flags | (p->kind<<16) | (p->side<<18) | ((p->fm&15u)<<20) | ((p->route&255u)<<24);
    slot[3]=p->age | (p->wait<<16);
    slot[4]=p->delta;slot[5]=p->path;
    TN_FENCE();
    slot[6]=version;TN_FENCE();slot[0]=version;
    p->version=version;
    TN_FENCE();s->stat[T7_REVISION]=version;
}
static inline u32 t7_sat(u32 v) {return v>65534u?65534u:v;}

static void t7_note(TenState *s,u32 id,u32 flags,u32 route,u32 delta) {
    T7Press *p=&s->press;
    if(!id || id!=p->id || p->epoch!=s->view_epoch || !t7_begin(p))return;
    if(id==p->id && p->epoch==s->view_epoch) {
        u32 old=p->flags,changed=flags&~old;
        if(changed&T7_METER){s->stat[T7_READS]++;p->wait=t7_sat(tn_clock()-p->start);}
        if(changed&T7_MATCH)s->stat[T7_OK]++;
        if(changed&T7_DIFFERENT)s->stat[T7_OFF]++;
        if(changed&T7_CLOSED)s->stat[T7_BLOCKED]++;
        if(route!=255u && p->route!=route){changed=1;p->route=route;}
        // Retain the largest observed centre errors, in LCD pixels.
        if(delta!=0xffffffffU) {
            u32 d=p->delta==0xffffffffU ? 0 : p->delta;
            u32 x=(delta&65535u)>(d&65535u) ? delta&65535u:d&65535u;
            u32 y=(delta>>16)>(d>>16) ? delta>>16:d>>16;
            if(p->delta!=(x|(y<<16))) {p->delta=x|(y<<16);changed=1;}
        }
        if(changed){p->flags=old|flags;t7_commit(s,id);}
    }
    t7_end(p);
}

// Route bits identify the five original readers, never a raw return address.
// Additional detail covers the native permission comparison. Its value is
// observed on the normal call, never fetched again or modified by TENAF.
static void t7_path(TenState *s,u32 id,u32 bits) {
    T7Press *p=&s->press;
    if(!id || id!=p->id || p->epoch!=s->view_epoch || !t7_begin(p))return;
    if(id==p->id && p->epoch==s->view_epoch) {
        u32 v=p->path;
        if(bits&512u)v&=~0xff0000u;
        if(bits&2048u)v&=~0xff000000u;
        if(bits&64u)v&=~256u;
        v|=bits;
        if(v!=p->path){p->path=v;t7_commit(s,id);}
    }
    t7_end(p);
}
static inline u32 t7_caller(u32 caller) {
    if(caller==TN_DECISION_CALLER)return 1;
    if(caller==TN_METER_CALLER)return 2;
    if(caller==TN_AUX_1)return 4;
    if(caller==TN_AUX_2)return 8;
    if(caller==TN_AUX_3)return 16;
    return 32;
}
static void t7_clear(TenState *s,u32 reason) {
    T7Press *p=&s->press;
    if(!p->id || !t7_begin(p))return;
    if(p->id && (reason!=T7_UP || !SHUTTER_HALF_PRESSED())) {
        u32 id=p->id;
        p->id=0;TN_FENCE();
        p->flags|=reason;
        s->held=0;s->applied=0;
        t7_commit(s,id);
    }
    t7_end(p);
}

// Observe S1 on the display, detector and AF callbacks. One decision per
// physical press. A late getter must not cause a valid painted target to
// age out after that decision. Never acquire an already stale rectangle.
static void t7_sample(volatile u32 *h,TenState *s,u32 now) {
    T7Press *p=&s->press;
    if(!SHUTTER_HALF_PRESSED()){t7_clear(s,T7_UP);return;}
    if(s->mode!=4u)return;
    if(p->id) {
        if(now-p->start>4000u && !(p->flags&T7_LIMIT))
            t7_note(s,p->id,T7_LIMIT,255u,0xffffffffu);
        return;
    }
    if(tn_mode(h,s,now)!=4u || !t7_begin(p))return;
    if(!p->id && SHUTTER_HALF_PRESSED() && s->mode==4u) {
        u32 id=s->stat[T7_PRESSES]+1u;
        if(!id)id=1u;
        s->stat[T7_PRESSES]=id;
        s->held=s->applied=0;
        // ta4_shown fills all six outputs on success. On failure read none.
        TenTarget t;
        u32 epoch=s->view_epoch;
        u32 seq=ta4_shown(s,now,&t);
        u32 age=s->on_screen[1] ? t7_sat(now-s->on_screen[2]) : 65535u;
        p->start=now;p->epoch=epoch;p->age=age;p->wait=65535u;
        p->path=p->last_plan && p->last_epoch==epoch && now-p->last_plan<=250u ? 1024u:0u;
        p->delta=0xffffffffu;p->route=255u;p->seq=0;p->kind=p->side=0;
        if(epoch!=s->view_epoch || !s->stat[T4_BACKEND] || s->failed) p->flags=T7_UNAVAILABLE;
        else if(!seq) p->flags=age!=65535u && age>t10_ttl(s,s->on_screen[1],now) ? T7_EXPIRED:T7_ABSENT;
        else {
            p->x=t.box.x;p->y=t.box.y;p->w=t.box.w;p->h=t.box.h;
            p->kind=t.kind;p->side=t.side;p->seq=seq;p->flags=T7_GRABBED;
            s->held_at=now;s->held=seq;s->stat[T7_TARGETS]++;
        }
        t7_commit(s,id);
        TN_FENCE();p->id=id;
    }
    t7_end(p);
}

static u32 t7_snapshot(TenState *s,u32 now,TenTarget *t) {
    T7Press *p=&s->press;
    u32 id=p->id;
    if(!id)return 0;
    TN_FENCE();
    u32 seq=p->seq;
    t->kind=p->kind;t->side=p->side;
    t->box=(TenRect){(tn_i)p->x,(tn_i)p->y,(tn_i)p->w,(tn_i)p->h};
    u32 good=seq && p->epoch==s->view_epoch && !s->failed && s->mode==4u &&
             now-p->start<=4000u && (p->flags&T7_GRABBED) && !(p->flags&T7_LIMIT) &&
             t->kind>=TN_EYE && t->kind<=TN_BODY && tn_valid(t->box);
    TN_FENCE();
    return id==p->id && good && SHUTTER_HALF_PRESSED() ? seq:0;
}

#include "route.h"
// Observe the original gate and the adjusted metering window.
TN_ARM u32 tenaf_gate(u32 owner) {
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    u32 id=s->press.id;
    u32 ret=((u32 (*)(u32))HOOK_TENAF_GATE_TARGET)(owner);
    if(id)t8_seen(s,id,ret);
    if(id && s->stat[0] && s->mode==4u && SHUTTER_HALF_PRESSED())
        t7_path(s,id,512u|((ret&255u)<<16));
    return ret;
}
TN_ARM u32 tenaf_plan(u32 af) {
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    if(s->stat[0] && s->mode==4u)t7_sample(h,s,tn_clock());
    u32 id=s->press.id;
    if(s->stat[0] && s->mode==4u) {
        if(id && SHUTTER_HALF_PRESSED() && tn_ram(af,0x11276u))
            t7_path(s,id,64u|(BYTE(af,0x11275)?256u:0u));
        else if(!SHUTTER_HALF_PRESSED()) {
            s->press.last_epoch=s->view_epoch;
            s->press.last_plan=tn_clock();
        }
    }
    u32 scoped=t8_open(h,s,id,af);
    u32 ret=((u32 (*)(u32))HOOK_TENAF_PLAN_TARGET)(af);
    if(scoped)t8_close(s,WORD(af,0x650c));
    if(id && id==s->press.id && SHUTTER_HALF_PRESSED() && tn_ram(af,0x6510u)) {
        u32 route=WORD(af,0x650c);
        u32 checked=(s->press.flags&T7_GRABBED) && !(s->press.flags&T7_LIMIT);
        if(!scoped && (s->press.flags&T7_GRABBED))t7_path(s,id,T8_SKIPPED);
        t7_note(s,id,checked?(route==9u?T7_ALLOWED:T7_CLOSED):0u,route&255u,0xffffffffu);
    }
    return ret;
}
static inline u32 t7_diff(u32 a,u32 b){return a>b?a-b:b-a;}
static void t7_compare(TenState *s,u32 id,u32 af) {
    TenTarget t;
    if(!id || id!=s->press.id ||
       !t7_snapshot(s,tn_clock(),&t) || !tn_ram(af,0x6510u))return;
    t7_path(s,id,128u);
    u32 route=WORD(af,0x650c);
    u32 fw=WORD(af,0x630c),fh=WORD(af,0x6310);
    u32 w=WORD(af,0x6364),a=WORD(af,0x6368);
    u32 x=WORD(af,0x636c),y=WORD(af,0x6370);
    if(fw<320u || fw>16384u || fh<212u || fh>16384u || !w || !a ||
       x>fw || y>fh || w>fw+2u-x || a>fh+2u-y) {
        t7_note(s,id,T7_WINDOW|T7_UNCERTAIN,route&255u,0xffffffffu);return;
    }
    u32 dx=t7_diff((2*x+w)*720U,(2*(u32)t.box.x+(u32)t.box.w)*fw);
    u32 dy=t7_diff((2*y+a)*480U,(2*(u32)t.box.y+(u32)t.box.h)*fh);
    u32 original=WORD(af,0x6314)==((u32)t.box.x<<12) && WORD(af,0x6318)==((u32)t.box.y<<12) &&
                 WORD(af,0x631c)==((u32)t.box.w<<12) && WORD(af,0x6320)==((u32)t.box.h<<12);
    u32 same=route==9u && original && dx<=4u*fw && dy<=4u*fh;
    u32 delta=tn_div(dx+fw,2*fw)|(tn_div(dy+fh,2*fh)<<16);
    u32 verdict=(s->press.flags&T7_METER) ? (same?T7_MATCH:T7_DIFFERENT) : T7_UNCERTAIN;
    t7_note(s,id,T7_WINDOW|verdict,route&255u,delta);
}
TN_ARM u32 tenaf_window(u32 af) {
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    u32 id=s->press.id;
    u32 ret=((u32 (*)(u32))HOOK_TENAF_WINDOW_TARGET)(af);
    if(id && s->stat[0] && s->mode==4u)t7_compare(s,id,af);
    return ret;
}

#endif
