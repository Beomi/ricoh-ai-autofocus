// SPDX-License-Identifier: AGPL-3.0-only
// Eye channels 0/1 locate image-left/right. Channel 2 locates the nose.
// The fourth channel is a local eye support score. Only read the four
// cells surrounding the regressed point in the same 12x12 output grid.
#ifndef TENAF11_VISIBLE_H
#define TENAF11_VISIBLE_H
static inline tn_i t11_support(const u32 *a,TenPoint p) {
    tn_i u=tn_clip((p.x-512)>>10,0,10),v=tn_clip((p.y-512)>>10,0,10);
    tn_i best=-32768;
    for(tn_i y=v;y<=v+1;++y)for(tn_i x=u;x<=u+1;++x){
        if(tn_abs(x*1024+512-p.x)>768 || tn_abs(y*1024+512-p.y)>768)continue;
        best=tn_max(best,tn_logit(a,(y*12+x)*4+3));
    }
    return best;
}
// A new local face requires support from the eye/nose heatmaps already
// computed on the same crop. Preserve well-supported partially covered faces.
// A native or previously verified track uses its own current-frame check.
static inline u32 t11_structure(const u32 *a,const TenPoint *p,tn_i quality,tn_i score){
    tn_i high=tn_max(p[0].peak,p[1].peak),low=tn_min(p[0].peak,p[1].peak);
    tn_i evidence=tn_max(t11_support(a,p[0]),t11_support(a,p[1]));
    if(quality<416 || score<0){
        if(evidence<16 || high<7200 || p[2].peak<4096)return 0;
    }
    if(p[2].peak>=3200 && high>=4096)return 1;
    if(p[2].peak>=6400 && quality>=448)return 1;
    if(low>=6400 && p[1].x-p[0].x>=6*256 && tn_abs(p[1].y-p[0].y)<11*256)return 1;
    return quality>=960 && score>=176 && high>=1600;
}
#ifndef T11_SUPPORT
#define T11_SUPPORT (-32)
#define T11_STRONG 40
#define T11_MARGIN 340
#endif
static __attribute__((noinline)) u32 t11_visible(const u32 *a,const TenInput *in,
    TenHistory *h,TenPoint *p,u32 native,tn_i *xs,tn_i *ys,tn_i *sizes,u32 *pose,u32 *preferred) {
    TenRect f=in->face;
    tn_i xy[2],yy[2],rate[2];
    u32 visible=0,agree=0;
    // Include the half pixel implicit in the 48x48 paired sensor samples.
    tn_i half=(in->side+48)/96;
    for(u32 k=0;k<2;++k){
        u32 bit=1u<<k;
        tn_i x=in->left+half+(in->side*p[k].x+6144)/12288;
        tn_i y=in->top+half+(in->side*p[k].y+6144)/12288;
        xy[k]=x;yy[k]=y;
        rate[k]=t11_support(a,p[k]);
        if(p[k].peak<6000 || rate[k]<T11_SUPPORT || p[k].x<512 || p[k].x>46*256 ||
           p[k].y<512 || p[k].y>36*256 || !tn_inside(f,x,y) ||
           y>f.y+f.h*3/4)continue;
        if((native&bit) && tn_abs(xs[k]-x)<=f.w/10 && tn_abs(ys[k]-y)<=f.h/10)agree|=bit;
        if((agree&bit) || (p[k].peak>=7800 && f.w>=28*256))visible|=bit;
    }
    tn_i dx=p[1].x-p[0].x,dy=p[1].y-p[0].y;
    if(visible==3 && (dx<6*256 || dx>30*256 || tn_abs(dy)>11*256 ||
       xy[1]-xy[0]<11*256 || tn_abs(rate[0]-rate[1])>T11_MARGIN)) {
        // A collapsed pair must not be treated as two independent eyes.
        visible=rate[0]>=rate[1]?1u:2u;
    }
    if(visible==1u || visible==2u) {
        u32 k=visible-1;
        if(rate[k]<T11_STRONG || p[k].peak<8000)visible=0;
    }
    // A matching stock observation can start immediately. Otherwise require
    // the same side on two fresh frames for the same face and view epoch.
    u32 selected=visible&(agree|h->eye_votes);
    h->eye_votes=visible;
    if(!selected)return 0;
    if(selected==3u){
        *pose=tn_pose(p);
        if(!*pose)*preferred=rate[1]>rate[0]?2u:1u;
    }
    for(u32 k=0;k<2;++k)if(selected&(1u<<k)){
        if(agree&(1u<<k)){
            xs[k]=(xs[k]+xy[k]+1)/2;
            ys[k]=(ys[k]+yy[k]+1)/2;
        } else {
            xs[k]=xy[k];ys[k]=yy[k];
            sizes[k]=selected==3u?(xy[1]-xy[0])/2:f.w/5;
        }
    }
    return selected;
}
#endif
