// SPDX-License-Identifier: AGPL-3.0-only
// TENAF SD 13 for GR IV 1.21. No camera pointer crosses the sampling call
// except the identity of the native owner, cleared upon report. Only copied
// pixels enter inference. There is no file I/O on a camera task.
#ifndef TEN_AF_H
#define TEN_AF_H
#include "hooks.h"
#include "targets/tenaf121.h"
#include "search.h"
#include "press_types.h"

enum {
    TN_TIME=1, TN_PAINT, TN_DET, TN_SAMPLE, TN_Y, TN_COUNT_EYE, TN_COUNT_FACE,
    TN_COUNT_BODY, TN_COUNT_NONE, TN_INVALID, TN_STALE, TN_OVERRUN, TN_PEAK_MS,
    TN_SUM_MS, TN_READ, TN_OVERRIDE, TN_METER, TN_AF_END, TN_AF_HIT, TN_FAULT
};

typedef struct {
    volatile u32 stat[T7_COUNT]; // 0 = registered GRM layer + 1. Remaining fields in PROFILE.LOG.
    volatile u32 mode,view_at,view_epoch,view_changes;
    volatile u32 seq,at,epoch,kind,side,x,y,w,h;
    volatile u32 held,held_at,applied;
    volatile u32 rate;
    volatile u32 worker;
    u32 last_request,drawn,visible;
    u32 svc,slot,when,rc,version,due,last,started,stop,good,do_work,rate_start,rate_frames,seen_log;
    volatile u32 on_screen[10];
    volatile u32 pending,ignore,failed;
    u32 serial,sent_at,sent_epoch,timed_out,missed_seq,retry_at;
    volatile u32 fallback;
    T7Press press;
    T8Plan plan;
    T6Track track;
    u32 local;
    TenInput in;
    TenHistory hist;
    TenWork scratch;
    u32 pace_slow,pace_recent,pace_at,pace_probe;
    volatile u32 turn,grace,similar;
    u32 scene_ok;
    u8 scene[160],last_scene[160];
} TenState;

_Static_assert(sizeof(TenState)<=GRKIT_HOST_TENAF_WORDS*4U,"TENAF header overflow");
_Static_assert(TN_FAULT==20,"counter layout");
#define TN_ARM __attribute__((target("arm"),used))
#define TN_FENCE() __asm__ volatile("dmb ish" ::: "memory")
static inline TenState *tn_state(volatile u32 *h) {return (TenState *)((u32)h+GRKIT_HOST_TENAF);}
static inline u32 tn_clock(void) {return WORD(FOCUS_TICKS,0);}
static inline u32 tn_ram(u32 p,u32 bytes) {
    return !(p&3U) && p>=0x40000000U && p<=0xc0000000U-bytes;
}
#include "continuity.h"
static u32 tn_registered(volatile u32 *h,TenState *s) {
    return h[GRKIT_HOST_MAGIC/4]==GRKIT_HOST_MAGIC_VALUE &&
           s->stat[0] && s->stat[0]<=GRKIT_MODULE_LAYERS_MAX && s->stat[0]<=module_layers(h);
}

// The App task leases a valid full live view to the worker and to AF.
// Other tasks only inspect registered state, never call UI functions.
static u32 tn_mode(volatile u32 *h,TenState *s,u32 now) {
    if(!tn_registered(h,s) || !s->mode || now-s->view_at>360U || t10_turn(s->turn)!=s->turn ||
       !h[GRKIT_HOST_FRAME_OWNER/4] || !h[GRKIT_HOST_FRAME_CANVAS/4] ||
       h[GRKIT_HOST_FRAME_PREVIEW/4]) return 0;
    TN_FENCE();
    volatile u32 *l=MODULE_LAYER(h,s->stat[0]-1U),*t=settings_table(h);
    u32 k=l[1];
    if(!t || k>=t[0] || t[1]!=s->view_changes || t[SETTINGS_ENTRY(k)+1]!=s->mode ||
       services_suspended(h,l[0])) return 0;
    return s->mode;
}

#include "pace.h"

