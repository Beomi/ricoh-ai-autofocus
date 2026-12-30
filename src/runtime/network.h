// SPDX-License-Identifier: AGPL-3.0-only
// GR IV integer inference. Adapted from the single-shot EYE48 module.
// The two nets share storage, never a camera buffer. Little-endian ARMv7.
#ifndef TEN_NETWORK_H
#define TEN_NETWORK_H
typedef int tn_i;
#define s32 tn_i
#include "ten_eye.h"
#include "ten_body.h"
#include "ten_confirm.h"
#undef s32

typedef struct {
    u32 a[4480], b[2304], win[144];
} TenWork;

static u32 tn_div(u32 n,u32 d) {
    u32 q=0,bit=1;
    if(!d) return 0;
    while(d<n && !(d&0x80000000U)) { d<<=1; bit<<=1; }
    while(bit) {
        if(n>=d) { n-=d; q|=bit; }
        d>>=1; bit>>=1;
    }
    return q;
}

static u32 tn_sqrt(u32 a) {
    u32 r=0;
    for(u32 b=1U<<30;b;b>>=2) {
        if(a>=r+b) {a-=r+b; r=(r>>1)+b;}
        else r>>=1;
    }
    return r;
}
static inline tn_i tn_min(tn_i a,tn_i b) {return a<b?a:b;}
static inline tn_i tn_max(tn_i a,tn_i b) {return a>b?a:b;}
static inline tn_i tn_clip(tn_i v,tn_i a,tn_i b) {return tn_min(tn_max(v,a),b);}
static inline tn_i tn_abs(tn_i v) {return v<0?-v:v;}
static inline u32 tn_pair(tn_i x,tn_i y) {return (u16)x|((u32)(u16)y<<16);}
static inline tn_i tn_mac(tn_i acc,u32 a,u32 b) {
#if defined(__arm__) && defined(__ARM_FEATURE_SIMD32)
    return __builtin_arm_smlad((tn_i)a,(tn_i)b,acc);
#else
    return acc+(tn_i)(short)a*(short)b+(tn_i)(short)(a>>16)*(short)(b>>16);
#endif
}

static inline tn_i tn_act(tn_i v,tn_i limit) {
    tn_i q=(v+512)>>10;
    return limit?tn_clip(q,0,limit):tn_clip(q,-32768,32767);
}
static inline tn_i tn_logit(const u32 *p,u32 i) {
    return (short)(p[i>>1]>>(16*(i&1)));
}

// Normalize 8-bit input in place, expanding in reverse order to signed Q8 pairs.
static void tn_normalize(u32 *buffer,u32 n) {
    const u8 *input=(const u8 *)buffer;
    u32 sum=0,sq=0;
    for(u32 i=0;i<n;++i) {
        u32 v=input[i];
        sum+=v; sq+=v*v;
    }
    u32 m=n==1280?(sum+2)/5:n==2304?(sum+4)/9:(sum*2+17)/35;
    u32 e=n==1280?(sq+2)/5:n==2304?(sq+4)/9:(sq*2+17)/35;
    u32 m2=(m*m+128)>>8;
    tn_i adjust=(tn_i)tn_div(1048576,tn_max(160,tn_sqrt(e>m2?e-m2:0)));
    for(u32 i=n;i;i-=2) {
        tn_i x=(tn_i)input[i-2]*256-(tn_i)m, y=(tn_i)input[i-1]*256-(tn_i)m;
        x=(x*adjust+32768)>>16; y=(y*adjust+32768)>>16;
        buffer[(i-2)>>1]=tn_pair(tn_clip(x,-768,768),tn_clip(y,-768,768));
    }
}

static __attribute__((noinline)) void tn_conv(TenWork *s,const u32 *src,u32 *dst,
            u32 w,u32 h,u32 ci,u32 co,u32 k,u32 stride,const u32 *weight,const tn_i *bias,tn_i limit) {
    u32 n=(k*k*ci+1)>>1;
    for(u32 y=0;y<h;y+=stride) for(u32 x=0;x<w;x+=stride) {
        u32 *p=s->win;
        if(ci==1) {
            u32 a=0;
            for(u32 j=0;j<5;++j) for(u32 i=0;i<5;++i) {
                u32 v=y+j-2, u=x+i-2;
                u32 t=v<h && u<w ? (u16)tn_logit(src,v*w+u):0;
                if(a&1U) p[a>>1]|=t<<16;
                else p[a>>1]=t;
                ++a;
            }
        } else {
            for(u32 j=0;j<k;++j) for(u32 i=0;i<k;++i) {
                u32 v=y+j-k/2,u=x+i-k/2;
                if(v<h && u<w) {
                    const u32 *q=src+(v*w+u)*(ci>>1);
                    for(u32 z=0;z<(ci>>1);++z) *p++=*q++;
                } else {
                    for(u32 z=0;z<(ci>>1);++z) *p++=0;
                }
            }
        }
        const u32 *f=weight;
        for(u32 c=0;c<co;c+=4) {
            tn_i s0=bias[c],s1=bias[c+1],s2=bias[c+2],s3=bias[c+3];
            for(u32 t=0;t<n;++t) {
                u32 v=s->win[t];
                s0=tn_mac(s0,v,f[0]); s1=tn_mac(s1,v,f[1]);
                s2=tn_mac(s2,v,f[2]); s3=tn_mac(s3,v,f[3]);
                f+=4;
            }
            *dst++=tn_pair(tn_act(s0,limit),tn_act(s1,limit));
            *dst++=tn_pair(tn_act(s2,limit),tn_act(s3,limit));
        }
    }
}

