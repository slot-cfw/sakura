enum { SK_FIGHT, SK_FOE, SK_SWITCH };
enum { SK_OUT, SK_ABLE, SK_HARMLESS, SK_FAINTED, SK_EGG };

#define SK_ACCENT 0xFF7331
#define SK_GOOD 0x58C878

struct sk_match {
    int slot, group, move, power, pct, score;
    bool has;
    struct pd_bn_range range;
    struct pd_bn_rank rank;
};

static struct {
    int tabs[3], tabCount;
    bool move[PD_NUM_MOVES];
    int actions[4], actionCount;
    int rows[PD_PARTY_SIZE], rowCount;
} skFight;

static bool sk_battle_shown(const struct pd_ui* ui, const struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s) {
    return sk_fits(c) && !ui->battleSource && !s->isDouble && !pd_gb_look && !ui_gen5_style(ui, g);
}

static void sk_battle_bar(struct pd_canvas* c, int x, int y, int w, int hp, int maxHp) {
    if (w < 12) return;
    int fill = maxHp > 0 ? (w - 2) * hp / maxHp : 0;
    if (!fill && hp > 0) fill = 1;
    if (fill > w - 2) fill = w - 2;
    pd_fill(c, x, y, w, 6, pd_mix(PD_DIVIDER, 0, 60));
    if (fill > 0) pd_fill(c, x + 1, y + 1, fill, 4, hp * 2 > maxHp ? SK_GOOD : hp * 5 > maxHp ? 0xF0B830 : 0xE85038);
}

static int sk_best_width(void) { return pd_text_sized_width(pd_tr("BEST"), 8, 8) + 12; }

static int sk_best(struct pd_canvas* c, int x, int y) {
    const int w = sk_best_width();
    pd_fill(c, x, y, w, 14, 0xE8B030);
    sk_text(c, x + 6, y, 14, w, pd_tr("BEST"), 0x402800, 0xE8B030, 8);
    return w;
}

static const char* sk_out_name(const struct battle_data* d, const struct pd_snapshot* s, const struct pd_battle_mon* you, char* buf, size_t len) {
    for (int i = 0; i < s->partyCount; i++)
        if (is_out(&s->party[i], s) && *s->party[i].nickname) return s->party[i].nickname;
    return species_name(d, you->species, buf, len);
}

static void sk_battler(struct pd_canvas* c, const struct battle_data* d, int x, int y, int w, int h, const struct mon_view* m, const char* name) {
    const bool big = sk_size().strip >= 38;
    char text[24];
    pd_chip_face(c, x, y, w, h, false);
    draw_icon(d, c, m->species, m->shiny, x + 6, y + (h - PD_ICON) / 2 - 3, m->hp == 0);
    const int tx = x + 44, right = x + w - 10, hpW = big ? 58 : 50;
    snprintf(text, sizeof text, "Lv %d", m->level);
    const int lvW = pd_text_sized_width(text, 8, 8);
    sk_text_right(c, right, y + 3, 18, lvW, text, PD_MUTED, PD_MUTED_SHADOW, 8);
    const char* status = pd_status_label(m->status);
    const int statusW = *status ? ui_game_tag(NULL, 0, 0, status, 0, 0, 0) + 5 : 0, room = right - lvW - 6 - statusW - tx;
    sk_text(c, tx, y + 3, 18, room, name, m->shiny ? SHINY_FRAME : pd_chip_text(false), pd_chip_shadow(false), big ? 9 : 8);
    if (statusW) ui_status_badge(c, tx + sk_text_width(name, big ? 9 : 8, room) + 5, y + 6, m->status);
    sk_battle_bar(c, tx, y + h - (big ? 16 : 14), right - tx - hpW, m->hp, m->maxHp);
    snprintf(text, sizeof text, "%d / %d", m->hp, m->maxHp);
    sk_text_right(c, right, y + h - (big ? 21 : 19), 16, hpW - 4, text, pd_chip_text(false), pd_chip_shadow(false), 8);
}

static void sk_move_worth(const struct battle_data* d, char* out, size_t len, int move, int pp, bool hints, const struct mon_view* foe,
                          const struct pd_bn_range* range) {
    *out = 0;
    if (!pp) snprintf(out, len, "%s", pd_tr("NO PP"));
    else if (!move_power(d, move) && !(range && range->maxPct > 0)) snprintf(out, len, "%s", pd_tr("STATUS"));
    else if (hints && range) pd_bn_words(out, len, range, false);
    else if (hints && foe) snprintf(out, len, "%s", multiplier(pd_type_multiplier_pct(d->game, move_type(d, move), foe->type1, foe->type2)));
}

