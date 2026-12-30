// SPDX-License-Identifier: AGPL-3.0-only
// Policy in 720 x 480 live-view pixels. No platform, file, or actuator calls.
#ifndef TEN_POLICY_H
#define TEN_POLICY_H
#include "network.h"

enum { TN_NONE=0, TN_EYE=1, TN_FACE=2, TN_BODY=3 };
enum { TN_W=320, TN_H=212, TN_MS=100, TN_MAX_AGE=220 };
typedef struct {tn_i x,y,w,h;} TenRect;
typedef struct {TenRect box; u32 kind,side;} TenTarget;
typedef struct {
    TenRect face, eye[2]; // upright Q8, 320 x 212 or 212 x 320
    u32 track,plane;      // Boolean plane flag. Never a pointer.
    tn_i left,top,side;
    u32 turn; // Upright correction at acquisition, copied with the input.
} TenInput;
typedef struct {
    u32 id,last,side,pending,votes,body_votes,eye_votes,mirror,face_at;
    TenRect body,face,window;
    tn_i body_score;
    u8 context[1280];
} TenHistory;

static inline tn_i tn_x(TenRect r) {return r.x+r.w/2;}
static inline tn_i tn_y(TenRect r) {return r.y+r.h/2;}
static inline u32 tn_valid(TenRect r) {
    return r.x>=0 && r.y>=0 && r.w>=20 && r.h>=20 && r.w<=720 && r.h<=480 &&
           r.x<=720-r.w && r.y<=480-r.h;
}
static inline u32 tn_close(TenRect a,TenRect b) {
    return a.w && b.w && tn_abs(tn_x(a)-tn_x(b))*2<=tn_max(a.w,b.w) &&
           tn_abs(tn_y(a)-tn_y(b))*2<=tn_max(a.h,b.h) &&
           a.w*2>=b.w && b.w*2>=a.w && a.h*2>=b.h && b.h*2>=a.h;
}
static inline tn_i tn_lcd_x(tn_i q) {return (q*720+TN_W*128)/(TN_W*256);}
static inline tn_i tn_lcd_y(tn_i q) {return (q*480+TN_H*128)/(TN_H*256);}

// An untrusted signed origin may be outside the image. Reject implausible
// extents before doing additions and retain only the clipped visible part.
static TenRect tn_record(const volatile u32 *p,u32 face) {
    tn_i x=(tn_i)p[0],y=(tn_i)p[1],w=(tn_i)p[2],h=(tn_i)p[3];
    tn_i mw=TN_W*256,mh=TN_H*256,minw=face?12*256:4*256;
    TenRect nil={0,0,0,0};
    if(w<minw || h<minw || w>mw || h>mh ||
       x< -w/2 || x>=mw-w/2 || y< -h/2 || y>=mh-h/2) return nil;
    tn_i l=tn_max(0,x),t=tn_max(0,y),r=tn_min(mw,x+w),b=tn_min(mh,y+h);
    if(r-l<minw || b-t<minw) return nil;
    return (TenRect){l,t,r-l,b-t};
}

#include "axes.h"

// Q8 pose estimates are used only as a tiebreaker for two visible eyes.
// A positive displacement of the nose favours the image-left eye.
static u32 tn_pose(const TenPoint *p) {
    tn_i x=(p[1].x-p[0].x)>>4, y=(p[1].y-p[0].y)>>4;
    tn_i nx=(2*p[2].x-p[0].x-p[1].x)>>4;
    tn_i ny=(2*p[2].y-p[0].y-p[1].y)>>4;
    tn_i d=x*x+y*y,proj=x*nx+y*ny;
    if(p[2].peak<4096 || d<96*96 || x<80 || ny<0 || ny>3*x ||
       tn_abs(proj)*5<d || tn_abs(proj)>2*d) return 0;
    return proj>0 ? 1U : 2U;
}
static u32 tn_choose(TenHistory *h,u32 mask,u32 wanted,u32 preferred) {
    if(mask!=3 || !h->side || !(mask&h->side)) {
        h->side=mask==3?(wanted?wanted:preferred):mask;
        h->votes=0;
    } else if(!wanted || wanted==h->side) {
        h->votes=0;
    } else {
        if(h->pending!=wanted) { h->pending=wanted; h->votes=0; }
        if(++h->votes>=3) {h->side=wanted; h->votes=0;}
    }
    return h->side;
}
static u32 tn_inside(TenRect f,tn_i x,tn_i y) {
    return x>=f.x && x<f.x+f.w && y>=f.y && y<f.y+f.h;
}

