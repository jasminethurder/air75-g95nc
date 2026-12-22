#pragma once
#include "../inputs.h"
// Results of g95_switch and g95_read. SENT means macOS accepted the command,
// which does not prove a visible source change.
enum { NO_DISPLAY=-1, AMBIGUOUS=-2, NO_REPLY=-3, WRITE_FAILED=-4,
       INVALID_PC=-5, SENT=-6, SPLIT_MODE=-7 };
int g95_read(void);
int g95_switch(int pc);
void g95_hurry(void);
int direct_keys(int enabled,void (*callback)(int));
