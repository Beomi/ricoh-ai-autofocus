// SPDX-License-Identifier: AGPL-3.0-only
// Bounded cooperative CNN evaluation. The caller owns the job for one slice.
// There is no WAIT state, no Linux process, and no address from a sensor frame.
#ifndef TENAF6_STEP_H
#define TENAF6_STEP_H
#include "search.h"
enum { TS_FREE, TS_WRITING, TS_READY, TS_RUNNING, TS_DONE, TS_CANCELLED, TS_ERROR };
enum { TM_INIT, TM_EYES, TM_BODY, TM_CONFIRM, TM_LOCAL, TM_END };
#ifndef T6_TORSO
#define T6_TORSO 1
#endif
typedef struct {
    const u32 *w;
    const tn_i *b;
    u32 width,height,ci,co,k,stride,limit,src_b,cells,mac,chunk;
} Ta5Layer;
typedef struct {
    volatile u32 phase;
    u32 serial,epoch,when,started,mode,layer,cell,ran,need_verify;
    u32 slices,active_ms,max_ms,finish_at,ops;
    tn_i evidence;
    TenInput in;
    TenHistory history;
    TenTarget result;
    u32 previous[22],saved[280];
    T6Track track;
    u32 local;
    tn_i local_score,quality;
    u32 fresh; // Candidate from a full-view search, never set for a stock face.
    /* Activation storage stays in the existing TENAF header. */
} Ta5Job;
_Static_assert(__builtin_offsetof(TenHistory,context)==22u*4u,"expected SD03 policy layout");
_Static_assert(sizeof(Ta5Job)<=6400,"RTOS job allocation");
_Static_assert(sizeof(TenInput)==18*4 && sizeof(TenTarget)==6*4,"value layouts");
typedef u32 Ta5Word __attribute__((may_alias));
static inline void ta5_copy(void *d,const void *s,u32 n) {
    Ta5Word *dst=(Ta5Word *)d;
    const Ta5Word *src=(const Ta5Word *)s;
    for(u32 i=0;i<n;++i)dst[i]=src[i];
}
#include "layers.h"
#include "decide.h"

static void ta5_prepare(Ta5Job *q,const TenInput *in,const TenHistory *hist,
                        u32 id,u32 epoch,u32 when,const T6Track *track,u32 local) {
    q->track=*track;
    q->local=local;
    q->fresh=local && track->origin==T6_PROPOSAL;
    q->local_score=q->quality=-32768;
    q->serial=id; q->epoch=epoch; q->when=when;
    q->mode=TM_INIT; q->layer=q->cell=q->ran=q->need_verify=0;
    q->started=q->slices=q->active_ms=q->max_ms=q->finish_at=q->ops=0;
    q->evidence=0;
    ta5_copy(&q->in,in,sizeof(TenInput)/4);
    ta5_copy(q->previous,hist,22);
    ta5_copy(&q->history,hist,22);
    if(in->plane && !in->face.w && hist->body_votes)
        ta5_copy(q->history.context,hist->context,320);
}

static void ta5_start(Ta5Job *q,TenWork *s) {
    if(!q->local) {
        if(q->in.face.w)q->track=(T6Track){q->in.face,T6_NATIVE,q->when,0};
        else t6_forget(&q->track);
    } else if(!q->in.plane || !q->track.origin || !t6_usable(q->track.box,q->in.turn) ||
              q->when-q->track.at>TN_MAX_AGE || q->in.side<24*256 || q->in.side>512*256) {
        t6_forget(&q->track);
        q->in.face=(TenRect){0,0,0,0};q->in.plane=0;
    }
    if(!q->in.plane) {
        ta5_decide(q,s,&q->history,&q->in,q->when,&q->result);
        q->mode=TM_END;return;
    }
    if(q->local) {
        tn_normalize(s->a,2304);
        q->mode=TM_LOCAL;q->ran=8;
    } else if(q->in.face.w) {
        tn_normalize(s->a,2304);q->mode=TM_EYES;q->ran=1;
    } else {
        if((q->history.mirror&1u) && q->when-q->history.last<=TN_MAX_AGE) {
            t10_mirror((u8 *)s->b,q->in.turn);
        }
        tn_normalize(s->b,4480);q->mode=TM_BODY;q->ran=2;
        // Recheck prior torso proposals with SD05 on alternate observations.
        if(T6_TORSO && q->history.body_votes && (q->history.mirror&1u) &&
           q->when-q->history.last<=TN_MAX_AGE)q->ran|=16;
    }
}

