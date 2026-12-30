// SPDX-License-Identifier: AGPL-3.0-only
// GR IV 1.21. Scope one selection to the live AF measurement call.
// Keep the original setting, AF object, detector and lens under camera control.
#ifndef TENAF8_ROUTE_H
#define TENAF8_ROUTE_H

enum { T8_PLAN=2048u,T8_SELECTED=4096u,T8_DECIDED=8192u,T8_SKIPPED=16384u,T8_METERED=32768u };
enum { T8_IDLE, T8_ARMED, T8_SELECTING, T8_SEEN, T8_COPIED, T8_FINISHED };
static inline __attribute__((always_inline)) u32 t8_stack(void) {
    u32 sp;
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    return sp;
}
static inline u32 t8_nested(T8Plan *r) {
    // Only a nested call in this stack. Never dereference or log the marker.
    u32 sp=t8_stack();
    return r->active && r->anchor>=sp && r->anchor-sp<=1536u;
}
static u32 t8_valid(volatile u32 *h,TenState *s,u32 id,u32 seq) {
    TenTarget t;
    u32 now=tn_clock();
    return id && seq && s->press.fm==0u && id==s->press.id &&
        tn_mode(h,s,now)==4u && s->stat[T4_BACKEND] &&
        t7_snapshot(s,now,&t)==seq && id==s->press.id;
}
static inline u32 t8_open(volatile u32 *h,TenState *s,u32 id,u32 af) {
    T8Plan *r=&s->plan;
    u32 seq=s->press.seq,empty=0;
    // Invalidate an unused handoff at the very next plan, even on release.
    if(!r->active)__atomic_store_n(&r->meter,0,__ATOMIC_RELEASE);
    if(!id || !tn_ram(af,0x11276u) || BYTE(af,0x11275) ||
       !t8_valid(h,s,id,seq))return 0;
    if(!__atomic_compare_exchange_n(&r->active,&empty,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))
        return 0;
    r->meter=0;r->anchor=t8_stack();r->id=id;r->seq=seq;
    r->gate=0xffffffffu;r->stage=T8_ARMED;
    return 1;
}
static inline void t8_close(TenState *s,u32 route) {
    T8Plan *r=&s->plan;
    u32 accepted=route==9u && r->stage==T8_FINISHED;
    r->stage=T8_IDLE;r->at=tn_clock();
    if(!accepted)r->anchor=0;
    __atomic_store_n(&r->meter,accepted?r->id:0,__ATOMIC_RELEASE);
    __atomic_store_n(&r->active,0,__ATOMIC_RELEASE);
}
static inline void t8_seen(TenState *s,u32 id,u32 value) {
    T8Plan *r=&s->plan;
    if(r->stage==T8_SELECTING && id==r->id && t8_nested(r)){
        r->gate=value;r->stage=T8_SEEN;
    }
}
// Both callers are in the same native stack frame. The handoff contains
// only value data. It cannot be consumed by a later read, another stack, or
// after a new plan. In particular, a release during these adjacent calls must
// not cause a selected non-empty rectangle to turn into a zero-sized one.
static inline u32 t8_take(TenState *s,u32 *id,u32 *seq,TenTarget *target) {
    T8Plan *r=&s->plan;
    u32 token=__atomic_load_n(&r->meter,__ATOMIC_ACQUIRE);
    if(!token || r->active)return 0;
    u32 sp=t8_stack(),anchor=r->anchor;
    if(!anchor || (anchor>sp?anchor-sp:sp-anchor)>768u || tn_clock()-r->at>32u)return 0;
    *target=r->target;*seq=r->seq;*id=token;
    if(!tn_valid(target->box) || target->kind<TN_EYE || target->kind>TN_BODY ||
       token!=r->id || !*seq || r->active)return 0;
    if(!__atomic_compare_exchange_n(&r->meter,&token,0,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return 0;
    r->anchor=0;
    return 1;
}

// Original selector first. The GR IV code classifies the 5 x 5 automatic
// grid as 0. A selected rectangle is route 9. The native routine stores the
// resulting route itself and issues its normal second, metering-specific read.
// No exposure or frame properties are set and the native gate always returns
// its original value. No substitution for Zone, Select, Snap or other modes.
TN_ARM u32 tenaf_select(u32 owner,u32 flag) {
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    T8Plan *r=&s->plan;
    u32 id=s->press.id;
    u32 scoped=id && !flag && s->stat[0] && s->mode==4u && id==r->id &&
        r->stage==T8_ARMED && t8_nested(r);
    if(scoped)r->stage=T8_SELECTING;
    u32 stock=((u32 (*)(u32,u32))HOOK_TENAF_SELECT_TARGET)(owner,flag);
    if(!scoped || r->id!=id || !t8_nested(r))return stock;
    u32 copied=r->stage==T8_COPIED;
    u32 complete=copied && t8_valid(h,s,id,r->seq);
    u32 choose=complete && stock==0u && r->gate==0u;
    u32 report=T8_PLAN | ((stock&255u)<<24);
    if(complete)report|=T8_DECIDED;
    if(choose)report|=T8_SELECTED;
    else if(!complete || stock!=9u)report|=T8_SKIPPED;
    r->stage=copied && (stock==9u || choose) ? T8_FINISHED:T8_IDLE;
    t7_path(s,id,report);
    return choose?9u:stock;
}
#endif
