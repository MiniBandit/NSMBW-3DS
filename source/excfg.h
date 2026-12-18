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

// Enemy model overrides (sdmc:/3ds/nsmbw-3ds/models.cfg):
//   <enemy> <arc> <brres file> <model> [<animation> [<scale>]]
// enemy: koopa, buzzy, spiny, drybones.
typedef enum { EN_KOOPA, EN_BUZZY, EN_SPINY, EN_DRYBONES, EN_COUNT } EnemyModel;

typedef struct {
	int enemy;
	char arc[40], brres[40], model[40], anim[24];
	float scale;         // 0: default
} ModelCfg;

bool modelcfg_parse_line(const char *line, ModelCfg *out);
