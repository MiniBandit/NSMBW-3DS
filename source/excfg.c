#include <stdio.h>
#include <string.h>
#include "excfg.h"

bool extras_parse_line(const char *line, ExCfg *out)
{
	while (*line == ' ' || *line == '\t')
		line++;
	if (!*line || *line == '#' || *line == '\n' || *line == '\r')
		return false;
	char kind[16] = "";
	char a[40] = "", b[40] = "", m[40] = "", an[24] = "";
	int id = -1;
	int n = sscanf(line, "%d %15s %39s %39s %39s %23s", &id, kind, a, b, m, an);
	if (n < 2 || id < 0 || id > 0xFFFF)
		return false;
	int k;
	if (!strcmp(kind, "kamek")) k = EX_KAMEK;
	else if (!strcmp(kind, "bowserjr")) k = EX_BOWSERJR;
	else if (!strcmp(kind, "bowser")) k = EX_BOWSER;
	else if (!strcmp(kind, "gear")) k = EX_GEAR;
	else return false;
	memset(out, 0, sizeof *out);
	out->id = id;
	out->kind = k;
	if (n >= 5) {
		snprintf(out->arc, sizeof out->arc, "%s", a);
		snprintf(out->brres, sizeof out->brres, "%s", b);
		snprintf(out->model, sizeof out->model, "%s", m);
		if (n >= 6)
			snprintf(out->anim, sizeof out->anim, "%s", an);
		out->has_model = true;
	}
	return true;
}

bool modelcfg_parse_line(const char *line, ModelCfg *out)
{
	while (*line == ' ' || *line == '\t')
		line++;
	if (!*line || *line == '#' || *line == '\n' || *line == '\r')
		return false;
	char kind[16] = "", a[40] = "", b[40] = "", m[40] = "", an[24] = "";
	float sc = 0;
	int n = sscanf(line, "%15s %39s %39s %39s %23s %f", kind, a, b, m, an, &sc);
	if (n < 4)
		return false;
	int k;
	if (!strcmp(kind, "koopa")) k = EN_KOOPA;
	else if (!strcmp(kind, "buzzy")) k = EN_BUZZY;
	else if (!strcmp(kind, "spiny")) k = EN_SPINY;
	else if (!strcmp(kind, "drybones")) k = EN_DRYBONES;
	else return false;
	if (n >= 6 && !(sc > 0.05f && sc < 20.0f))
		return false;
	memset(out, 0, sizeof *out);
	out->enemy = k;
	snprintf(out->arc, sizeof out->arc, "%s", a);
	snprintf(out->brres, sizeof out->brres, "%s", b);
	snprintf(out->model, sizeof out->model, "%s", m);
	if (n >= 5)
		snprintf(out->anim, sizeof out->anim, "%s", an);
	out->scale = n >= 6 ? sc : 0.0f;
	return true;
}
