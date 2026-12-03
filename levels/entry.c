#include <ultra64.h>
#include "sm64.h"
#include "segment_symbols.h"
#include "level_commands.h"

#include "levels/intro/header.h"
#include "levels/entry.h"
#include "levels/scripts.h"
#include "game/level_update.h"

#include "make_const_nonconst.h"

static const LevelScript script_direct_level_boot[] = {
    EXECUTE(/*seg*/ 0x15, /*script*/ _scriptsSegmentRomStart, /*scriptEnd*/ _scriptsSegmentRomEnd, /*entry*/ level_main_scripts_entry),
    JUMP(/*target*/ level_script_entry),
};

const LevelScript level_script_entry[] = {
    INIT_LEVEL(),
    SLEEP(/*frames*/ 2),
    BLACKOUT(/*active*/ FALSE),
    SET_REG(/*value*/ 0),
    CALL(/*arg*/ 0, /*func*/ lvl_init_cli_start_level),
    JUMP_IF(/*op*/ OP_NEQ, /*arg*/ 0, script_direct_level_boot),
    EXECUTE(/*seg*/ 0x14, /*script*/ _introSegmentRomStart, /*scriptEnd*/ _introSegmentRomEnd, /*entry*/ level_intro_entry_1),
    JUMP(/*target*/ level_script_entry),
};
