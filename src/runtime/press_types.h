// SPDX-License-Identifier: AGPL-3.0-only
#ifndef TENAF7_PRESS_TYPES_H
#define TENAF7_PRESS_TYPES_H

typedef struct {
    volatile u32 active,anchor,id,seq,stage,gate,meter,at;
    TenTarget target;
} T8Plan;
enum {
    T7_GRABBED=1u, T7_EXPIRED=2u, T7_ABSENT=4u, T7_UNAVAILABLE=8u,
    T7_ACCESS=16u, T7_DECISION=32u, T7_CLOSED=64u, T7_METER=128u,
    T7_WINDOW=256u, T7_MATCH=512u, T7_DIFFERENT=1024u, T7_UNCERTAIN=2048u,
    T7_UP=4096u, T7_RESET=8192u, T7_LIMIT=16384u, T7_ALLOWED=32768u
};
enum {
    T7_PRESSES=67,T7_TARGETS,T7_READS,T7_OK,T7_OFF,T7_BLOCKED,
    T7_RING,T7_ROWS=8,T7_WORDS=7,T7_REVISION=T7_RING+T7_ROWS*T7_WORDS,T7_COUNT
};
typedef struct {
    volatile u32 busy,id,start,epoch,seq,flags,age,wait,delta,fm,route,version,drawn,paint;
    volatile u32 x,y,w,h,kind,side;
    volatile u32 path,last_plan,last_epoch;
} T7Press;
_Static_assert(T7_REVISION==129 && T7_COUNT==130,"TENAF press trace fields");
#endif