static void sk_move_card(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, int i, int x, int y, int w, int h, int move, int pp,
                         bool cursor, bool idle, const char* worth, bool best, enum pd_bn_outcome outcome) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38;
    if (!move) {
        pd_fill(c, x, y, w, h, pd_mix(pd_style ? pd_style->well : PD_LIST_FILL, PD_DIVIDER, 80));
        sk_text_mid(c, x, y, w, h, "-", PD_MUTED, PD_MUTED_SHADOW, 9);
        return;
    }
    const int id = HIT_BATTLE_MOVE + i;
    const bool on = cursor || ui->pressedId == id;
    char text[40];
    pd_chip_face(c, x, y, w, h, on);
    const uint32_t soft = on ? pd_chip_text(true) : PD_MUTED, softShadow = on ? pd_chip_shadow(true) : PD_MUTED_SHADOW;
    const uint32_t ink = idle || !pp ? soft : pd_chip_text(on), shadow = idle || !pp ? softShadow : pd_chip_shadow(on);
    const int left = x + 12, right = x + w - 12, top = y + (big ? 7 : 3), worthW = *worth ? sk_text_width(worth, big ? 9 : 8, 90) : 0;
    sk_text(c, left, top, 20, right - left - worthW - 6, move_name(d, move, text, sizeof text), ink, shadow, z.title);
    if (worthW) sk_text_right(c, right, top, 20, 90, worth, ink, shadow, big ? 9 : 8);
    const int low = y + h - (big ? 24 : 20);
    snprintf(text, sizeof text, "PP %d", pp);
    const int ppX = right - pd_text_sized_width(text, 8, 8);
    sk_text(c, ppX, low - 2, 16, 60, text, soft, softShadow, 8);
    int at = left + ui_type_badge(c, left, low, move_type(d, move)) + 5;
    if (best && at + sk_best_width() < ppX - 3) at += sk_best(c, at, low - 1) + 5;
    if (outcome && at + ui_coach_tag(NULL, 0, 0, outcome) < ppX - 3) ui_coach_tag(c, at, low, outcome);
    if (!idle && pp && ui_battle_input_on(ui, ui->drawn)) ui_add_hit(ui, x, y, w, h, id);
}

static void sk_action(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, int id, int x, int y, int w, int h, bool cursor, bool idle) {
    const bool on = cursor || ui->pressedId == id;
    const uint32_t ink = idle && !on ? PD_MUTED : pd_chip_text(on), shadow = idle && !on ? PD_MUTED_SHADOW : pd_chip_shadow(on);
    const int num = sk_size().num;
    pd_chip_face(c, x, y, w, h, on);
    if (id == HIT_BATTLE_BALL) {
        char count[12];
        snprintf(count, sizeof count, "x%d", ui->lastBallCount);
        const int q = x + (w - 27 - pd_text_sized_width(count, num, 8)) / 2;
        if (!pd_draw_item_icon(c, g, ui->lastBallItem, q - 4, y + (h - PD_ICON) / 2 + 4, idle)) ui_ball(c, q + 7, y + h / 2 - 5, true);
        sk_text(c, q + 27, y, h, w, count, ink, shadow, num);
    } else {
        const char* label = id == HIT_BATTLE_BAG ? "BAG" : id == HIT_BATTLE_RUN ? "RUN" : id == HIT_BATTLE_UNDO ? "UNDO" : "BACK";
        sk_text_mid(c, x + 4, y, w - 8, h, pd_tr(label), ink, shadow, num);
    }
    if (!idle) ui_add_hit(ui, x, y, w, h, id);
}