/* Decide after the last cell. An optional confirmation pass reuses the
   activation buffers. Restore the exact pre-frame history before deciding
   a second time: never flip orientation or count a vote twice. */
static void ta5_finish(Ta5Job *q,TenWork *s) {
    if(q->mode==TM_BODY) {
        if(q->ran&16u)ta5_copy(q->saved,s->b,280);
        else t6_search(q,s->b);
    }
    if(q->mode==TM_LOCAL) {
        if(!t6_verify(q,s->b)) {
            q->in.face=(TenRect){0,0,0,0};
            q->in.plane=0;
        } else if(q->in.face.w>=28*256) {
            q->mode=TM_EYES;q->layer=q->cell=0;q->ran|=1;
            return;
        } else q->in.plane=0;
    }
    if(q->mode==TM_CONFIRM){
        tn_i sum=0;
        for(u32 i=0;i<20;++i)sum+=tn_logit(s->b,i*4);
        q->evidence=sum/20;
    }
    q->need_verify=0;
    ta5_decide(q,s,&q->history,&q->in,q->when,&q->result);
    if(q->need_verify && q->mode==TM_BODY) {
        ta5_copy(&q->history,q->previous,22);
        ta5_copy(s->a,q->history.context,320);
        tn_normalize(s->a,1280);
        q->mode=TM_CONFIRM;q->layer=q->cell=0;q->ran|=4;
    } else {
        if(q->track.origin==T6_PROPOSAL && q->history.body_votes==1 &&
           q->history.body_score>=0 && q->track.score<64 && q->track.box.w<32*256)
            t6_forget(&q->track);
        q->mode=TM_END;
    }
}

#define TA5_MAC_LIMIT 196608u
#define TA5_WALL_LIMIT 3u
#ifndef TA5_TICKS
#define TA5_TICKS() tn_clock()
#endif
/* At most one bounded quantum per live-view update. Check the time between
   groups of at most 16,384 MACs. Never spin waiting for the next millisecond. */
static __attribute__((noinline)) int ta5_slice(Ta5Job *q,TenWork *s,u32 budget) {
    const u32 start=TA5_TICKS();
    if(!q->slices)q->started=start;
    q->slices++;
    if(q->mode==TM_INIT)ta5_start(q,s);
    u32 work=0;
    while(q->mode!=TM_END && work<budget && TA5_TICKS()-start<TA5_WALL_LIMIT) {
        if(q->mode<TM_EYES || q->mode>TM_LOCAL)return -1;
        u32 layers=q->mode==TM_CONFIRM || q->mode==TM_LOCAL ? 7u:8u;
        if(q->layer>=layers)return -1;
        const Ta5Layer *l=(q->mode==TM_EYES ? ta5_eye_layers :
           q->mode==TM_BODY ? ((q->ran&16u)?ta5_body_layers:t6_joint_layers) :
           q->mode==TM_LOCAL ? t6_track_layers : ta5_verify_layers)+q->layer;
        if(q->cell>=l->cells || !l->chunk)return -1;
        u32 cells=l->cells-q->cell;
        if(cells>l->chunk)cells=l->chunk;
        u32 cost=cells*l->mac;
        if(work && cost>budget-work)break;
        // Preserve the 1,152 normalized input words for the eye pass. Local
        // hidden activations use at most 576 more words in a[] (see exporter).
        u32 *a=s->a+(q->mode==TM_LOCAL && q->layer ? 1152 : 0);
        // Only the fully convolutional full view changes shape. Same cells,
        // channels and MAC budget. Eye, local and confirmation tiles stay fixed.
        u32 swap=q->mode==TM_BODY && (q->in.turn&1u);
        ta5_span(s,l->src_b?s->b:a,l->src_b?a:s->b,
            swap?l->height:l->width,swap?l->width:l->height,
            l->ci,l->co,l->k,l->stride,l->w,l->b,l->limit,q->cell,cells);
        q->cell+=cells;work+=cost;
        if(q->cell==l->cells){
            q->cell=0;
            if(++q->layer==layers)ta5_finish(q,s);
        }
    }
    q->ops+=work;
    u32 now=TA5_TICKS(),elapsed=now-start;
    q->active_ms+=elapsed;
    if(elapsed>q->max_ms)q->max_ms=elapsed;
    if(q->mode!=TM_END)return 0;
    q->finish_at=now;
    return 1;
}
#endif
