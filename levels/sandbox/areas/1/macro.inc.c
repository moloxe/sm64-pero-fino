const MacroObject sandbox_seg7_macro_objs[] = {
    // Power-up boxes & shell near spawn
    MACRO_OBJECT(/*preset*/ macro_box_wing_cap,           /*yaw*/   0, /*pos*/  -500,    0,  2700),
    MACRO_OBJECT(/*preset*/ macro_box_metal_cap,          /*yaw*/   0, /*pos*/     0,    0,  2700),
    MACRO_OBJECT(/*preset*/ macro_box_vanish_cap,         /*yaw*/   0, /*pos*/   500,    0,  2700),
    MACRO_OBJECT(/*preset*/ macro_box_koopa_shell,        /*yaw*/   0, /*pos*/   900,    0,  3100),

    // Interactive boxes & healing heart
    MACRO_OBJECT(/*preset*/ macro_breakable_box_no_coins, /*yaw*/   0, /*pos*/ -1100,    0,  3400),
    MACRO_OBJECT(/*preset*/ macro_breakable_box_small,    /*yaw*/   0, /*pos*/ -1100,    0,  3800),
    MACRO_OBJECT(/*preset*/ macro_pushable_metal_box,     /*yaw*/   0, /*pos*/ -1100,    0,  4200),
    MACRO_OBJECT(/*preset*/ macro_recovery_heart,         /*yaw*/   0, /*pos*/ -1900,   60,  5800),

    // Regular enemies (no bosses)
    MACRO_OBJECT(/*preset*/ macro_goomba_triplet_spawner, /*yaw*/   0, /*pos*/ -1200,    0,  1000),
    MACRO_OBJECT(/*preset*/ macro_goomba,                 /*yaw*/   0, /*pos*/   900,    0,   600),
    MACRO_OBJECT(/*preset*/ macro_goomba,                 /*yaw*/   0, /*pos*/  1200,    0,   900),
    MACRO_OBJECT(/*preset*/ macro_bobomb,                 /*yaw*/   0, /*pos*/   800,    0, -1000),
    MACRO_OBJECT(/*preset*/ macro_bobomb,                 /*yaw*/   0, /*pos*/ -1200,    0,  4800),
    MACRO_OBJECT(/*preset*/ macro_circling_amp,           /*yaw*/   0, /*pos*/     0,  140, -1600),
    MACRO_OBJECT(/*preset*/ macro_fly_guy,                /*yaw*/   0, /*pos*/ -2500,  450,  2300),
    MACRO_OBJECT(/*preset*/ macro_fly_guy,                /*yaw*/   0, /*pos*/  1500,  200,  2000),
    MACRO_OBJECT(/*preset*/ macro_chuckya,                /*yaw*/   0, /*pos*/  1600,    0,  6800),

    // Coins on long-jump course, wall-kick reward deck, and underwater
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/ -2500,  380, -1000),
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/  2650, 2080, -1400),
    MACRO_OBJECT(/*preset*/ macro_box_1up,                /*yaw*/   0, /*pos*/  3600, 2000, -1400),
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/ -1800, -900, -7200),
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/     0, -900, -9000),
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/  1800, -900, -7200),
    MACRO_OBJECT(/*preset*/ macro_yellow_coin,            /*yaw*/   0, /*pos*/     0,  200, -7500),
    MACRO_OBJECT_END(),
};