static void sk_fight(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, bool fresh) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38, input = ui_battle_input_on(ui, s), busy = ui->battleInput && pd_binput_busy(ui->battleInput);
    const bool hints = ui_battle_hints_on(ui), focused = !ui->barFocus && !ui->pageStrip;
    const bool idle = input && (busy || (s->battleState != PD_BATTLE_ACTION && s->battleState != PD_BATTLE_MOVE));
    const struct pd_battle_mon *youB = &s->battlers[PD_POS_PLAYER_LEFT], *foeB = &s->battlers[PD_POS_OPPONENT_LEFT];
    const struct mon_view you = from_battler(youB), foe = from_battler(foeB);
    const int x = MARGIN, w = c->w - 2 * MARGIN, cw = (w - z.gap) / 2, headH = big ? 48 : 40, actionH = big ? 38 : 32;
    char name[40];
    struct ui_coach coach;
    ui_coach_numbers(ui, d->game, s, &coach);
    if (coach.line[0]) {
        y += ui_coach_line(c, x, y, w, coach.line) + z.gap;
    } else {
        sk_battler(c, d, x, y, cw, headH, &you, sk_out_name(d, s, youB, name, sizeof name));
        if (foeB->species) sk_battler(c, d, x + cw + z.gap, y, w - cw - z.gap, headH, &foe, species_name(d, foe.species, name, sizeof name));
        y += headH + z.gap;
    }

    skFight.actionCount = 0;
    if (input && (s->battleState == PD_BATTLE_MOVE || s->battleState == PD_BATTLE_BAG_OPEN || s->battleState == PD_BATTLE_PARTY_OPEN)) {
        skFight.actions[skFight.actionCount++] = HIT_BATTLE_CANCEL;
    } else if (input) {
        skFight.actions[skFight.actionCount++] = HIT_BATTLE_BAG;
        if (ui->lastBallItem > 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_BALL;
        if (ui->undoTurns > 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_UNDO;
        skFight.actions[skFight.actionCount++] = HIT_BATTLE_RUN;
    }
    struct move_numbers n;
    memset(&n, 0, sizeof n);
    n.best = -1;
    if (hints && foeB->species) work_numbers(&n, d->game, youB, foeB, NULL);
    for (int i = 0; i < PD_NUM_MOVES; i++) skFight.move[i] = youB->moves[i] > 0;
    if (fresh) ui->battleCursor = n.best > 0 ? n.best : 0;
    if (ui->battleCursor >= PD_NUM_MOVES + skFight.actionCount) ui->battleCursor = PD_NUM_MOVES + skFight.actionCount - 1;
    if (ui->battleCursor < 0 || (ui->battleCursor < PD_NUM_MOVES && !skFight.move[ui->battleCursor])) ui->battleCursor = 0;

    const int bottom = c->h - (skFight.actionCount ? actionH + z.gap : 0), ch = (bottom - y - z.gap) / 2;
    for (int i = 0; i < PD_NUM_MOVES; i++) {
        const int mx = x + i % 2 * (cw + z.gap), my = y + i / 2 * (ch + z.gap), mw = i % 2 ? w - cw - z.gap : cw;
        char worth[40] = "";
        if (skFight.move[i]) sk_move_worth(d, worth, sizeof worth, youB->moves[i], youB->pp[i], hints, foeB->species ? &foe : NULL, n.has[i] ? &n.range[i] : NULL);
        sk_move_card(ui, c, d, i, mx, my, mw, ch, youB->moves[i], youB->pp[i], focused && ui->battleCursor == i, idle, worth, n.best == i, coach.out[i]);
        if (ui->hiddenMenuCursor == 4 + i) sk_ring(c, mx, my, mw, ch);
    }
    const int count = skFight.actionCount, aw = count ? (w - z.gap * (count - 1)) / count : 0, ay = c->h - actionH;
    for (int i = 0; i < count; i++) {
        const int id = skFight.actions[i], ax = x + i * (aw + z.gap), tw = i == count - 1 ? x + w - ax : aw;
        const bool off = busy || (id != HIT_BATTLE_UNDO && id != HIT_BATTLE_CANCEL && s->battleState != PD_BATTLE_ACTION);
        sk_action(ui, c, d->game, id, ax, ay, tw, actionH, focused && ui->battleCursor == PD_NUM_MOVES + i, off);
        if ((ui->hiddenMenuCursor == 1 && id == HIT_BATTLE_BAG) || (ui->hiddenMenuCursor == 3 && id == HIT_BATTLE_RUN)) sk_ring(c, ax, ay, tw, actionH);
    }
}

static bool sk_foe_open(const struct pd_ui* ui, int i) { return !pd_spoil_hiding() || (ui->foeSeen >> i & 1) || i == ui->foeShown; }

static void sk_foe_team(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, int h) {
    const int n = s->foeCount, gap = sk_size().gap, w = c->w - 2 * MARGIN, cw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; i++) {
        const int x = MARGIN + i * (cw + gap), tw = i == n - 1 ? MARGIN + w - x : cw;
        const struct pd_mon* m = &s->foes[i];
        pd_chip_face(c, x, y, tw, h, i == ui->foeShown || ui->pressedId == HIT_FOE_SLOT + i);
        if (!(ui->foeSeen >> i & 1) && i != ui->foeShown) ui_ball(c, x + tw / 2 - 5, y + h / 2 - 5, true);
        else draw_icon(d, c, m->species, m->shiny, x + (tw - PD_ICON) / 2, y + (h - PD_ICON) / 2 - 3, m->hp == 0);
        if (sk_foe_open(ui, i)) ui_add_hit(ui, x, y, tw, h, HIT_FOE_SLOT + i);
    }
}

struct sk_chart {
    int type[32], pct[32], count;
};

