// SPDX-License-Identifier: AGPL-3.0-only
// The GR IV sensor, 320x212 FD records, LCD and meter stay landscape.
// Only inference and its history are upright. Rectangles use edge coordinates,
// sample addresses use pixel indices. Turns = clockwise correction, modulo 4.
#ifndef TENAF10_AXES_H
#define TENAF10_AXES_H
static inline tn_i t10_w(u32 turn){return (turn&1u)?TN_H:TN_W;}
static inline tn_i t10_h(u32 turn){return (turn&1u)?TN_W:TN_H;}
static inline tn_i t10_lw(u32 turn){return (turn&1u)?480:720;}
static inline tn_i t10_lh(u32 turn){return (turn&1u)?720:480;}
static inline tn_i t10_lx(u32 turn,tn_i q){return (turn&1u)?tn_lcd_y(q):tn_lcd_x(q);}
static inline tn_i t10_ly(u32 turn,tn_i q){return (turn&1u)?tn_lcd_x(q):tn_lcd_y(q);}
static inline TenRect t10_center(u32 turn,tn_i x,tn_i y,tn_i w,tn_i h) {
    tn_i a=t10_lw(turn),b=t10_lh(turn);
    w=tn_clip(w,20,a);h=tn_clip(h,20,b);
    return (TenRect){tn_clip(x-w/2,0,a-w),tn_clip(y-h/2,0,b-h),w,h};
}
static inline TenRect t10_up(TenRect r,u32 turn) {
    if(!r.w)return r;
    tn_i a=TN_W*256-r.x-r.w,b=TN_H*256-r.y-r.h;
    if(turn==1)return (TenRect){b,r.x,r.h,r.w};
    if(turn==2)return (TenRect){a,b,r.w,r.h};
    if(turn==3)return (TenRect){r.y,a,r.h,r.w};
    return r;
}
static inline TenRect t10_raw(TenRect r,u32 turn) {
    if(!r.w)return r;
    if(turn==1)return (TenRect){r.y,480-r.x-r.w,r.h,r.w};
    if(turn==2)return (TenRect){720-r.x-r.w,480-r.y-r.h,r.w,r.h};
    if(turn==3)return (TenRect){720-r.y-r.h,r.x,r.h,r.w};
    return r;
}
static inline void t10_native(TenInput *in) {
    u32 turn=in->turn;
    if(!turn || !in->face.w)return;
    in->face=t10_up(in->face,turn);
    TenRect a=t10_up(in->eye[0],turn),b=t10_up(in->eye[1],turn);
    if(a.w && b.w && tn_x(a)>tn_x(b)){TenRect tmp=a;a=b;b=tmp;}
    in->eye[0]=a;in->eye[1]=b;
}
// Coordinates are clipped in the upright plane, then mapped to real offsets.
// All pointers below stay within the single FD-owned Y plane.
static inline u32 t10_xoff(u32 t,u32 x) {
    if(t&1u)return (t==1?TN_H-1u-x:x)*TN_W;
    return t==2?TN_W-1u-x:x;
}
static inline u32 t10_yoff(u32 t,u32 y) {
    if(t&1u)return t==3?TN_W-1u-y:y;
    return (t==2?TN_H-1u-y:y)*TN_W;
}
static inline u32 t10_avg(const volatile u8 *p,const volatile u8 *q,u32 i,u32 j) {
    return (p[i]+p[j]+q[i]+q[j]+2u)>>2;
}
static __attribute__((noinline)) void t10_context(TenHistory *hist,u32 turn,const volatile u8 *plane) {
    TenRect c=hist->window;
    u32 cols[32];
    // The adjacent 2x2 average is symmetric. Address its raw top left.
    for(tn_i i=0;i<32;++i) {
        tn_i n=c.x*64+c.w*(2*i-31);
        tn_i a=(turn&1u)?n*TN_H/(64*480):n*TN_W/(64*720);
        cols[i]=t10_xoff(turn,tn_clip(a,0,t10_w(turn)-2)+(turn==1 || turn==2));
    }
    for(tn_i j=0;j<40;++j) {
        tn_i n=c.y*80+c.h*(2*j-39);
        tn_i a=(turn&1u)?n*TN_W/(80*720):n*TN_H/(80*480);
        u32 v=t10_yoff(turn,tn_clip(a,0,t10_h(turn)-2)+(turn==2 || turn==3));
        for(tn_i i=0;i<32;++i) {
            const volatile u8 *q=plane+v+cols[i];
            hist->context[j*32+i]=(u8)t10_avg(q,q+TN_W,0,1);
        }
    }
}
static __attribute__((noinline)) u32 tn_copy(TenWork *s,TenHistory *hist,TenInput *in,
                                             const volatile u8 *plane) {
    u32 lo=255,hi=0,turn=in->turn;
    if(in->face.w) {
        TenRect a=in->face;
        tn_i side=(tn_max(a.w,a.h)*123+50)/100;
        if(side<24*256)return 0;
        in->left=tn_x(a)-side/2;in->top=tn_y(a)-side/2;in->side=side;
        u8 *dst=(u8 *)s->a;
        // Use idle scratch space, not an array of rotated pixels on the stack.
        u32 *col=s->b;
        for(tn_i i=0;i<96;++i)
            col[i]=t10_xoff(turn,tn_clip((in->left+(2*i+1)*side/192)>>8,0,t10_w(turn)-1));
        for(tn_i y=0;y<48;++y) {
            tn_i a0=tn_clip((in->top+(4*y+1)*side/192)>>8,0,t10_h(turn)-1);
            tn_i a1=tn_clip((in->top+(4*y+3)*side/192)>>8,0,t10_h(turn)-1);
            const volatile u8 *p=plane+t10_yoff(turn,a0),*q=plane+t10_yoff(turn,a1);
            for(u32 x=0;x<96;x+=2) {
                u32 val=t10_avg(p,q,col[x],col[x+1]);
                *dst++=(u8)val;
                if(val<lo)lo=val;
                if(val>hi)hi=val;
            }
        }
    } else {
        if(hist->body_votes)t10_context(hist,turn,plane);
        u8 *dst=(u8 *)s->b;
        u32 wide=(turn&1u)?56u:80u,high=(turn&1u)?80u:56u;
        u32 *col=s->a;
        for(u32 i=0;i<wide*2;++i) {
            u32 x=2*i+1;
            col[i]=t10_xoff(turn,(turn&1u)?x*TN_H/224:x);
        }
        for(u32 y=0;y<high;++y) {
            u32 i=4*y+1,j=i+2;
            const volatile u8 *p=plane+t10_yoff(turn,(turn&1u)?i:i*TN_H/224);
            const volatile u8 *q=plane+t10_yoff(turn,(turn&1u)?j:j*TN_H/224);
            for(u32 x=0;x<wide*2;x+=2) {
                u32 val=t10_avg(p,q,col[x],col[x+1]);
                *dst++=(u8)val;
                if(val<lo)lo=val;
                if(val>hi)hi=val;
            }
        }
    }
    return hi-lo>=24;
}
static inline void t10_mirror(u8 *p,u32 turn) {
    u32 w=(turn&1u)?56:80,h=(turn&1u)?80:56;
    for(u32 v=0;v<h;++v,p+=w)for(u32 u=0;u<w/2;++u) {
        u8 z=p[u];p[u]=p[w-1-u];p[w-1-u]=z;
    }
}
#endif
