// NSMBW-3DS - the game's own message text (Message/Message.arc -> wii_mj2d.bmg).
// Menu texts ("Continue", "Exit Course", "World"...) are looked up by their
// index in the file. Plain C, host-tested.
#pragma once
#include <stdbool.h>

// Parse a BMG file image (kept by pointer: it must outlive the lookups).
bool msg_parse(const unsigned char *data, unsigned size);
int msg_count(void);
// The text of message `index` as Latin-1 with the game's inline codes (icons,
// numbers) removed. Returns "" if out of range. The result is valid until the
// 8th later call.
const char *msg_get(int index);
// The same with `icon` in place of the first code in it: a button's name, or a number.
const char *msg_with(int index, const char *icon);
// Open sdmc:/nsmbw/files/US/EngUS/Message/Message.arc (3DS only).
bool msg_load_disc(void);
void msg_free(void);