static void sk_chart(const struct pd_game* g, const struct mon_view* foe, bool weak, struct sk_chart* out) {
    static const int WEAK[] = { 400, 200 }, LESS[] = { 50, 25, 0 };
    const int types = pd_type_count(g);
    out->count = 0;
    for (int k = 0; k < (weak ? 2 : 3); k++)
        for (int t = 0; t < types && out->count < 32; t++) {
            const char* name = pd_type_name(g, t);
            if (!name || !*name || *name == '?' || !strcasecmp(name, "MYSTERY")) continue;
            if (pd_type_multiplier_pct(g, t, foe->type1, foe->type2) != (weak ? WEAK[k] : LESS[k])) continue;
            out->type[out->count] = t;
            out->pct[out->count++] = weak ? WEAK[k] : LESS[k];
        }
}

static int sk_chart_lines(struct pd_canvas* c, const struct sk_chart* t, int x, int y, int w, int line) {
    int lines = 0, cx = x;
    for (int i = 0; i < t->count; i++) {
        const int tw = ui_type_badge(NULL, 0, 0, t->type[i]);
        const bool first = !i || t->pct[i] != t->pct[i - 1];
        if (first || cx + tw > x + w - 32) {
            lines++;
            cx = x;
        }
        if (c) {
            const int ty = y + (lines - 1) * line;
            if (first) sk_text_right(c, x + w, ty - 2, 16, 32, multiplier(t->pct[i]), t->pct[i] > 100 ? SK_GOOD : PD_MUTED, PD_MUTED_SHADOW, 8);
            ui_type_badge(c, cx, ty, t->type[i]);
        }
        cx += tw + 4;
    }
    return lines ? lines : 1;
}

static void sk_foe(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y) {
    static uint32_t sprite[PD_SPRITE * PD_SPRITE];
    static int loaded = -1;
    static uint32_t loadedRom;
    static bool loadedOk;
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38, hints = ui_battle_hints_on(ui);
    const char* state;
    const struct pd_mon* party = shown_foe(ui, s, &state);
    const struct mon_view foe = party ? from_party(d, party) : from_battler(&s->battlers[PD_POS_OPPONENT_LEFT]);
    int bottom = c->h;
    if (s->foeCount > 1) {
        const int th = big ? 38 : 34;
        sk_foe_team(ui, c, d, s, c->h - th, th);
        bottom -= th + z.gap;
    }
    const int h = bottom - y, full = c->w - 2 * MARGIN, lw = hints ? (big ? 186 : 134) : full, x = MARGIN;
    pd_list_box(c, x, y, lw, h);
    if (!foe.species) {
        sk_text_mid(c, x, y, lw, h, pd_tr("NO FOE"), PD_MUTED, PD_MUTED_SHADOW, 8);
        return;
    }
    if (loaded != foe.species || loadedRom != pd_rom_id(d->game)) {
        loadedOk = pd_dex_sprite(d->game, foe.species, sprite);
        loaded = foe.species;
        loadedRom = pd_rom_id(d->game);
    }
    const int nameH = big ? 21 : 19, lvH = big ? 19 : 17, typeH = big ? 21 : 18, rest = nameH + lvH + typeH + 7 + 16;
    const int size = h - rest >= 104 ? 96 : h - rest >= 68 ? 64 : 48;
    char text[48];
    int at = y + (h - size - rest) / 2;
    if (loadedOk) sk_picture(c, x + (lw - size) / 2, at, size, sprite, PD_SPRITE);
    else draw_icon(d, c, foe.species, foe.shiny, x + (lw - PD_ICON) / 2, at + (size - PD_ICON) / 2, foe.hp == 0);
    if (caught_species(d, s, foe.species)) ui_ball(c, x + lw - 24, y + 14, true);
    at += size;
    sk_text_mid(c, x + 8, at, lw - 16, 20, species_name(d, foe.species, text, sizeof text), foe.shiny ? SHINY_FRAME : PD_LABEL, PD_LABEL_SHADOW, z.title);
    at += nameH;
    if (*state) snprintf(text, sizeof text, "Lv %d  %s", foe.level, pd_tr(state));
    else snprintf(text, sizeof text, "Lv %d", foe.level);
    const char* status = pd_status_label(foe.status);
    const int statusW = *status ? ui_game_tag(NULL, 0, 0, status, 0, 0, 0) + 5 : 0, lvW = sk_text_width(text, 8, lw - 16 - statusW);
    const int lx = x + (lw - lvW - statusW) / 2;
    sk_text(c, lx, at, 16, lw - 16 - statusW, text, PD_MUTED, PD_MUTED_SHADOW, 8);
    if (statusW) ui_status_badge(c, lx + lvW + 5, at + 2, foe.status);
    at += lvH;
    if (foe.type1 != PD_TYPE_NONE) {
        const bool two = foe.type2 != PD_TYPE_NONE && foe.type2 != foe.type1;
        const int w1 = ui_type_badge(NULL, 0, 0, foe.type1), w2 = two ? ui_type_badge(NULL, 0, 0, foe.type2) + 4 : 0, tx = x + (lw - w1 - w2) / 2;
        ui_type_badge(c, tx, at, foe.type1);
        if (two) ui_type_badge(c, tx + w1 + 4, at, foe.type2);
    }
    at += typeH;
    const int barW = lw - 32 < 160 ? lw - 32 : 160;
    sk_battle_bar(c, x + (lw - barW) / 2, at, barW, foe.hp, foe.maxHp);
    snprintf(text, sizeof text, "%d / %d", foe.hp, foe.maxHp);
    sk_text_mid(c, x, at + 7, lw, 16, text, PD_LABEL, PD_LABEL_SHADOW, 8);
    if (!hints) return;

    const int rx = x + lw + z.gap, rw = x + full - rx, line = 16, headH = big ? 24 : 20, pad = big ? 10 : 7, side = big ? 14 : 9, inner = rw - 2 * side;
    struct sk_chart chart[2];
    int need[2];
    for (int i = 0; i < 2; i++) {
        sk_chart(d->game, &foe, !i, &chart[i]);
        need[i] = 2 * pad + headH + sk_chart_lines(NULL, &chart[i], 0, 0, inner, line) * line - 4;
    }
    int first = (h - z.gap) / 2;
    if (need[1] > h - z.gap - first) first = h - z.gap - need[1];
    if (need[0] > first) first = need[0];
    for (int i = 0; i < 2; i++) {
        const int by = i ? y + first + z.gap : y, bh = i ? bottom - by : first, ty = by + (bh - need[i]) / 2 + pad;
        pd_list_box(c, rx, by, rw, bh);
        pd_clip(c, rx, by, rw, bh);
        sk_text(c, rx + side, ty, 16, inner, pd_tr(i ? "RESISTS" : "WEAK TO"), PD_LABEL, PD_LABEL_SHADOW, z.num);
        if (chart[i].count) sk_chart_lines(c, &chart[i], rx + side, ty + headH, inner, line);
        else sk_text(c, rx + side, ty + headH - 2, 16, inner, pd_tr("NOTHING"), PD_MUTED, PD_MUTED_SHADOW, 8);
        pd_unclip(c);
    }
}