static inline __attribute__((always_inline)) void tn_publish(TenState *s,const TenTarget *t,u32 epoch,u32 at) {
    t9_result(s,t->kind,at);
    u32 seq=s->seq;
    s->seq=seq+1;
    TN_FENCE();
    s->similar=s->grace=0;
    s->kind=t->kind; s->side=t->side;
    s->x=t->box.x; s->y=t->box.y; s->w=t->box.w; s->h=t->box.h;
    s->at=at; s->epoch=epoch;
    TN_FENCE();
    s->seq=seq+2;
}
static u32 tn_snapshot(TenState *s,u32 now,u32 half,TenTarget *out,u32 *sample_time) {
    u32 seq=s->seq;
    if(!seq || (seq&1)) return 0;
    TN_FENCE();
    u32 stamp=s->at,epoch=s->epoch,held=half && s->held==seq && now-s->held_at<=4000U;
    out->kind=s->kind; out->side=s->side;
    out->box=(TenRect){(tn_i)s->x,(tn_i)s->y,(tn_i)s->w,(tn_i)s->h};
    TN_FENCE();
    if(s->seq!=seq || epoch!=s->view_epoch || (!held && now-stamp>t10_ttl(s,seq,now)) ||
       out->kind<TN_EYE || out->kind>TN_BODY || !tn_valid(out->box)) return 0;
    if(sample_time)*sample_time=stamp;
    return seq;
}

// The original FD service owns the 5-slot ring. Cross-check its two views
// before sampling. No guesses for a new stride, aspect ratio or image type.
static u32 tn_plane(TenState *s,u32 lib) {
    u32 det=WORD(lib,0x44);
    if(!tn_ram(det,0x38)) return 2;
    u32 state=WORD(det,0x18);
    if(!tn_ram(state,0x1fc)) return 3;
    u32 maps=WORD(state,0x1f8);
    if(!tn_ram(maps,0x1b4) || WORD(maps,8)!=maps+0x1b0U ||
       WORD(maps,0x24)!=TN_W || WORD(maps,0x28)!=TN_H) return 4;
    u32 d=WORD(maps,0x1b0);
    if(!tn_ram(d,52) || WORD(d,0)!=52) return 5;
    u32 y=WORD(d,4);
    if(!tn_ram(y,TN_W*TN_H) || WORD(state,0x30)!=y || WORD(state,0x34)!=TN_W) return 6;
    s->stat[TN_Y]++;
    if(s->mode>=3 && !s->fallback)
        s->local=t6_input(&s->track,&s->in,s->when);
    s->in.plane=tn_copy(&s->scratch,&s->hist,&s->in,(const volatile u8 *)y);
    if(s->in.plane && s->mode>=3 && !s->fallback)
        t10_sample_scene(s,(const volatile u8 *)y);
    return s->in.plane ? 0 : 7;
}
static void tn_sample(TenState *s,u32 svc) {
    s->good=s->local=0;
    if(!tn_ram(svc,0x140) || HALF(svc,0xfc)!=TN_W || HALF(svc,0xfe)!=TN_H) {
        s->stat[TN_FAULT]=1;
        return;
    }
    u32 lib=WORD(svc,0x38);
    if(lib!=s->slot || !tn_ram(lib,0x48)) {s->stat[TN_FAULT]=8; return;}
    u32 n=WORD(lib,0x30),selected=WORD(lib,0x34);
    if(n>10 || (n && selected>=n) || (s->rc==100 && n)) {
        s->stat[TN_FAULT]=9;
        return;
    }
    TenInput *in=&s->in;
    in->plane=0;in->turn=s->turn;
    in->face=(TenRect){0,0,0,0};
    if(n) {
        u32 records=WORD(svc,0x78);
        if(!tn_ram(records,100U*n)) {s->stat[TN_FAULT]=10; return;}
        const volatile u32 *r=(const volatile u32 *)(records+selected*100U);
        in->face=tn_record(r,1);
        if(!in->face.w) {
            ++s->stat[T6_BAD_FACE];
            if(s->mode<3 || s->fallback) {s->stat[TN_FAULT]=11; return;}
        }
        in->eye[0]=tn_record(r+8,0);
        in->eye[1]=tn_record(r+4,0);
        in->track=r[20];
        t10_native(in);
    }
    u32 err=tn_plane(s,lib);
    if(err)++s->stat[T6_MISSING_Y];
    s->stat[TN_FAULT]=err;
    // A verified face can still use its native eyes if no Y image is available.
    // A failed descriptor must never turn a pending crop into a face.
    s->good=(in->face.w && !s->local) || err==0 || err==7;
}

static void tn_release_worker(TenState *s) {
    s->svc=s->slot=0;
    s->do_work=0;
    __atomic_store_n(&s->worker,0,__ATOMIC_RELEASE);
}