typedef struct {tn_i x,y,peak;} TenPoint;
// The left eye, right eye and nose in image order, 48x48 Q8. Peak is Q15.
static __attribute__((noinline)) void tn_eyes(TenWork *s,TenPoint *out) {
    tn_normalize(s->a,2304);
    tn_conv(s,s->a,s->b,48,48,1,8,5,2,w0,b0,32767);
    tn_conv(s,s->b,s->a,24,24,8,8,3,1,w1,b1,32767);
    tn_conv(s,s->a,s->b,24,24,8,16,3,2,w2,b2,32767);
    tn_conv(s,s->b,s->a,12,12,16,16,3,1,w3,b3,32767);
    tn_conv(s,s->a,s->b,12,12,16,24,3,1,w4,b4,32767);
    tn_conv(s,s->b,s->a,12,12,24,24,3,1,w5,b5,32767);
    tn_conv(s,s->a,s->b,12,12,24,16,3,1,w6,b6,32767);
    tn_conv(s,s->b,s->a,12,12,16,4,1,1,w7,b7,0);
    for(u32 k=0;k<3;++k) {
        tn_i peak=-32768;
        for(u32 i=0;i<144;i++) peak=tn_max(peak,tn_logit(s->a,4*i+k));
        u32 sx=0,sy=0,sum=0;
        for(u32 i=0;i<144;i++) {
            u32 d=(u32)(peak-tn_logit(s->a,4*i+k)+8)>>4;
            u32 z=d<=192?exptab[d]:0;
            sx+=z*((i%12)*4+2);
            sy+=z*((i/12)*4+2);
            sum+=z;
        }
        out[k].peak=(tn_i)tn_div(1U<<30,sum);
        while(sx>=0xff0000U || sy>=0xff0000U) {
            sx=(sx+1)>>1; sy=(sy+1)>>1; sum=(sum+1)>>1;
        }
        out[k].x=(tn_i)tn_div((sx<<8)+(sum>>1),sum);
        out[k].y=(tn_i)tn_div((sy<<8)+(sum>>1),sum);
    }
}

// 80 x 56 -> 10 x 7. The first 5 channels encode logit, dx, dy, width, height.
static __attribute__((noinline)) const u32 *tn_people(TenWork *s,u32 turn) {
    u32 p=turn&1u;
    tn_normalize(s->b,4480);
    tn_conv(s,s->b,s->a,p?56:80,p?80:56,1,8,5,2,bw0,bb0,16383);
    tn_conv(s,s->a,s->b,p?28:40,p?40:28,8,16,3,2,bw1,bb1,16383);
    tn_conv(s,s->b,s->a,p?14:20,p?20:14,16,16,3,1,bw2,bb2,16383);
    tn_conv(s,s->a,s->b,p?14:20,p?20:14,16,24,3,2,bw3,bb3,16383);
    tn_conv(s,s->b,s->a,p?7:10,p?10:7,24,32,3,1,bw4,bb4,16383);
    tn_conv(s,s->a,s->b,p?7:10,p?10:7,32,32,3,1,bw5,bb5,16383);
    tn_conv(s,s->b,s->a,p?7:10,p?10:7,32,24,3,1,bw6,bb6,16383);
    tn_conv(s,s->a,s->b,p?7:10,p?10:7,24,8,1,1,bw7,bb7,0);
    return s->b;
}

// 32x40 crop copied from the current image around the previous proposal.
// Spatial average of the first classification channel, signed Q8 logit.
static __attribute__((noinline)) tn_i tn_confirm(TenWork *s,const u8 *image) {
    u8 *in=(u8 *)s->a;
    for(u32 i=0;i<1280;++i) in[i]=image[i];
    tn_normalize(s->a,1280);
    tn_conv(s,s->a,s->b,32,40,1,8,5,2,cw0,cb0,16383);
    tn_conv(s,s->b,s->a,16,20,8,12,3,2,cw1,cb1,16383);
    tn_conv(s,s->a,s->b,8,10,12,16,3,1,cw2,cb2,16383);
    tn_conv(s,s->b,s->a,8,10,16,24,3,2,cw3,cb3,16383);
    tn_conv(s,s->a,s->b,4,5,24,24,3,1,cw4,cb4,16383);
    tn_conv(s,s->b,s->a,4,5,24,16,3,1,cw5,cb5,16383);
    tn_conv(s,s->a,s->b,4,5,16,4,1,1,cw6,cb6,0);
    tn_i total=0;
    for(u32 i=0;i<20;++i) total+=tn_logit(s->b,i*4);
    return total/20;
}
#endif