static int sk_rank_cmp(const struct pd_bn_rank* a, const struct pd_bn_rank* b) {
    if (a->tier == b->tier && a->hits != b->hits) return a->hits > b->hits ? -1 : 1;
    return pd_bn_rank_cmp(a, b);
}

static int sk_match_order(const void* a, const void* b) {
    const struct sk_match *x = a, *y = b;
    if (x->group != y->group) return x->group - y->group;
    if (x->group == SK_ABLE) {
        if (x->rank.valid && y->rank.valid) {
            const int cmp = sk_rank_cmp(&y->rank, &x->rank);
            if (cmp) return cmp;
        }
        if (x->score != y->score) return y->score - x->score;
    }
    return x->slot - y->slot;
}

static int sk_matches(const struct battle_data* d, const struct pd_snapshot* s, const struct mon_view* foe, const struct pd_mon* coming, bool hints,
                      struct sk_match out[PD_PARTY_SIZE]) {
    struct pd_bn_mon target;
    memset(&target, 0, sizeof target);
    if (coming) pd_bn_from_party(d->game, &target, coming);
    else pd_bn_from_battler(d->game, &target, &s->battlers[PD_POS_OPPONENT_LEFT]);
    if (pd_spoil_hiding()) memset(target.moves, 0, sizeof target.moves);
    struct pick picks[PD_PARTY_SIZE];
    const int ranked = foe->species ? rank(d, s, foe, picks) : 0;
    bool taken = false;
    int n = 0;
    for (int i = 0; i < s->partyCount && i < PD_PARTY_SIZE; i++) {
        const struct pd_mon* m = &s->party[i];
        struct sk_match* row = &out[n++];
        memset(row, 0, sizeof *row);
        row->slot = i;
        row->group = m->egg ? SK_EGG : m->hp <= 0 ? SK_FAINTED : SK_HARMLESS;
        if (row->group != SK_HARMLESS) continue;
        const bool isOut = !taken && is_out(m, s);
        taken |= isOut;
        for (int k = 0; k < ranked; k++)
            if (picks[k].mon == m) row->group = SK_ABLE, row->move = picks[k].move, row->pct = picks[k].pct, row->score = picks[k].score;
        struct pd_bn_mon mine;
        bool stats = foe->species && target.hasStats;
        if (isOut) pd_bn_from_battler(d->game, &mine, &s->battlers[PD_POS_PLAYER_LEFT]);
        else stats = pd_bn_from_party(d->game, &mine, m) && stats;
        if (stats && mine.hasStats) {
            int best = pd_bn_best_move(d->game, &mine, &target);
            if (best < 0) best = pd_bn_hardest_hit(d->game, &mine, &target, &row->range);
            row->has = best >= 0 && pd_bn_damage(d->game, &mine, &target, mine.moves[best], &row->range);
            if (row->has) {
                row->group = SK_ABLE;
                row->move = mine.moves[best];
                row->pct = pd_type_multiplier_pct(d->game, move_type(d, row->move), foe->type1, foe->type2);
                row->rank = pd_bn_switch_rank(d->game, &mine, &target, isOut);
            }
        }
        if (isOut) row->group = SK_OUT;
        else if (!hints) row->group = SK_ABLE, row->score = 0, row->rank.valid = false;
    }
    qsort(out, n, sizeof *out, sk_match_order);
    return n;
}