#include "client.h"
#include "present.h"
#include "press.h"
// The three call sites execute in order in one FD task. No new lock waits.
// The service keeps its own return value and updates its normal results first.
TN_ARM u32 tenaf_detect(u32 lib) {
    u32 rc=((u32 (*)(u32))HOOK_TENAF_DETECT_TARGET)(lib);
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    if(!s->stat[0]) return rc;
    u32 now=tn_clock();
    u32 mode=tn_mode(h,s,now);
    if(mode==4u || s->press.id)t7_sample(h,s,now);
    if(!mode) { if(s->pending)s->ignore=1; return rc; }
    s->stat[TN_DET]++;
    if(SHUTTER_HALF_PRESSED()) {if(s->pending)s->ignore=1;return rc;}
    s->held=0;
    u32 idle=0;
    if(!__atomic_compare_exchange_n(&s->worker,&idle,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) return rc;
    if(s->pending) t5_collect(h,s,now,mode);
    if(mode<3)s->fallback=0;
    if(s->fallback && !s->pending && now-s->retry_at>=T5_RETRY) {
        s->fallback=0;s->started=0;s->stat[T5_EXPIRED]++;
    }
    if(s->pending) {
        if(s->started && (tn_i)(now-s->due)>=0 && s->missed_seq!=s->pending) {
            s->stat[T5_MISSED]++;s->missed_seq=s->pending;
        }
        tn_release_worker(s);return rc;
    }
    if(s->stop && (mode<3 || s->fallback) && now-s->stop<2000U) {tn_release_worker(s);return rc;}
    t9_wake(s,lib,rc,now,mode);
    if(s->started && s->version==s->view_epoch && (tn_i)(now-s->due)<0 && now-s->last<500U) {tn_release_worker(s); return rc;}
    // Keep SD08's fast deadlines. Search tolerates up to 20 ms of FD jitter.
    u32 reset_gap=(mode>=3u && s->pace_slow)?TN_MAX_AGE:200u;
    if(!s->started || now-s->last>reset_gap || s->version!=s->view_epoch) {
        t9_reset(s);
        s->started=1;
        t6_forget(&s->track);
        s->hist.face.w=s->hist.mirror=0;
        s->due=now;
        s->hist.side=s->hist.votes=s->hist.eye_votes=s->hist.body_votes=0;
    }
    s->due+=TN_MS;
    if((tn_i)(now-s->due)>=0) s->due=now+TN_MS;
    s->last=now;
    s->version=s->view_epoch;
    s->when=now;
    s->slot=lib;
    s->rc=rc;
    s->good=s->do_work=0;
    return rc;
}

TN_ARM u32 tenaf_release(u32 lock) {
    TenState *s=tn_state(framing_header());
    u32 svc=lock-0x48U;
    if(s->worker && !s->svc && tn_ram(svc,0x140) && WORD(svc,0x38)==s->slot) {
        s->svc=svc;
        if(s->rc==0 || s->rc==100) tn_sample(s,svc);
        else s->stat[TN_FAULT]=12;
        s->do_work=1;
    }
    return ((u32 (*)(u32))HOOK_TENAF_RELEASE_TARGET)(lock);
}

static __attribute__((noinline)) void tn_process(volatile u32 *h,TenState *s) {
    TenTarget target;
    u32 t=s->when;
    if(SHUTTER_HALF_PRESSED() || !tn_mode(h,s,tn_clock()) || s->version!=s->view_epoch) return;
    if(s->mode>=3 && !s->fallback) {
        t5_post(h,s);
        return;
    }
    if(s->good) tn_select(&s->scratch,&s->hist,&s->in,t,&target);
    else {
        s->stat[TN_INVALID]++;
        s->hist.side=s->hist.votes=s->hist.eye_votes=s->hist.body_votes=0;
        target.kind=target.side=0;
        target.box=(TenRect){0,0,0,0};
    }
    u32 now=tn_clock(),ms=now-t;
    s->stat[TN_SAMPLE]++;
    s->stat[TN_SUM_MS]+=ms;
    if(ms>s->stat[TN_PEAK_MS]) s->stat[TN_PEAK_MS]=ms;
    if(ms>=90U) {
        s->stat[TN_OVERRUN]++;
        s->stop=now?now:1U;
        target.kind=TN_NONE;
    } else s->stop=0;
    if(SHUTTER_HALF_PRESSED() || !tn_mode(h,s,now) || s->version!=s->view_epoch) return;
    s->scene_ok=0;
    if(s->mode>=3 && s->fallback) {
        s->stat[T5_FALLBACK]++;
        s->stat[T4_BACKEND]=T5_SYNC_BACKUP;
        s->failed=0;
    }
    s->stat[target.kind? TN_COUNT_EYE+target.kind-1 : TN_COUNT_NONE]++;
    tn_publish(s,&target,s->version,t);
    if(!s->rate_start || now-s->rate_start>2000U) {s->rate_start=now;s->rate_frames=0;s->rate=0;}
    else {
        ++s->rate_frames;
        if(now-s->rate_start>=950U) {
            u32 dt=now-s->rate_start;
            s->rate=tn_div(s->rate_frames*1000+dt/2,dt);
            s->rate_start=now; s->rate_frames=0;
        }
    }
}

TN_ARM u32 tenaf_report(u32 svc) {
    u32 result=((u32 (*)(u32))HOOK_TENAF_REPORT_TARGET)(svc);
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    if(s->worker && s->svc==svc && s->do_work) {
        tn_process(h,s);
        tn_release_worker(s);
    }
    return result;
}

// The stock getter fills its caller's temporary 60 bytes first. Only the
// metering rectangle in the private copy is eligible for replacement.
// One primary region keeps the native face/dual-eye peak selector from
// switching to the farther eye. Global face, AE, lens and EXIF state are untouched.
#include "read.h"

static void tn_fill(const Surface *sf,tn_i x,tn_i y,tn_i w,tn_i h,u32 color) {
    tn_i right=tn_min(x+w,720),bottom=tn_min(y+h,480);
    x=tn_max(x,0); y=tn_max(y,0);
    if(x>=right || y>=bottom) return;
    for(;y<bottom;++y) {
        volatile u32 *q=OVERLAY_PIXELS(sf->data+y*sf->stride*4)+x;
        for(tn_i i=x;i<right;++i) *q++=color;
    }
}
#include "mark.h"
static void tn_edge(const Surface *sf,TenRect r,u32 z,u32 c) {
    tn_fill(sf,r.x,r.y,r.w,z,c);
    tn_fill(sf,r.x,r.y+r.h-z,r.w,z,c);
    tn_fill(sf,r.x,r.y,z,r.h,c);
    tn_fill(sf,r.x+r.w-z,r.y,z,r.h,c);
}
// 3x5 glyphs. P = preview, A = AF mode. Rate in completed samples / second.
static void tn_glyph(const Surface *sf,tn_i x,u32 n,u32 c) {
    static const u16 rows[]={0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,
        0x7249,0x7bef,0x7bcf,0x2bed,0x6ba4,0x01c0,0x6bae,0x5fed,0x5aad};
    u32 bits=rows[n];
    for(tn_i i=0;i<15;++i)
        if(bits&(1U<<(14-i))) tn_fill(sf,x+i%3*2,65+i/3*2,2,2,c);
}
static void tn_deactivate(TenState *s) {
    t7_clear(s,T7_RESET);
    if(s->mode) {s->mode=0; ++s->view_epoch;}
    s->stat[T4_MODE]=0;
    if(s->pending)s->ignore=1;
    s->visible=s->held=s->applied=0;
}
// Called on the App task's live-view update, never from the FD task.
// A changed result wakes a static screen. The heartbeat also expires stale
// overlays without another detection. Native invalidation coalesces redraws.
static __attribute__((noinline)) u32 tn_redraw_due(volatile u32 *h) {
    TenState *s=tn_state(h);
    if(!tn_registered(h,s)) return 0;
    if(h[GRKIT_HOST_FRAME_PREVIEW/4] || movie_view(h) || !module_layer_value(h,s->stat[0]-1U)) {
        u32 prev=s->visible;
        tn_deactivate(s);
        return prev;
    }
    u32 now=tn_clock();
    if(s->mode==4 || s->press.id)t7_sample(h,s,now);
    if(s->mode>=3 && s->pending)t5_step(h,s);
    if(s->last_request && now-s->last_request<32U) return 0;
    u32 seq=s->seq;
    u32 held=seq && seq==s->held && SHUTTER_HALF_PRESSED() && now-s->held_at<=4000U;
    if(t10_turn(s->turn)!=s->turn || (s->mode==4 && s->press.drawn!=s->press.version) ||
       (!(seq&1U) && seq!=s->drawn) || now-s->view_at>=180U ||
       (s->visible && !held && now-s->at>t10_ttl(s,seq,now)) || (held && seq==s->applied && s->visible!=2)) {
        s->last_request=now;
        return 1;
    }
    return 0;
}

static void ten_draw(volatile u32 *h,const Surface *sf,u32 mode) {
    TenState *s=tn_state(h);
    if(!tn_registered(h,s) || !sf->data || sf->stride<720 || sf->stride>4096) return;
    u32 now=tn_clock(),half=SHUTTER_HALF_PRESSED();
    ++s->stat[TN_PAINT]; s->stat[TN_TIME]=now;
    volatile u32 *settings=settings_table(h);
    u32 cam=FRAMING_SETTINGS();
    u32 fm=cam?((u32 (*)(u32))FW_FOCUS_MODE)(cam):9U;
    if(!cam || !settings || mode>4 || sf->area || !sf->box || sf->box[0] || sf->box[1] ||
       sf->box[2]!=720 || sf->box[3]!=480 || CROP_VIEW_Q16(h)!=CROP_SCALE_ONE ||
       (fm>=9U && fm<=11U) || h[GRKIT_HOST_FRAME_PREVIEW/4]) mode=0;
    u32 changes=settings?settings[1]:0;
    u32 turn=t10_turn(s->turn);
    if(mode!=s->mode || turn!=s->turn || now-s->view_at>360U || changes!=s->view_changes) {
        t7_clear(s,T7_RESET);
        s->mode=0;
        ++s->view_epoch;
        s->turn=turn;
        s->view_changes=changes;
        if(s->pending)s->ignore=1;
        s->rate=0;
        s->stat[T4_BACKEND]=0;
        s->held=s->applied=0;
    }
    s->view_at=now;
    TN_FENCE();
    s->mode=mode;
    s->stat[T4_MODE]=mode;
    if(half && s->pending)s->ignore=1;
    if(mode==4u || s->press.id) {
        if(!half)s->press.fm=fm;
        t7_sample(h,s,now);
        s->press.drawn=s->press.version;
    }
    if(!half) s->held=0;
    u32 log=h[GRKIT_HOST_FOCUS_LOG/4];
    if(log!=s->seen_log) {
        s->seen_log=log;
        ++s->stat[TN_AF_END];
        if(log && log==h[GRKIT_HOST_FOCUS_LOCK/4]) ++s->stat[TN_AF_HIT];
    }
    TenTarget t;
    u32 entering=s->seq;
    u32 sample_time=0;
    u32 seq=(mode==4 && half) ? t7_snapshot(s,now,&t) :
        mode ? tn_snapshot(s,now,half,&t,&sample_time) : 0;
    s->drawn=entering;
    s->visible=seq? (half && seq==s->applied?2:1):0;
    u32 color=0xffccccccU;
    if(seq) {
        color=t.kind==TN_EYE?0xffffeb2cU:t.kind==TN_FACE?0xff30dbffU:0xffff82e6U;
        TenRect r=t.box;
        tn_edge(sf,(TenRect){r.x-1,r.y-1,r.w+2,r.h+2},4,0xb0000000U);
        tn_edge(sf,r,2,color);
    }
    if(mode==4 && !half && !SHUTTER_HALF_PRESSED())ta4_present(s,seq,sample_time,&t);
    tn_fill(sf,14,62,42,16,0xb0000000U);
    /* Never label local recovery work as asynchronous. */
    u32 backend=s->stat[T4_BACKEND];
    u32 flag=mode==4?14:mode==3?13:mode==2?10:mode==1?11:12;
    if(mode>=3 && (!backend || s->failed))flag=12;
    if(mode>=3 && backend==T5_SYNC_BACKUP && !s->failed){
        flag=mode==4?10:11;
        tn_fill(sf,26,65,2,10,0xff408cffU);
    }
    tn_glyph(sf,18,flag,color);
    // A white notch is on the edge of the badge facing upright.
    if(mode && turn==1)tn_fill(sf,14,67,2,6,0xffffffffU);
    if(mode && turn==3)tn_fill(sf,54,67,2,6,0xffffffffU);
    if(mode && turn==2)tn_fill(sf,32,76,6,2,0xffffffffU);
    u32 rate_age=(mode>=3u && !half && !s->kind)?T9_SEARCH+T5_DEADLINE+20u:t10_ttl(s,seq,now);
    u32 rate=mode && flag!=12 && now-s->at<=rate_age ? s->rate:0;
    if(rate && rate<=20) {
        if(rate>=10) tn_glyph(sf,30,rate/10,0xffffffffU);
        tn_glyph(sf,38,rate%10,0xffffffffU);
    } else tn_glyph(sf,38,12,0xffffffffU);
    if(half && mode==4 && s->press.id) {
        s->press.paint=seq?s->press.id:0;
        t7_marks(sf,s,seq?&t:0,0);
    } else if(mode==2 && seq && half && seq==s->applied)tn_fill(sf,49,66,4,8,0xff42ff82U);
}
#undef TN_FENCE
#undef TN_ARM
#endif