#include "visible.h"
static void tn_face(TenWork *s,TenHistory *h,const TenInput *in,TenTarget *out) {
    u32 turn=in->turn;
    TenRect f=in->face;
    TenRect box=t10_center(turn,t10_lx(turn,tn_x(f)),t10_ly(turn,tn_y(f)),t10_lx(turn,f.w),t10_ly(turn,f.h));
    if(h->id!=in->track || !tn_close(h->face,box)) h->side=h->votes=h->eye_votes=0;
    h->face=box; h->face_at=h->last; h->id=in->track; h->body_votes=0;
    out->box=box; out->kind=TN_FACE;
    TenPoint p[3];
    tn_i xs[2]={0,0},ys[2]={0,0},sizes[2]={0,0};
    u32 mask=0,pose=0,preferred=1;
    for(u32 i=0;i<2;++i) {
        TenRect e=in->eye[i];
        if(e.w && e.w*2<=f.w && e.h*2<=f.h && tn_inside(f,tn_x(e),tn_y(e))) {
            mask|=1U<<i;
            xs[i]=tn_x(e); ys[i]=tn_y(e); sizes[i]=tn_max(e.w,e.h);
        }
    }
    if(mask==3 && (xs[1]-xs[0]<f.w/7 || tn_abs(ys[0]-ys[1])>f.h/2)) mask=0;
    if(sizes[1]>sizes[0]) preferred=2;
    if(in->plane) {
        tn_eyes(s,p);
        mask=t11_visible(s->a,in,h,p,mask,xs,ys,sizes,&pose,&preferred);
    } else h->eye_votes=0;
    // Keep a useful minimum metering window. Tiny ambiguous faces stay faces.
    if(f.w<22*256 || (mask==3 && xs[1]-xs[0]<11*256)) mask=0;
    u32 side=tn_choose(h,mask,pose,preferred);
    if(!side) return;
    u32 i=side-1;
    tn_i size=tn_clip(t10_lx(turn,sizes[i]),24,tn_min(100,box.w/2));
    out->box=t10_center(turn,t10_lx(turn,xs[i]),t10_ly(turn,ys[i]),size,size);
    out->kind=TN_EYE; out->side=side;
}