static int sk_best_row(const struct sk_match* rows, int n) {
    int next = 0;
    while (next < n && rows[next].group == SK_OUT) next++;
    const bool bench = next < n && rows[next].group == SK_ABLE && rows[next].move;
    if (!next) return bench ? 0 : -1;
    if (!bench) return rows[0].move ? 0 : -1;
    if (!rows[0].move) return next;
    if (rows[0].rank.valid && rows[next].rank.valid)
        return rows[next].rank.tier >= 2 && sk_rank_cmp(&rows[next].rank, &rows[0].rank) > 0 ? next : 0;
    return rows[next].score > rows[0].score ? next : 0;
}

static void sk_switch(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, bool fresh) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38, input = ui_battle_input_on(ui, s), hints = ui_battle_hints_on(ui);
    const bool ready = input && !pd_binput_busy(ui->battleInput) && (s->battleState == PD_BATTLE_ACTION || s->battleState == PD_BATTLE_PARTY_OPEN);
    const bool direct = input && pd_binput_can_switch(ui->battleInput);
    const struct pd_mon* coming = s->foeNext >= 0 && s->foeNext < s->foeCount && s->foeNext != s->foeActive ? &s->foes[s->foeNext] : NULL;
    const struct mon_view foe = coming ? from_party(d, coming) : from_battler(&s->battlers[PD_POS_OPPONENT_LEFT]);
    struct sk_match rows[PD_PARTY_SIZE];
    const int n = sk_matches(d, s, &foe, coming, hints, rows), best = hints ? sk_best_row(rows, n) : -1;
    int start = 0;
    while (start < n - 1 && rows[start].group == SK_OUT) start++;
    if (fresh) ui->battlePick = start;
    if (ui->battlePick >= n) ui->battlePick = n - 1;
    if (ui->battlePick < 0) ui->battlePick = 0;
    skFight.rowCount = n;
    const int h = c->h - y, f = pd_list_box(c, MARGIN, y, c->w - 2 * MARGIN, h), x = MARGIN + f, w = c->w - 2 * MARGIN - 2 * f;
    int rh = n ? (h - 2 * f) / n : h;
    const int most = big ? 56 : 46;
    if (rh > most) rh = most;
    const int pitch = rh >= 40 ? 20 : rh >= 36 ? 17 : 14, half = w / 2;
    const bool focused = !ui->barFocus && !ui->pageStrip;
    for (int i = 0; i < n; i++) {
        const struct sk_match* r = &rows[i];
        const struct pd_mon* m = &s->party[r->slot];
        const bool out = r->group == SK_OUT, gone = r->group >= SK_FAINTED;
        const int cy = y + f + i * rh, id = direct ? HIT_SLOT + r->slot : HIT_BATTLE_POKEMON;
        const bool can = ready && !gone && !is_out(m, s), on = focused && ui->battlePick == i;
        const bool pressed = can && direct && ui->pressedId == id;
        const struct sk_ink ink = sk_row_face(c, x, cy, w, rh, on || pressed, true);
        const uint32_t name = gone ? ink.muted : ink.text, nameShadow = gone ? ink.mutedShadow : ink.shadow;
        const int top = cy + (rh - pitch) / 2 - 9, low = top + pitch, tx = x + 50, right = x + w - 12, mx = x + half + 12;
        char text[48], buf[40];
        skFight.rows[i] = can ? id : 0;
        if (out) pd_fill(c, x, cy, 3, rh - 1, SK_ACCENT);
        pd_clip(c, x, cy, w, rh - 1);
        draw_icon(d, c, m->species, m->shiny, x + 8, cy + (rh - PD_ICON) / 2 - 3, gone);
        const struct pd_battle_mon* b = &s->battlers[PD_POS_PLAYER_LEFT];
        const int hp = out ? b->hp : m->hp, maxHp = out ? b->maxHp : m->maxHp;
        const uint32_t ail = out ? b->status : m->status;
        snprintf(text, sizeof text, "Lv %d", m->level);
        const int lvW = m->egg ? 0 : pd_text_sized_width(text, 8, 8);
        if (lvW) sk_text_right(c, x + half - 8, top, 18, lvW, text, ink.muted, ink.mutedShadow, 8);
        sk_text(c, tx, top, 18, x + half - 8 - lvW - 6 - tx, *m->nickname ? m->nickname : species_name(d, m->species, buf, sizeof buf), name, nameShadow, z.num);
        if (!m->egg) {
            const char* status = pd_status_label(ail);
            const int statusW = *status && !gone ? ui_game_tag(NULL, 0, 0, status, 0, 0, 0) + 5 : 0;
            sk_battle_bar(c, tx, low + 6, half - 58 - statusW, hp, maxHp);
            if (statusW) ui_status_badge(c, x + half - 8 - statusW + 5, low + 3, ail);
        }
        if (r->group == SK_FAINTED) sk_text(c, mx, cy, rh, right - mx, pd_tr("FAINTED"), ink.muted, ink.mutedShadow, 8);
        else if (r->group != SK_EGG && hints && !r->move) sk_text(c, mx, cy, rh, right - mx, "-", ink.muted, ink.mutedShadow, 8);
        else if (r->group != SK_EGG && hints) {
            sk_move_worth(d, text, sizeof text, r->move, 1, true, &foe, r->has ? &r->range : NULL);
            const int worthW = r->has ? sk_text_width(text, z.num, 80) : 0;
            if (worthW) sk_text_right(c, right, top, 18, 80, text, ink.text, ink.shadow, z.num);
            sk_text(c, mx, top, 18, right - worthW - 6 - mx, move_name(d, r->move, buf, sizeof buf), ink.text, ink.shadow, z.num);
            const int bx = mx + ui_type_badge(c, mx, low + 3, move_type(d, r->move)) + 5;
            if (i == best) sk_best(c, bx, low + 2);
            sk_text_right(c, right, low + 1, 16, 32, multiplier(r->pct), r->pct > 100 && !on && !pressed ? SK_GOOD : ink.muted, ink.mutedShadow, 8);
        }
        pd_unclip(c);
        if (can) ui_add_hit(ui, x, cy, w, rh, id);
    }
}

