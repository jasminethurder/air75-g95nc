#pragma once
#include "../inputs.h"
// 0 queries, 1..3 switch, all other arguments fail closed.
// A command accepted by the OS does not prove a visible source change.
enum { NO_DISPLAY=-1, AMBIGUOUS=-2, NO_REPLY=-3, WRITE_FAILED=-4,
       INVALID_PC=-5, SENT=-6, SPLIT_MODE=-7 };
int g95_action(int pc);
#include "../Air.h"
int g95_follow(int pc,int local);
int air_subscribe(void (*callback)(void));
int g95_direct(int pc);
int direct_keys(int enabled,void (*callback)(int));
