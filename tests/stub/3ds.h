// The few names of libctru that host tests need.
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t s16;
enum { KEY_A = 1, KEY_B = 2, KEY_START = 1 << 3, KEY_X = 1 << 10, KEY_Y = 1 << 11, KEY_R = 1 << 8,
       KEY_RIGHT = 1 << 4, KEY_LEFT = 1 << 5, KEY_UP = 1 << 6, KEY_DOWN = 1 << 7,
       KEY_CPAD_RIGHT = 1 << 28, KEY_CPAD_LEFT = 1 << 29, KEY_CPAD_UP = 1 << 30 };
#define KEY_CPAD_DOWN (1u << 31)