static void sk_battle(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s) {
    static const char* const LABEL[] = { "FIGHT", "FOE", "SWITCH" };
    const char* labels[3];
    int ids[3], open = 0;
    const bool sendIn = ui_battle_input_on(ui, s) && s->battleState == PD_BATTLE_PARTY_OPEN && pd_binput_can_switch(ui->battleInput);
    if (sendIn != ui->battleSendIn) ui->battleTab = sendIn ? SK_SWITCH : SK_FIGHT;
    ui->battleSendIn = sendIn;
    if (ui->battleTab == SK_FOE && !ui_battle_info_on(ui)) ui->battleTab = SK_FIGHT;
    skFight.tabCount = 0;
    for (int i = 0; i < 3; i++) {
        if (i == SK_FOE && !ui_battle_info_on(ui)) continue;
        if (i == ui->battleTab) open = skFight.tabCount;
        labels[skFight.tabCount] = pd_tr(LABEL[i]);
        ids[skFight.tabCount] = HIT_BATTLE_TAB + i;
        skFight.tabs[skFight.tabCount++] = i;
    }
    ui->battleWide = true;
    const bool fresh = ui->pageTab != (int) ui->tab + 64 * (ui->battleTab + 1);
    const int strip = ui->pageStrip;
    sk_enter_page(ui, ui->battleTab + 1);
    if (strip && ui->battleOnStrip) ui->pageStrip = 1 + open;
    ui->battleOnStrip = ui->pageStrip > 0;
    int cursor = ui->barFocus ? -1 : ui->pageStrip - 1;
    if (ui->hiddenMenuCursor == 0) cursor = 0;
    if (ui->hiddenMenuCursor == 2) cursor = skFight.tabCount - 1;
    sk_strip(ui, c, MARGIN, CONTENT_Y, c->w - 2 * MARGIN, labels, ids, skFight.tabCount, open, cursor);
    const int y = CONTENT_Y + sk_size().strip + sk_size().gap;
    if (ui->battleTab == SK_FOE) sk_foe(ui, c, d, s, y);
    else if (ui->battleTab == SK_SWITCH) sk_switch(ui, c, d, s, y, fresh);
    else sk_fight(ui, c, d, s, y, fresh);
}

