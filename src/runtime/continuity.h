// SPDX-License-Identifier: AGPL-3.0-only
// Posture is sampled from the same electronic level used by GRKit processing.h.
// This is the live level object. Never use a previous JPEG, shot ring or EXIF.
// The App task changes the view epoch on a turn. Never mutate the level.
#ifndef TENAF10_CONTINUITY_H
#define TENAF10_CONTINUITY_H
static inline u32 t10_turn(u32 keep) {
    u32 level=WORD(FW_LEVEL,4);
    if(!tn_ram(level,LEVEL_POSTURE+4u))return keep;
    u32 p=WORD(level,LEVEL_POSTURE);
    return p==1u?0u:p==2u?2u:p==3u?1u:p==4u?3u:keep;
}
// Bound from the real exposure sample. No refresh on a miss or a paint.
// The normal limit still applies when the detector is silent or unhealthy.
enum { T10_HOLD=320u, T10_IN_FLIGHT=180u, T10_COLS=16u, T10_ROWS=10u };
_Static_assert(T10_HOLD==TN_MAX_AGE+TN_MS && T10_HOLD<360u,"live view lease");
_Static_assert(sizeof(((TenState *)0)->scene)==T10_COLS*T10_ROWS &&
               sizeof(((TenState *)0)->last_scene)==T10_COLS*T10_ROWS,"scene buffers");
static inline u32 t10_ttl(TenState *s,u32 seq,u32 now) {
    if(!seq)return TN_MAX_AGE;
    if(seq==s->grace)return T10_HOLD;
    // Never keep a stale frame alive just because a job was posted. It may
    // still be queued when the FD task has stopped calling t5_collect.
    if(seq==s->similar && s->pending && now-s->sent_at<=T10_IN_FLIGHT)return T10_HOLD;
    return TN_MAX_AGE;
}
// Four samples per cell, before the FD unlock. Retain no sensor address.
// This coarse change detector only vetoes reuse. It can never generate a box.
static __attribute__((noinline)) void t10_sample_scene(TenState *s,const volatile u8 *p) {
    for(u32 j=0;j<T10_ROWS;++j) {
        u32 y=(j*TN_H+TN_H/2)/T10_ROWS;
        const volatile u8 *a=p+(y-5)*TN_W,*b=p+(y+5)*TN_W;
        for(u32 i=0;i<T10_COLS;++i) {
            u32 x=i*20+10;
            s->scene[j*T10_COLS+i]=(u8)t10_avg(a,b,x-5,x+5);
        }
    }
}
// FD writer only. Reject a cut, a large local change, or an invalid crop.
// Check the neighborhood of the last LCD box as well as the full field.
static __attribute__((noinline)) u32 t10_same(TenState *s) {
    u32 seq=s->seq;
    if(!seq || (seq&1u) || !s->kind || !s->scene_ok || !s->in.plane ||
       s->epoch!=s->version || s->version!=s->view_epoch || s->failed ||
       s->when-s->at>TN_MAX_AGE)return 0;
    tn_i x=s->x+s->w/2,y=s->y+s->h/2;
    tn_i w=tn_max(55,s->w/2),h=tn_max(55,s->h/2);
    u32 sum=0,near=0,n=0;
    for(u32 j=0;j<T10_ROWS;++j)for(u32 i=0;i<T10_COLS;++i){
        u32 k=j*T10_COLS+i;
        u32 d=tn_abs((tn_i)s->scene[k]-s->last_scene[k]);
        sum+=d;
        if(tn_abs((tn_i)i*45+22-x)<=w && tn_abs((tn_i)j*48+24-y)<=h){
            near+=d;++n;
        }
    }
    return n && sum<=T10_COLS*T10_ROWS*26u && near<=n*36u ? seq:0;
}
static inline void t10_remember(TenState *s,u32 kind) {
    s->scene_ok=kind && s->in.plane;
    if(s->scene_ok)for(u32 i=0;i<T10_COLS*T10_ROWS;++i)s->last_scene[i]=s->scene[i];
}
#endif
