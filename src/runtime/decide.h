// SPDX-License-Identifier: AGPL-3.0-only
// Current-frame evidence is mandatory. Only stock results and confirmed
// local boxes enter ta5_face. The global proposal is strictly an ROI hint.
#ifndef TENAF6_DECIDE_H
#define TENAF6_DECIDE_H
#define s32 tn_i
#include "t6_weights.h"
#undef s32
#ifndef T6_SCAN_MIN
#define T6_SCAN_MIN (-128)
#define T6_NEW_MIN 48
#define T6_NEW_SUM 200
#define T6_KEEP_MIN 56
#endif

static void t6_search(Ta5Job *q,const u32 *src) {
    u32 turn=q->in.turn,vertical=turn&1u;
    tn_i width=t10_w(turn),height=t10_h(turn);
    u32 mirror=(q->history.mirror&1u) && q->when-q->history.last<=TN_MAX_AGE;
    tn_i best=-32768;
    t6_forget(&q->track);
    for(tn_i i=0;i<70;++i) {
        const u32 *row=src+i*6;
        // Pack the seven body values back into SD05's original stride.
        ta5_copy(q->saved+i*4,row,4);
        tn_i z=tn_logit(row,7);
        if(z<T6_SCAN_MIN)continue;
        tn_i dx=tn_logit(row,8),dy=tn_logit(row,9);
        tn_i pw=tn_logit(row,10)*16,ph=tn_logit(row,11)*16;
        if(tn_abs(dx)>238 || tn_abs(dy)>238 || ph<4*256 || ph>63*256)continue;
        tn_i w=vertical?(pw*212+28)/56:pw*4,h=vertical?ph*4:(ph*212+28)/56;
        if(w<12*256 || w>238*256)continue;
        tn_i cols=vertical?7:10,rownum=(tn_i)tn_div(i,cols),col=i-rownum*cols;
        tn_i px=(col*8+4)*256+dx*8,py=(rownum*8+4)*256+dy*8;
        tn_i x=vertical?px*212/56:px*4;
        tn_i y=vertical?py*4:py*212/56;
        if(mirror)x=width*256-x;
        if(x<6*256 || x>(width-6)*256 || y<6*256 || y>(height-6)*256 ||
           w*3<h || w*2>h*3)continue;
        TenRect face=t6_clip(x,y,w,h,q->in.turn);
        if(!t6_usable(face,q->in.turn) || face.w*4<3*w || face.h*4<3*h)continue;
        if((face.w<32*256 && z<32) || (face.w<54*256 && z<0) ||
           (face.w<76*256 && z< -64))continue;
        tn_i rank=z+w/512-(tn_abs(x-width*128)+tn_abs(y-height*128))/1024;
        if(rank>best) {
            best=rank;
            q->track=(T6Track){face,T6_PROPOSAL,q->when,z};
        }
    }
}

// 6x6 re-detection grid on the current 48x48 patch. The old face
// determines only the sampling window. It is never published on a miss.
static u32 t6_verify(Ta5Job *q,const u32 *src) {
    TenInput *in=&q->in;
    tn_i top=-32768,score=-32768,quality=0;
    TenRect current={0,0,0,0};
    for(tn_i i=0;i<36;++i){
        const u32 *r=src+i*4;
        quality+=tn_logit(r,5);
        tn_i z=tn_logit(r,0),dx=tn_logit(r,1),dy=tn_logit(r,2);
        tn_i w=tn_logit(r,3)*32,h=tn_logit(r,4)*32;
        if(z< -512 || tn_abs(dx)>239 || tn_abs(dy)>239 || w<9*256 || w>49*256 ||
           h<12*256 || h>54*256 || w*3<h || w*2>h*3)continue;
        tn_i px=(i%6*8+4)*256+dx*8,py=(i/6*8+4)*256+dy*8;
        tn_i dist=tn_max(tn_abs(px-24*256),tn_abs(py-24*256));
        if(dist>14*256)continue;
        tn_i rank=z-dist/48;
        if(rank<=top)continue;
        // side <= 320 * 1.30 * 1.23 pixels, products fit signed 32 bits.
        tn_i x=in->left+(in->side*px+6144)/12288;
        tn_i y=in->top+(in->side*py+6144)/12288;
        w=(in->side*w+6144)/12288;
        h=(in->side*h+6144)/12288;
        TenRect f=t6_clip(x,y,w,h,q->in.turn);
        if(!t6_usable(f,q->in.turn) || f.w*4<3*w || f.h*4<3*h)continue;
        tn_i prev=t6_edge(q->track.box),now=t6_edge(f);
        if(now*10<prev*6 || now*10>prev*16)continue;
        current=f; top=rank;score=z;
    }
    q->local_score=score;
    q->quality=quality/36;
    u32 first=q->track.origin==T6_PROPOSAL;
    tn_i threshold=q->track.origin==T6_NATIVE ? 80 : q->quality>=384 ? -16 : 32;
    // A profile gets narrower while retaining its height. In the range
    // with an EYE48 check, use the longer edge of both observations.
    u32 large=current.w>=40*256 && t6_edge(current)>=64*256 && t6_edge(q->track.box)>=64*256;
    tn_i gate=large ? 8:128;
    if(q->quality>=768)gate-=32;
    tn_i floor=first ? 320 : q->track.origin==T6_NATIVE ? 352 : 160;
    tn_i minimum=-12;
    // A tiny face has no eye pass. Keep the original entry requirements there.
    if(first && current.w<34*256) {
        minimum=T6_NEW_MIN;floor=416;gate=T6_NEW_SUM-(q->quality>=768?96:0);
    }
    if(!current.w || q->quality<floor ||
       (first ? (score<minimum || score+q->track.score<gate) : score<threshold)) {
        t6_forget(&q->track);
        return 0;
    }
    q->track=(T6Track){current,T6_TRACKED,q->when,score};
    in->face=current;
    return 1;
}
#endif
