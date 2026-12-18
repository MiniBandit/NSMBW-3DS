#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/excfg.h"

int main(void)
{
	ExCfg c;
	assert(extras_parse_line("300 kamek", &c) && c.id == 300 && c.kind == EX_KAMEK && !c.has_model);
	assert(extras_parse_line("  301 bowserjr koopa_jr koopa_jr.brres koopa_jr wait\n", &c));
	assert(c.id == 301 && c.kind == EX_BOWSERJR && c.has_model);
	assert(!strcmp(c.arc, "koopa_jr") && !strcmp(c.brres, "koopa_jr.brres") && !strcmp(c.model, "koopa_jr") && !strcmp(c.anim, "wait"));
	assert(extras_parse_line("12 gear g.arc g.brres g", &c) && c.kind == EX_GEAR && !c.anim[0]);
	assert(!extras_parse_line("# 300 kamek", &c));
	assert(!extras_parse_line("", &c));
	assert(!extras_parse_line("abc kamek", &c));
	assert(!extras_parse_line("300 dragon", &c));
	assert(!extras_parse_line("70000 kamek", &c));
	assert(!extras_parse_line("-1 kamek", &c));
	ModelCfg mc;
	assert(modelcfg_parse_line("koopa nokonoko nokonoko.brres nokonoko walk 1.2", &mc));
	assert(mc.enemy == EN_KOOPA && !strcmp(mc.anim, "walk") && mc.scale > 1.19f && mc.scale < 1.21f);
	assert(modelcfg_parse_line("spiny a b c", &mc) && mc.enemy == EN_SPINY && !mc.anim[0] && mc.scale == 0);
	assert(!modelcfg_parse_line("koopa a b", &mc));
	assert(!modelcfg_parse_line("goomba a b c", &mc));
	assert(!modelcfg_parse_line("koopa a b c walk 0", &mc));
	assert(!modelcfg_parse_line("# koopa a b c", &mc));
	puts("excfg ok");
	return 0;
}
