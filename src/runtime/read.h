// SPDX-License-Identifier: AGPL-3.0-only
// Keep the two reads of a committed measurement consistent even if S1
// changes between the selector return and its immediately adjacent read.
TN_ARM u32 tenaf_read(u32 owner,u32 dst) {
    u32 caller=(u32)__builtin_return_address(0);
    volatile u32 *h=framing_header();
    TenState *s=tn_state(h);
    TenTarget t;
    u32 seq=0,press=0,mode=0;
    u32 committed=caller==TN_METER_CALLER && s->stat[0] &&
                  t8_take(s,&press,&seq,&t);
    if(!committed) {
        if(s->stat[0] && s->mode==4u)t7_sample(h,s,tn_clock());
        press=s->press.id;
    }
    if(press && (committed || SHUTTER_HALF_PRESSED())) {
        u32 code=t7_caller(caller);
        if(!(s->press.path&code))t7_path(s,press,code);
    }
    u32 result=((u32 (*)(u32,u32))HOOK_TENAF_READ_TARGET)(owner,dst);
    if(!s->stat[0] || !tn_ram(dst,60))return result;
    if(committed) {
        // Already selected and consumed once. No new latch on the trailing edge.
        mode=4;
        ++s->stat[TN_READ];
    } else {
        if(!SHUTTER_HALF_PRESSED())return result;
        u32 now=tn_clock();
        if(s->pending)s->ignore=1;
        mode=tn_mode(h,s,now);
        if(mode!=2 && mode!=4)return result;
        if(mode==4 && (s->failed || !s->stat[T4_BACKEND] || !press ||
                      s->press.id!=press || caller!=TN_DECISION_CALLER))return result;
        ++s->stat[TN_READ];
        seq=mode==4 ? t7_snapshot(s,now,&t) : tn_snapshot(s,now,1,&t,0);
        if(!seq){++s->stat[TN_STALE];return result;}
        if(mode==4) {
            T8Plan *r=&s->plan;
            if(!SHUTTER_HALF_PRESSED() || s->press.id!=press || s->press.fm ||
               press!=r->id || seq!=r->seq || r->stage!=T8_SEEN || !t8_nested(r))return result;
            r->target=t;
        } else if(s->held!=seq) {
            s->held_at=now;s->held=seq;
        }
    }
    volatile u32 *p=(volatile u32 *)dst;
    p[0]=(u32)t.box.w<<12; p[1]=(u32)t.box.h<<12;
    p[2]=(u32)t.box.x<<12; p[3]=(u32)t.box.y<<12;
    for(u32 j=4;j<15;++j)p[j]=0;
    ++s->stat[TN_OVERRIDE];
    if(mode==4) {
        u32 flags=T7_ACCESS;
        if(committed) {
            flags|=T7_METER;
            t7_path(s,press,T8_METERED);
        } else {
            s->plan.stage=T8_COPIED;
            flags|=T7_DECISION;
        }
        if((s->press.flags&flags)!=flags)t7_note(s,press,flags,255u,0xffffffffu);
    }
    if(caller==TN_METER_CALLER) {
        if(mode==2u || s->press.id==press)s->applied=seq;
        ++s->stat[TN_METER];
        ++s->stat[T4_AF_EYE+t.kind-1];
        if(t.kind==TN_EYE && t.side>=1 && t.side<=2)++s->stat[T4_SIDE_LEFT+t.side-1];
    }
    return result;
}
