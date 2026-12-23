// NSMBW-3DS - the full build's first start: copies its insides to the SD card, so
// that quick updates (the same title with only code in it) still find them. Portable:
// the 3DS screens around it are in main.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct { int files; unsigned long long bytes; } DataStamp;   // data.txt: version, files, bytes

int data_stamp(const char *root, DataStamp *out);      // version of the data at root, 0 if none (or not complete)

// Both made for the same consoles (lock.bin, vault.h)?
bool data_same_lock(const char *a, const char *b);

typedef enum { UNPACK_OK, UNPACK_FAILED, UNPACK_STOPPED } UnpackResult;

// Copies every file below from to below to. Files already there with the right size
// and beginning (a scrambled file's says what is in it) are kept, so an interrupted copy carries on; data.txt goes last and marks it complete.
// progress returns false to stop.
UnpackResult unpack_copy(const char *from, const char *to,
                         bool (*progress)(unsigned long long done, unsigned long long all, void *arg), void *arg);
