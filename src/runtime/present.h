// SPDX-License-Identifier: AGPL-3.0-only
/* RTOS App publishes only after painting. During a half press, never expose a
   newer, still invisible suggestion. A confirmed loss cancels an unlatched
   suggestion. One similar, valid miss has a bounded grace period. Timeout is measured from the input, not the paint. */
static void ta4_present(TenState *s,u32 seq,u32 stamp,const TenTarget *t) {
    u32 ticket=s->on_screen[0];
    s->on_screen[0]=ticket+1;
    TN_FENCE();
    s->on_screen[1]=seq;
    if(seq) {
        s->on_screen[2]=stamp;
        s->on_screen[3]=s->view_epoch;
        s->on_screen[4]=t->kind;
        s->on_screen[5]=t->side;
        s->on_screen[6]=t->box.x;s->on_screen[7]=t->box.y;
        s->on_screen[8]=t->box.w;s->on_screen[9]=t->box.h;
    }
    TN_FENCE();
    s->on_screen[0]=ticket+2;
}
static u32 ta4_shown(TenState *s,u32 now,TenTarget *t) {
    u32 ticket=s->on_screen[0];
    if(!ticket || (ticket&1))return 0;
    TN_FENCE();
    u32 seq=s->on_screen[1],at=s->on_screen[2],epoch=s->on_screen[3];
    t->kind=s->on_screen[4];t->side=s->on_screen[5];
    t->box=(TenRect){(tn_i)s->on_screen[6],(tn_i)s->on_screen[7],
                    (tn_i)s->on_screen[8],(tn_i)s->on_screen[9]};
    TN_FENCE();
    if(!seq || s->on_screen[0]!=ticket || s->failed || s->view_epoch!=epoch ||
       t->kind<TN_EYE || t->kind>TN_BODY || !tn_valid(t->box))return 0;
    if(seq==s->held) return now-s->held_at<=4000U ? seq : 0;
    if(now-at>t10_ttl(s,seq,now) || (s->seq&1) || !s->kind)return 0;
    return seq;
}
