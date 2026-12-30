// SPDX-License-Identifier: AGPL-3.0-only
// Run entirely in the FD writer context. The async job, AF read and App
// task do not read or write the cadence. No timer, sleep or extra inference.
#ifndef TENAF9_PACE_H
#define TENAF9_PACE_H
enum { T9_SEARCH=200u, T9_HOLD=400u };
_Static_assert(TN_MS==100 && TN_MAX_AGE==220 && T9_SEARCH<TN_MAX_AGE,"SD08 timing");

static inline void t9_reset(TenState *s) {
    s->pace_slow=s->pace_recent=s->pace_at=s->pace_probe=0;
}

// SD08 schedules the next 100 ms deadline when the input is acquired.
// Only extend that deadline after an accepted negative result. Never make
// a displayed target older to bridge the slower no-subject interval.
static __attribute__((noinline)) void t9_result(TenState *s,u32 kind,u32 at) {
    if(s->mode<3u || !s->started || s->version!=s->view_epoch || s->when!=at)return;
    if(kind || (!s->fallback && s->track.origin==T6_PROPOSAL)) {
        s->pace_recent=1;s->pace_at=at;
    } else if(s->pace_recent && at-s->pace_at>T9_HOLD) {
        s->pace_recent=0;
    }
    // Allow an immediate follow-up at the normal rate for a new credible
    // torso proposal. A repeated unconfirmed proposal cannot keep it fast.
    u32 body=s->hist.body_votes==1u && s->hist.body_score>=0;
    u32 probe=body && !s->pace_probe;
    s->pace_probe=body;
    s->pace_slow=!(s->pace_recent || probe);
    if(s->pace_slow)s->due=at+T9_SEARCH;
}

// A new native face can leave search early. The service result count is
// populated after this callback. Use only the detector's current count,
// not the previous service result. tn_sample still validates the delivered
// record and image independently, before the normal unlock.
static inline void t9_wake(TenState *s,u32 lib,u32 rc,u32 now,u32 mode) {
    if(mode<3u || !s->started || !s->pace_slow || s->version!=s->view_epoch ||
       rc!=0u || now-s->last<TN_MS || (tn_i)(now-s->due)>=0 || !tn_ram(lib,0x48u))return;
    u32 detector=WORD(lib,0x44);
    if(!tn_ram(detector,0x38u))return;
    u32 n=WORD(detector,4);
    if(n && n<=10u)s->due=now;
}
#endif
