#pragma once
// All operations run on a single worker. No keyboard events or key contents are read.
typedef struct {
    int keyboard; // -1 unknown, 0 absent, 1..3 channel, 4 name without suffix
    int network;
    int local;
    int target;   // 0 idle, otherwise ask the UI to switch to this PC
} AirResult;
#include <stdint.h>
int air_pair(const unsigned char *key, int size);
AirResult air_poll(int local, int sample); // -2 = socket/timer event only
intptr_t air_socket(void);
intptr_t air_detach(void);
int air_delay(void);
void air_reset(void);
int air_keyboard(void);
int g95_local(void);
