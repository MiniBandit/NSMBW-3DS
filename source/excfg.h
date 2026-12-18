// NSMBW-3DS - sprites.cfg line parsing (portable, host-tested). See extras.h.
#pragma once
#include <stdbool.h>

typedef enum { EX_KAMEK, EX_BOWSERJR, EX_BOWSER, EX_GEAR } ExKind;

typedef struct {
	int id;
	int kind;
	char arc[40], brres[40], model[40], anim[24];
	bool has_model;
} ExCfg;

// One config line -> id / kind / optional model. False for comments, blank
// or malformed lines and unknown kinds.
bool extras_parse_line(const char *line, ExCfg *out);
