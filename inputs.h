#pragma once
#include <stdint.h>
#include <stdbool.h>

// Samsung Odyssey Neo G9 G95NC, full-screen input select (VCP 60).
// HDMI 3 uses 0x32 even though the monitor can omit it from its MCCS list.
static inline int source_for(int pc) {
    switch (pc) {
        case 1: return 0x12;   // HDMI 2
        case 2: return 0x0f;   // DisplayPort
        case 3: return 0x32;   // HDMI 3
        default: return -1;
    }
}
static inline int pc_for(int source) {
    switch (source) {
        case 0x12: return 1;
        case 0x0f: return 2;
        case 0x32: case 0x01: return 3; // Some firmware reads back 01 for HDMI 3.
        default: return 0;
    }
}
static inline bool g95nc(uint16_t vendor, uint16_t model) {
    return vendor == 0x4c2d && (model == 0x73d0 || model == 0x7476);
}