// Body proposals use their predicted upper-body centre. Require repeated
// consistent detections for moderate scores. A missed observation never drives AF.
static void tn_body(TenWork *s,TenHistory *h,TenTarget *out,u32 turn) {
    // Alternate orientation on successive observations. Evidence for a new
    // body track is independent of a single orientation without running two
    // inferences on one frame.
    u32 vertical=turn&1u;
    tn_i width=t10_lw(turn),height=t10_lh(turn);
    u32 mirror=h->mirror&1U;
    h->mirror=mirror^1U;
    if(mirror)t10_mirror((u8 *)s->b,turn);
    const u32 *scores=tn_people(s,turn);
    tn_i best=-32768,score=-32768;
    u32 recent=h->face.w>0 && h->last-h->face_at<=500U, handoff=0;
    TenRect box={0,0,0,0},window={0,0,0,0};
    for(tn_i i=0;i<70;++i) {
        const u32 *q=scores+4*i;
        tn_i z=tn_logit(q,0);
        if(z< -152) continue;
        tn_i dx=tn_logit(q,1),dy=tn_logit(q,2);
        tn_i w=tn_logit(q,3)*16,v=tn_logit(q,4)*16;
        tn_i pw=tn_logit(q,5)*32,ph=tn_logit(q,6)*56;
        if(tn_abs(dx)>238 || tn_abs(dy)>238 || w<2*256 || w>65*256 ||
           v<3*256 || v>52*256 || pw<4*256 || ph<12*256 ||
           pw>80*256 || ph>112*256 || pw*10<ph || pw*10>ph*15) continue;
        tn_i cols=vertical?7:10,row=(tn_i)tn_div(i,cols),col=i-row*cols;
        tn_i px=(col*8+4)*256+dx*8,py=(row*8+4)*256+dy*8;
        tn_i x=vertical?px*480/(56*256):px*9/256;
        if(mirror)x=width-x;
        tn_i y=vertical?py*9/256:py*480/(56*256);
        if(x<15 || x>=width-15 || y<20 || y>=height-20)continue;
        tn_i rw=tn_clip(vertical?w*480/(56*256):w*9/256,28,256);
        tn_i rh=tn_clip(vertical?v*9/256:v*480/(56*256),32,212);
        TenRect r=t10_center(turn,x,y,rw,rh);
        u32 match=h->body_votes && tn_close(h->body,r);
        // A head which just turned away is a spatial prior, not a new
        // detection. Still require a current person proposal and verification.
        tn_i below=y-tn_y(h->face);
        u32 aligned=recent && below>=h->face.h/3 && below<=h->face.h*4 &&
            tn_abs(x-tn_x(h->face))<tn_max(h->face.w,rw/2) && rw>=h->face.w/2;
        tn_i rank=z+(match?72:0)+(aligned?80:0)+rw/12-(tn_abs(x-width/2)+tn_abs(y-height/2))/32;
        if(rank>best) {
            best=rank; score=z; box=r; handoff=aligned;
            tn_i edge=tn_max(pw*155,ph*68);
            tn_i ww=vertical?edge*480/(56*256*100):edge*9/(100*256);
            tn_i shift=vertical?ph*7*9/(256*100):ph*7*480/(56*256*100);
            tn_i wh=vertical?ph*122*9/(256*100):ph*122*480/(56*256*100);
            window=(TenRect){x,y+shift,ww,wh};
        }
    }
    u32 follow=h->body_votes && tn_close(h->body,box);
    if(!box.w) {h->body_votes=0; return;}
    tn_i evidence=follow ? tn_confirm(s,h->context) : 0;
    tn_i combined=(score+h->body_score)*2+evidence;
    u32 tracking=follow && h->body_votes==2;
    // Thresholds on Q8 logits. Strong starts can be accepted immediately.
    // A prior face helps reacquisition only with current, consistent evidence.
    tn_i gate=tracking?120:handoff?480:720;
    u32 accept=score>=240 || (follow && combined>=gate);
#ifdef TEN_TEST_CANDIDATE
    TEN_TEST_CANDIDATE(score,h->body_score,evidence,follow,box);
#endif
    if(follow) {
        tn_i x=(tn_x(h->body)+3*tn_x(box)+2)/4;
        tn_i y=(tn_y(h->body)+3*tn_y(box)+2)/4;
        box=t10_center(turn,x,y,(h->body.w+box.w)/2,(h->body.h+box.h)/2);
    }
    h->body=box;
    h->window=window;
    h->body_score=score;
    h->body_votes=accept?2:1;
    if(!accept) return;
    out->box=box; out->kind=TN_BODY;
}
static void tn_select(TenWork *s,TenHistory *h,const TenInput *in,u32 now,TenTarget *out) {
    out->kind=out->side=0;
    out->box=(TenRect){0,0,0,0};
    if(now-h->last>TN_MAX_AGE) {
        h->mirror=h->body_votes=h->eye_votes=h->side=h->votes=0;
        h->face.w=0;
    }
    h->last=now;
    if(in->face.w) {h->mirror=0; tn_face(s,h,in,out);}
    else {
        h->eye_votes=h->side=h->votes=0;
        if(in->plane) tn_body(s,h,out,in->turn);
        else h->body_votes=0;
    }
    out->box=t10_raw(out->box,in->turn);
    if(!tn_valid(out->box))out->kind=TN_NONE;
}
#endif
