// SPDX-License-Identifier: AGPL-3.0-only
/* RTOS only. The FD task submits or reclaims a job without waiting.
   The App task owns the calculation only for one small slice per view update.
   Neither task spins. A single atomic owner protects the existing activation buffers. */
#ifndef TENAF6_CLIENT_H
#define TENAF6_CLIENT_H
#include "step.h"

enum {
    T4_MODE=21,T5_TX,T5_RX,T5_USED,T5_STALE,T5_MISSED,T5_BAD,T5_TIMEOUT,
    T5_POST_PEAK,T5_POST_MS,T5_COMPUTE_MS,T5_COMPUTE_PEAK,T5_AGE_MS,T5_AGE_PEAK,
    T5_EYES,T5_BODY,T5_CONFIRM,T4_BACKEND,T5_SLICES,T4_AF_EYE,T4_AF_FACE,T4_AF_BODY,
    T5_CANCEL,T4_SIDE_LEFT,T4_SIDE_RIGHT,T5_SLOW,T5_SLICE_PEAK,T5_FALLBACK,T5_APP,
    T5_OVERSIZE,T5_WORK_DONE,T5_EXPIRED,T5_ABORT,T5_LATE_BIND,T5_RECOVERY
};
_Static_assert(T5_RECOVERY==55,"profile fields");
_Static_assert(T6_BAD_FACE==66,"SD06 profile fields");
#define T5_LOCAL_RTOS 2u
#define T5_SYNC_BACKUP 3u
#define T5_DEADLINE 180u
_Static_assert(T5_DEADLINE==T10_IN_FLIGHT,"pending lease");
#define T5_RETRY 2000u
static inline Ta5Job *t5_job(volatile u32 *h) {
    u32 base=h[GRKIT_HOST_SERVICES/4];
    return base?(Ta5Job *)TA5_JOB_ADDRESS(base):0;
}
static inline u32 t5_phase(Ta5Job *q) {
    return __atomic_load_n(&q->phase,__ATOMIC_ACQUIRE);
}
static inline void t5_done(Ta5Job *q,u32 value) {
    __atomic_store_n(&q->phase,value,__ATOMIC_RELEASE);
}
static inline int t5_claim(Ta5Job *q,u32 from,u32 to) {
    return __atomic_compare_exchange_n(&q->phase,&from,to,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
}
static void t5_reset(TenState *s) {
    s->similar=s->grace=s->scene_ok=0;
    t6_forget(&s->track);
    s->hist.face.w=0;s->hist.body_votes=0;s->hist.votes=0;s->hist.mirror=0;
    s->hist.eye_votes=0;s->hist.side=0;
    s->rate_start=0;s->rate=0;s->rate_frames=0;
}
static void t5_rate(TenState *s,u32 now) {
    if(!s->rate_start || now-s->rate_start>2000U) {
        s->rate_start=now;s->rate_frames=0;s->rate=0;
    } else {
        s->rate_frames++;
        if(now-s->rate_start>=950U) {
            u32 dt=now-s->rate_start;
            s->rate=tn_div(s->rate_frames*1000+(dt>>1),dt);
            s->rate_start=now;s->rate_frames=0;
        }
    }
}
static void t5_clear(TenState *s,u32 tick) {
    TenTarget none={{0,0,0,0},TN_NONE,0};
    t5_reset(s);
    if(!SHUTTER_HALF_PRESSED())tn_publish(s,&none,s->view_epoch,tick);
}
static void t5_recover(TenState *s,u32 now) {
    s->stat[T5_RECOVERY]++;
    s->retry_at=now;s->fallback=1;
    s->stat[T4_BACKEND]=0;s->failed=1;
    s->started=0;s->ignore=1;
    t5_clear(s,now);
}

/* Call only from the App-task live-view update, never from an AF read. */
static __attribute__((noinline)) void t5_step(volatile u32 *h,TenState *s) {
    if(!s->pending)return;
    Ta5Job *q=t5_job(h);
    if(!q || !t5_claim(q,TS_READY,TS_RUNNING))return;
    u32 now=tn_clock();
    ++s->stat[T5_APP];
    if(q->serial!=s->pending || q->epoch!=s->view_epoch || s->ignore ||
       SHUTTER_HALF_PRESSED() || tn_mode(h,s,now)<3u) {
        ++s->stat[T5_ABORT];
        t5_done(q,TS_CANCELLED);return;
    }
    if(now-q->when>T5_DEADLINE) {
        ++s->stat[T5_LATE_BIND];
        t5_done(q,TS_ERROR);return;
    }
    int result=ta5_slice(q,&s->scratch,TA5_MAC_LIMIT);
    u32 elapsed=tn_clock()-now;
    if(elapsed>s->stat[T5_SLICE_PEAK])s->stat[T5_SLICE_PEAK]=elapsed;
    if(elapsed>5u)s->stat[T5_OVERSIZE]++;
    if(result<0 || elapsed>15u || q->slices>128u) {
        t5_done(q,TS_ERROR);return;
    }
    if(SHUTTER_HALF_PRESSED() || s->ignore || q->epoch!=s->view_epoch) {
        ++s->stat[T5_ABORT];
        t5_done(q,TS_CANCELLED);return;
    }
    if(result)++s->stat[T5_WORK_DONE];
    t5_done(q,result?TS_DONE:TS_READY);
}

/* The native lock is already released. Copy at most the image, the last
   subject data and a verification crop. The source frame is never retained. */
static void t5_post(volatile u32 *h,TenState *s) {
    if(!s->good){s->stat[TN_INVALID]++;t5_clear(s,tn_clock());return;}
    Ta5Job *q=t5_job(h);
    if(!q || s->pending || !t5_claim(q,TS_FREE,TS_WRITING)){
        s->stat[T5_BAD]++;t5_recover(s,tn_clock());return;
    }
    u32 id=++s->serial;
    if(!id)id=++s->serial;
    ta5_prepare(q,&s->in,&s->hist,id,s->version,s->when,&s->track,s->local);
    u32 now=tn_clock(),ms=now-s->when;
    if(SHUTTER_HALF_PRESSED() || s->version!=s->view_epoch || tn_mode(h,s,now)<3u) {
        s->stat[T5_CANCEL]++;t5_done(q,TS_FREE);return;
    }
    s->similar=t10_same(s);
    s->sent_at=s->when;s->sent_epoch=s->version;
    s->timed_out=s->ignore=0;s->missed_seq=0;
    s->pending=id;
    s->stat[T5_TX]++;s->stat[T5_POST_MS]+=ms;
    if(ms>s->stat[T5_POST_PEAK])s->stat[T5_POST_PEAK]=ms;
    t5_done(q,TS_READY);
}

/* Single FD writer of the actual target. A stalled READY job is revocable.
   A RUNNING job returns the scratch space when the current slice finishes. */
static void t5_collect(volatile u32 *h,TenState *s,u32 now,u32 mode) {
    if(!s->pending)return;
    Ta5Job *q=t5_job(h);
    if(!q){s->pending=0;s->stat[T5_BAD]++;t5_recover(s,now);return;}
    u32 phase=t5_phase(q),age=now-s->sent_at;
    u32 discard=s->ignore || mode<3 || s->sent_epoch!=s->view_epoch;
    if(phase==TS_READY && (discard || age>T5_DEADLINE)) {
        if(!t5_claim(q,TS_READY,TS_CANCELLED))return;
        phase=TS_CANCELLED;
    }
    if(phase==TS_READY || phase==TS_RUNNING || phase==TS_WRITING) {
        if(age>T5_DEADLINE && !s->timed_out) {
            s->timed_out=1;s->ignore=1;s->stat[T5_TIMEOUT]++;
            t5_recover(s,now);
        }
        return;
    }
    u32 id=s->pending;
    s->pending=0;
    if(phase==TS_DONE)s->stat[T5_RX]++;
    if(!discard && (age>T5_DEADLINE || phase==TS_ERROR)) {
        s->stat[T5_STALE]++;s->stat[T5_TIMEOUT]++;
        t5_done(q,TS_FREE);t5_recover(s,now);return;
    }
    if(discard || phase==TS_CANCELLED || SHUTTER_HALF_PRESSED()) {
        s->stat[T5_CANCEL]++;
        t5_done(q,TS_FREE);t5_reset(s);return;
    }
    if(phase!=TS_DONE || q->serial!=id || q->epoch!=s->sent_epoch || q->when!=s->sent_at ||
       q->mode!=TM_END || q->in.turn!=s->turn || q->result.kind>TN_BODY || q->result.side>2 ||
       (q->result.kind && !tn_valid(q->result.box)) ||
       (q->result.kind==TN_EYE)!=(q->result.side!=0)) {
        s->stat[T5_BAD]++;
        t5_done(q,TS_FREE);t5_recover(s,now);return;
    }
    TenTarget t=q->result;
    u32 source=s->track.origin,origin=q->track.origin,local=q->local;
    u32 scan=(q->ran&18u)==2;
    // Only an on-time, valid job with a matching scene can bridge one
    // missing result. On a local miss allow one more fresh crop at the
    // old location. Keep the real timestamps and never mask a new target.
    u32 bridge=!t.kind && s->similar && s->similar==s->seq && !s->grace &&
               s->kind && now-s->at<=T10_HOLD && s->epoch==s->sent_epoch;
    // A rejected proposal never becomes a confirmed crop. Bridge the
    // displayed torso only, then sample the full view on the next tick.
    u32 rejected=local && source==T6_PROPOSAL && !origin && s->kind==TN_BODY;
    if(!bridge || origin==T6_PROPOSAL || rejected) {
        s->track=q->track;
        ta5_copy(&s->hist,&q->history,22);
    }
    s->stat[T5_SLICES]+=q->slices;
    s->stat[T5_COMPUTE_MS]+=q->active_ms;
    if(q->active_ms>s->stat[T5_COMPUTE_PEAK])s->stat[T5_COMPUTE_PEAK]=q->active_ms;
    s->stat[T5_EYES]+=q->ran&1u;s->stat[T5_BODY]+=(q->ran>>1)&1u;s->stat[T5_CONFIRM]+=(q->ran>>2)&1u;
    t5_done(q,TS_FREE);
    if(s->sent_epoch!=s->view_epoch || SHUTTER_HALF_PRESSED() || tn_mode(h,s,now)<3u){
        s->stat[T5_CANCEL]++;t5_reset(s);return;
    }
    s->stat[T4_BACKEND]=T5_LOCAL_RTOS;s->failed=0;
    if(origin==T6_NATIVE)++s->stat[T6_STOCK_FACE];
    if(origin==T6_PROPOSAL)++s->stat[T6_HINT];
    if(local){
        ++s->stat[T6_LOCAL];
        if(origin!=T6_TRACKED)++s->stat[T6_REJECT];
        else {
            ++s->stat[source==T6_PROPOSAL?T6_NEW:
                      source==T6_NATIVE?T6_FROM_NATIVE:T6_CONTINUED];
            if(t.kind==TN_EYE)++s->stat[T6_EYE];
        }
    } else if(scan)++s->stat[T6_SEARCH];
    s->stat[T5_USED]++;s->stat[T5_AGE_MS]+=age;
    if(age>s->stat[T5_AGE_PEAK])s->stat[T5_AGE_PEAK]=age;
    if(age>=90u)s->stat[T5_SLOW]++;
    s->stat[TN_SAMPLE]++;s->stat[TN_SUM_MS]+=age;
    if(age>s->stat[TN_PEAK_MS])s->stat[TN_PEAK_MS]=age;
    s->stat[t.kind?TN_COUNT_EYE+t.kind-1:TN_COUNT_NONE]++;
    if(bridge) {
        s->grace=s->seq;
        s->similar=0;
        t9_result(s,TN_NONE,s->sent_at);
    } else {
        t10_remember(s,t.kind);
        tn_publish(s,&t,s->sent_epoch,s->sent_at);
    }
    t5_rate(s,now);
}
#endif
