#include "pd_gb.h"

enum { SK_GB_SPECIAL = 20, SK_GB_CAP = 997, SK_GB_LOW_KICK = 67, SK_GB_DOUBLE_EDGE = 38 };

static bool sk_gb(const struct pd_game* g) { return g && g->cfg && g->cfg->gb; }

static struct pd_bn_effect sk_gb_effect(const struct pd_game* g, int move) {
    if (!pd_gb_plain_moves(g) || move < 1 || move > 251 || move == SK_GB_LOW_KICK) return effect_named(NULL);
    if (move == SK_GB_DOUBLE_EDGE) return effect_named("RECOIL");
    return effect_named(pd_save_move_effect_names[pd_save_move_effect[move]]);
}

static struct use sk_gb_fixed(const struct pd_bn_mon* att, const struct pd_bn_effect* fx, struct use u, int hp) {
    if (fx->fixed == PD_BN_FIX_LEVEL) u.min = u.max = att->level;
    if (fx->fixed == PD_BN_FIX_AMOUNT) u.min = u.max = fx->amount;
    if (fx->fixed == PD_BN_FIX_HALF_HP) u.min = u.max = hp / 2 < 1 ? 1 : hp / 2;
    if (fx->fixed == PD_BN_FIX_PSYWAVE) {
        u.min = 1;
        u.max = att->level * 3 / 2 - 1 < 1 ? 1 : att->level * 3 / 2 - 1;
    }
    return u;
}

static int sk_gb_item_type(int item) {
    static const uint8_t BOOST[][2] = { { 76, 4 }, { 77, 2 }, { 81, 3 }, { 88, 7 }, { 95, 21 }, { 96, 24 }, { 98, 1 }, { 102, 27 }, { 104, 0 },
        { 107, 25 }, { 108, 23 }, { 113, 8 }, { 117, 22 }, { 125, 5 }, { 138, 20 }, { 143, 9 }, { 151, 26 }, { 170, 0 } };
    for (size_t i = 0; i < sizeof BOOST / sizeof *BOOST; i++)
        if (BOOST[i][0] == item) return BOOST[i][1];
    return PD_TYPE_NONE;
}

static struct use sk_gb_formula(const struct pd_game* g, const struct pd_bn_mon* att, const struct pd_bn_mon* def, int move,
                                const struct pd_bn_effect* fx, int use) {
    struct use u = { 0, 0, false };
    const int power = pd_move_power(g, move), type = pd_move_type(g, move);
    const bool ruled = fx->power == PD_BN_POW_FLAIL || fx->power == PD_BN_POW_MAGNITUDE, two = g->cfg->gb->gen == 2;
    if ((power <= 1 && !ruled) || type < 0 || type == PD_TYPE_NONE || !att->hasStats || !def->hasStats || !pd_gb_plain_moves(g)) return u;
    const bool special = type >= SK_GB_SPECIAL, typeless = fx->delayed;
    long atk = att->stats[special ? 3 : 0], dfn = def->stats[special ? 4 : 1];
    if (two && att->heldItem == 118 && !special && (att->species == 104 || att->species == 105)) atk *= 2;
    if (two && att->heldItem == 163 && special && att->species == 25) atk *= 2;
    const bool sharp = !two && (move == 2 || move == 75 || move == 152 || move == 163) && pd_gb_base_speed(g, att->species) >= 64;
    if (sharp && att->boosts & (special ? 0x40 : 1)) atk = atk * 8 / 9;
    if (atk > 255 || dfn > 255) atk /= 4, dfn /= 4;
    if (fx->selfFaint) dfn /= 2;
    if (atk < 1) atk = 1;
    if (dfn < 1) dfn = 1;
    u.ok = true;
    const long level = sharp ? att->level * 2L : att->level;
    for (int high = 0; high < 2; high++) {
        const int hits = high ? fx->hitsMax : fx->hitsMin;
        long total = 0;
        for (int k = 1; k <= (fx->tripleKick ? hits : 1); k++) {
            const int p = ruled_power(fx->power, power, use, att, def, !high) * (fx->tripleKick ? k : 1);
            long d = (2L * level / 5 + 2) * p * atk / dfn / 50;
            if (two && att->heldItem && sk_gb_item_type(att->heldItem) == type) d = d * 110 / 100;
            if (d > SK_GB_CAP) d = SK_GB_CAP;
            d += 2;
            if (!typeless) {
                if (two && type < 32 && att->boosts >> type & 1) d += d / 8 < 1 ? 1 : d / 8;
                if (type == att->type1 || type == att->type2) d += d / 2;
                d = d * pd_type_multiplier_pct(g, type, def->type1, PD_TYPE_NONE) / 100;
                if (def->type2 != def->type1) d = d * pd_type_multiplier_pct(g, type, def->type2, PD_TYPE_NONE) / 100;
                if (!pd_type_multiplier_pct(g, type, def->type1, def->type2)) d = 0;
                else if (d < 1) d = 1;
            }
            if (!high) d = d * 217 / 255 < 1 && d ? 1 : d * 217 / 255;
            total += d;
        }
        *(high ? &u.max : &u.min) = fx->tripleKick ? total : total * hits;
    }
    return u;
}