static int sk_battle_at(const struct pd_ui* ui) {
    for (int i = 0; i < skFight.tabCount; i++)
        if (skFight.tabs[i] == ui->battleTab) return i;
    return 0;
}

static void sk_battle_open(struct pd_ui* ui, int tab) {
    ui->battleTab = tab;
    ui->pageTab = -1;
}

void ui_battle_start(struct pd_ui* ui) {
    const int view = ui->settings && ui_battle_info_on(ui) ? ui->settings->battleView : 0;
    sk_battle_open(ui, view == 1 ? SK_FOE : view == 2 ? SK_SWITCH : SK_FIGHT);
    ui->pageStrip = 0;
    ui->battleSendIn = ui->battleOnStrip = false;
}

bool pd_ui_battle_open(struct pd_ui* ui) {
    if (ui->tab != PD_TAB_BATTLE || !ui->battleOnBar || ui->overlay != PD_OVERLAY_NONE) return false;
    ui_battle_start(ui);
    ui->barFocus = false;
    return true;
}

bool ui_battle_step(struct pd_ui* ui, int dir) {
    if (!ui->battleWide || skFight.tabCount < 2) return false;
    ui->barFocus = false;
    ui->pageStrip = 0;
    ui->battleOnStrip = false;
    sk_battle_open(ui, skFight.tabs[(sk_battle_at(ui) + skFight.tabCount + dir) % skFight.tabCount]);
    return true;
}

static bool sk_fight_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    const int at = ui->battleCursor, n = skFight.actionCount;
    if (accept) {
        const int id = at < PD_NUM_MOVES ? HIT_BATTLE_MOVE + at : skFight.actions[at - PD_NUM_MOVES];
        for (int i = 0; i < ui->hitCount; i++)
            if (ui->hits[i].id == id) {
                ui_press(ui, id);
                break;
            }
        return true;
    }
    if (at >= PD_NUM_MOVES) {
        const int to = at - PD_NUM_MOVES + dx;
        if (dy > 0) return false;
        if (dy < 0) {
            const int right = 2 * (at - PD_NUM_MOVES) >= n ? 1 : 0;
            ui->battleCursor = skFight.move[2 + right] ? 2 + right : skFight.move[2] ? 2 : skFight.move[right] ? right : 0;
        } else if (to >= 0 && to < n) ui->battleCursor = PD_NUM_MOVES + to;
        return true;
    }
    if (dy < 0) {
        if (at < 2) ui->pageStrip = 1 + sk_battle_at(ui), ui->battleOnStrip = true;
        else ui->battleCursor = at - 2;
    } else if (dy > 0) {
        if (at < 2 && skFight.move[at + 2]) ui->battleCursor = at + 2;
        else if (at < 2 && skFight.move[2]) ui->battleCursor = 2;
        else if (n) ui->battleCursor = PD_NUM_MOVES + (at % 2 ? n - 1 : 0);
        else return false;
    } else if (dx && (at % 2 ? dx < 0 : dx > 0) && skFight.move[at ^ 1]) ui->battleCursor = at ^ 1;
    return true;
}

bool pd_ui_battle_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    if (ui->pageStrip) {
        const int to = sk_battle_at(ui) + dx;
        if (accept || dy > 0) ui->pageStrip = 0, ui->battleOnStrip = false;
        else if (dx && to >= 0 && to < skFight.tabCount) ui->battleTab = skFight.tabs[to];
        return true;
    }
    if (ui->battleTab == SK_FIGHT) return sk_fight_control(ui, dx, dy, accept);
    if (ui->battleTab == SK_FOE) {
        const struct pd_snapshot* s = ui->drawn;
        if (dy > 0) return false;
        if (dy < 0) ui->pageStrip = 1 + sk_battle_at(ui), ui->battleOnStrip = true;
        for (int i = ui->foeShown + dx; dx && s && s->foeCount > 1 && i >= 0 && i < s->foeCount; i += dx)
            if (sk_foe_open(ui, i)) {
                ui_press(ui, HIT_FOE_SLOT + i);
                break;
            }
        return true;
    }
    if (accept) {
        if (ui->battlePick < skFight.rowCount && skFight.rows[ui->battlePick]) ui_press(ui, skFight.rows[ui->battlePick]);
        return true;
    }
    if (dy > 0 && ui->battlePick >= skFight.rowCount - 1) return false;
    if (dy < 0 && !ui->battlePick) ui->pageStrip = 1 + sk_battle_at(ui), ui->battleOnStrip = true;
    else ui->battlePick += dy;
    return true;
}
