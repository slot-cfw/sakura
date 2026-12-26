enum { SK_FIGHT, SK_FOE, SK_SWITCH };
enum { SK_OUT, SK_ABLE, SK_HARMLESS, SK_FAINTED, SK_EGG };

#define SK_ACCENT 0xFF7331
#define SK_GOOD 0x58C878

struct sk_match {
    int slot, group, move, power, pct, score, foe;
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

static bool sk_battle_input(const struct pd_ui* ui, const struct pd_snapshot* s) {
    return ui->battleInput && pd_binput_available(ui->battleInput) && (!s || !s->isDouble || ui->battleInput->driver || ui->battleInput->targetCursor);
}

static bool sk_battle_shown(const struct pd_ui* ui, const struct pd_canvas* c, const struct pd_game* g) {
    return sk_fits(c) && !ui->battleSource && !ui_gen5_style(ui, g);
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
    snprintf(text, sizeof text, "%d / %d", m->hp, m->maxHp);
    const int tx = x + 44, right = x + w - 10, need = pd_text_sized_width(text, 8, 8) + 8, least = big ? 58 : 50, hpW = need > least ? need : least;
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
    if (!idle && pp && !ui->battleAiming && sk_battle_input(ui, ui->drawn)) ui_add_hit(ui, x, y, w, h, id);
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

static const struct pd_battle_mon* sk_alive(const struct pd_snapshot* s, int pos) {
    const struct pd_battle_mon* b = &s->battlers[pos];
    return b->species && b->hp > 0 ? b : NULL;
}

static int sk_foe_pos(int side) { return side ? 1 : 3; }

static int sk_asked(const struct pd_ui* ui, const struct pd_snapshot* s) {
    if (!s->isDouble) return PD_POS_PLAYER_LEFT;
    const bool right = s->battleState >= PD_BATTLE_ACTION ? s->asksRight : ui->battleAsked == 2;
    return sk_alive(s, 2) && (right || !sk_alive(s, 0)) ? 2 : 0;
}

static bool sk_spreads(const struct pd_game* g, int move) {
    static const short SPREAD[] = { 13, 51, 57, 59, 75, 129, 145, 157, 181, 196, 239, 257, 284, 304, 314, 323, 330 };
    if (g->cfg && g->cfg->text && g->cfg->text->moves) return false;
    for (size_t i = 0; i < sizeof SPREAD / sizeof *SPREAD; i++)
        if (SPREAD[i] == move) return true;
    return false;
}

static bool sk_pair_damage(const struct battle_data* d, const struct pd_snapshot* s, const struct pd_bn_mon* you, const struct pd_bn_mon* foe, int i,
                           struct pd_bn_range* out) {
    if (!you->hasStats || !foe->hasStats || you->moves[i] <= 0 || you->pp[i] <= 0) return false;
    struct pd_bn_mon user = *you;
    if (sk_alive(s, 1) && sk_alive(s, 3) && sk_spreads(d->game, user.moves[i])) user.stats[0] /= 2, user.stats[3] /= 2;
    return pd_bn_damage(d->game, &user, foe, user.moves[i], out);
}

static int sk_worth(const struct pd_bn_range* r) {
    if (r->maxPct <= 0) return 0;
    return (r->knocksOut ? 100000 : r->mayKnockOut ? 1000 : 0) + r->minPct + r->maxPct;
}

static const char* sk_nickname(const struct battle_data* d, const struct pd_snapshot* s, const struct pd_battle_mon* b, char* buf, size_t len) {
    for (int i = 0; i < s->partyCount; i++) {
        const struct pd_mon* m = &s->party[i];
        if (m->species == b->species && m->level == b->level && m->maxHp == b->maxHp && *m->nickname) return m->nickname;
    }
    return species_name(d, b->species, buf, len);
}

static void sk_own_card(struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int x, int y, int w, int h, int pos, bool asked) {
    const struct pd_battle_mon* b = &s->battlers[pos];
    const bool gone = b->hp <= 0, big = sk_size().strip >= 38;
    char text[40];
    pd_chip_face(c, x, y, w, h, false);
    if (!b->species) return;
    if (asked) pd_fill(c, x + 3, y + 5, 3, h - 10, SK_ACCENT);
    snprintf(text, sizeof text, "%d / %d", b->hp, b->maxHp);
    const int left = x + 12, right = x + w - 10, need = pd_text_sized_width(text, 8, 8) + 8, least = big ? 54 : 46, hpW = need > least ? need : least, nameW = big ? 78 : 58;
    const uint32_t ink = gone || !asked ? PD_MUTED : pd_chip_text(false), shadow = gone || !asked ? PD_MUTED_SHADOW : pd_chip_shadow(false);
    sk_text(c, left, y, h, nameW, sk_nickname(d, s, b, text, sizeof text), ink, shadow, big ? 9 : 8);
    const char* status = pd_status_label(b->status);
    const int statusW = *status && !gone ? ui_game_tag(NULL, 0, 0, status, 0, 0, 0) + 4 : 0, bx = left + nameW + 6;
    if (statusW) ui_status_badge(c, bx, y + h / 2 - 5, b->status);
    sk_battle_bar(c, bx + statusW, y + h / 2 - 3, right - hpW - bx - statusW, b->hp, b->maxHp);
    snprintf(text, sizeof text, "%d / %d", b->hp, b->maxHp);
    sk_text_right(c, right, y, h, hpW - 4, text, ink, shadow, 8);
}

static void sk_pair_move(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, int i, int x, int y, int w, int h,
                         const struct pd_battle_mon* you, bool cursor, bool idle, char worth[2][40], int best) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38;
    const int move = you->moves[i], pp = you->pp[i], id = HIT_BATTLE_MOVE + i;
    if (!move) {
        pd_fill(c, x, y, w, h, pd_mix(pd_style ? pd_style->well : PD_LIST_FILL, PD_DIVIDER, 80));
        sk_text_mid(c, x, y, w, h, "-", PD_MUTED, PD_MUTED_SHADOW, 9);
        return;
    }
    const bool on = cursor || ui->pressedId == id;
    char text[40];
    pd_chip_face(c, x, y, w, h, on);
    const uint32_t soft = on ? pd_chip_text(true) : PD_MUTED, softShadow = on ? pd_chip_shadow(true) : PD_MUTED_SHADOW;
    const uint32_t ink = idle || !pp ? soft : pd_chip_text(on), shadow = idle || !pp ? softShadow : pd_chip_shadow(on);
    const int left = x + 12, right = x + w - 12, half = h / 2, top = y + (big ? 3 : 1), low = y + half - (big ? 1 : 2);
    snprintf(text, sizeof text, "PP %d", pp);
    const int ppW = pd_text_sized_width(text, 8, 8);
    sk_text(c, right - ppW, top, half, 60, text, soft, softShadow, 8);
    sk_text(c, left, top, half, right - left - ppW - 6, move_name(d, move, text, sizeof text), ink, shadow, z.title);
    const int typeW = ui_type_badge(c, left, low + half / 2 - 6, move_type(d, move)), mx = left + typeW + 6, cw = (right - mx) / 2;
    for (int k = 0; k < 2; k++) {
        if (!*worth[k]) continue;
        const bool pick = best == k;
        const int tw = sk_text_width(worth[k], big ? 9 : 8, cw - 8), bx = mx + k * cw + (cw - tw) / 2;
        if (pick) pd_fill(c, bx - 5, low + half / 2 - 7, tw + 10, 14, 0xE8B030);
        sk_text(c, bx, low + half / 2 - 9, 18, cw, worth[k], pick ? 0x2A1C08 : ink, pick ? 0xF4CC68 : shadow, big ? 9 : 8);
    }
    if (!idle && pp && !ui->battleAiming && sk_battle_input(ui, ui->drawn)) ui_add_hit(ui, x, y, w, h, id);
}

static void sk_pair_fight(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, bool fresh) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38, hints = ui_battle_hints_on(ui), focused = !ui->barFocus && !ui->pageStrip;
    const bool input = sk_battle_input(ui, s), busy = ui->battleInput && pd_binput_busy(ui->battleInput), aiming = ui->battleAiming;
    const bool idle = input && (busy || (s->battleState != PD_BATTLE_ACTION && s->battleState != PD_BATTLE_MOVE));
    const int asked = sk_asked(ui, s), x = MARGIN, w = c->w - 2 * MARGIN, cw = (w - z.gap) / 2, foeH = big ? 46 : 36, ownH = big ? 26 : 20, actionH = big ? 34 : 26;
    const struct pd_battle_mon* you = &s->battlers[asked];
    struct pd_bn_range range[2][PD_NUM_MOVES];
    bool has[2][PD_NUM_MOVES] = { { false } };
    struct pd_bn_mon mine;
    char name[40];
    int bestMove = -1, bestFoe = -1, bestWorth = 0;
    pd_bn_from_battler(d->game, &mine, you);
    for (int k = 0; k < 2 && hints; k++) {
        struct pd_bn_mon target;
        if (!sk_alive(s, sk_foe_pos(k))) continue;
        pd_bn_from_battler(d->game, &target, &s->battlers[sk_foe_pos(k)]);
        for (int i = 0; i < PD_NUM_MOVES; i++) {
            has[k][i] = sk_pair_damage(d, s, &mine, &target, i, &range[k][i]);
            const int worth = has[k][i] ? sk_worth(&range[k][i]) : 0;
            if (worth > bestWorth) bestWorth = worth, bestMove = i, bestFoe = k;
        }
    }
    for (int i = 0; i < PD_NUM_MOVES; i++) skFight.move[i] = you->moves[i] > 0;
    if (fresh) ui->battleCursor = bestMove > 0 ? bestMove : 0;
    const bool started = aiming && ui->battleAim < 0;
    if (started) {
        const int i = ui->battleCursor < PD_NUM_MOVES ? ui->battleCursor : 0;
        ui->battleAim = sk_alive(s, sk_foe_pos(1)) ? 1 : 0;
        if (sk_alive(s, 1) && sk_alive(s, 3) && has[0][i] && has[1][i] && sk_worth(&range[0][i]) > sk_worth(&range[1][i])) ui->battleAim = 0;
    }
    for (int k = 0; k < 2; k++) {
        const int fx = x + k * (cw + z.gap), fw = k ? w - cw - z.gap : cw;
        const struct pd_battle_mon* foe = &s->battlers[sk_foe_pos(k)];
        if (foe->species) {
            const struct mon_view v = from_battler(foe);
            sk_battler(c, d, fx, y, fw, foeH, &v, species_name(d, foe->species, name, sizeof name));
        } else pd_chip_face(c, fx, y, fw, foeH, false);
        if (!aiming || busy || !sk_alive(s, sk_foe_pos(k))) continue;
        if (focused && ui->battleAim == k) sk_ring(c, fx, y, fw, foeH);
        ui_add_hit(ui, fx, y, fw, foeH, HIT_BATTLE_AIM + k);
    }
    y += foeH + z.gap;
    for (int k = 0; k < 2; k++) sk_own_card(c, d, s, x + k * (cw + z.gap), y, k ? w - cw - z.gap : cw, ownH, 2 * k, asked == 2 * k);
    y += ownH + z.gap;
    skFight.actionCount = 0;
    if (input && (aiming || s->battleState == PD_BATTLE_MOVE || (s->battleState == PD_BATTLE_BAG_OPEN && !ui->battleItem) || s->battleState == PD_BATTLE_PARTY_OPEN)) {
        skFight.actions[skFight.actionCount++] = HIT_BATTLE_CANCEL;
    } else if (input) {
        if (!ui->battleBag || ui->hiddenMenuCursor >= 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_BAG;
        if (asked == 2 && !s->isMulti && !ui->battleSpent && sk_alive(s, 0)) skFight.actions[skFight.actionCount++] = HIT_BATTLE_CANCEL;
        if (!s->isTrainer) skFight.actions[skFight.actionCount++] = HIT_BATTLE_RUN;
    }
    if (ui->battleCursor >= PD_NUM_MOVES + skFight.actionCount) ui->battleCursor = PD_NUM_MOVES + skFight.actionCount - 1;
    if (ui->battleCursor < 0 || (ui->battleCursor < PD_NUM_MOVES && !skFight.move[ui->battleCursor])) ui->battleCursor = 0;
    const int bottom = c->h - (skFight.actionCount ? actionH + z.gap : 0), ch = (bottom - y - z.gap) / 2;
    for (int i = 0; i < PD_NUM_MOVES; i++) {
        const int mx = x + i % 2 * (cw + z.gap), my = y + i / 2 * (ch + z.gap), mw = i % 2 ? w - cw - z.gap : cw;
        char worth[2][40] = { "", "" };
        for (int k = 0; k < 2 && skFight.move[i]; k++) {
            if (!sk_alive(s, sk_foe_pos(k))) continue;
            const struct mon_view v = from_battler(&s->battlers[sk_foe_pos(k)]);
            sk_move_worth(d, worth[k], sizeof worth[k], you->moves[i], you->pp[i], hints, &v, has[k][i] ? &range[k][i] : NULL);
        }
        if (*worth[0] && (!you->pp[i] || (!move_power(d, you->moves[i]) && !strcmp(worth[0], worth[1])))) *worth[1] = 0;
        const bool on = ui->battleCursor == i && (focused || aiming);
        sk_pair_move(ui, c, d, i, mx, my, mw, ch, you, on, idle && !(aiming && on), worth, bestMove == i ? bestFoe : -1);
    }
    const int count = skFight.actionCount, aw = count ? (w - z.gap * (count - 1)) / count : 0;
    for (int i = 0; i < count; i++) {
        const int id = skFight.actions[i], ax = x + i * (aw + z.gap);
        const bool on = focused && (aiming ? ui->battleAim == 2 : ui->battleCursor == PD_NUM_MOVES + i);
        sk_action(ui, c, d->game, id, ax, c->h - actionH, i == count - 1 ? x + w - ax : aw, actionH, on, busy || (id != HIT_BATTLE_CANCEL && s->battleState != PD_BATTLE_ACTION));
    }
}

static void sk_fight(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, bool fresh) {
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38, input = sk_battle_input(ui, s), busy = ui->battleInput && pd_binput_busy(ui->battleInput);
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
    if (input && (s->battleState == PD_BATTLE_MOVE || (s->battleState == PD_BATTLE_BAG_OPEN && !ui->battleItem) || s->battleState == PD_BATTLE_PARTY_OPEN)) {
        skFight.actions[skFight.actionCount++] = HIT_BATTLE_CANCEL;
    } else if (input) {
        if (!ui->battleBag || ui->hiddenMenuCursor >= 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_BAG;
        if (ui->lastBallItem > 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_BALL;
        if (ui->undoTurns > 0) skFight.actions[skFight.actionCount++] = HIT_BATTLE_UNDO;
        if (!s->isTrainer) skFight.actions[skFight.actionCount++] = HIT_BATTLE_RUN;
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

static int sk_foe_second(const struct pd_snapshot* s) {
    const struct pd_battle_mon* b = &s->battlers[3];
    if (!s->isDouble || !b->species) return -1;
    if (s->foeCount < 2) return 1;
    for (int i = 0; i < s->foeCount; i++)
        if (i != s->foeActive && s->foes[i].species == b->species && s->foes[i].level == b->level && s->foes[i].maxHp == b->maxHp) return i;
    return -1;
}

static void sk_foe_team(struct pd_ui* ui, struct pd_canvas* c, const struct battle_data* d, const struct pd_snapshot* s, int y, int h) {
    const bool team = s->foeCount > 1;
    const int n = team ? s->foeCount : 2, gap = sk_size().gap, w = c->w - 2 * MARGIN, cw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; i++) {
        const int x = MARGIN + i * (cw + gap), tw = i == n - 1 ? MARGIN + w - x : cw;
        const struct pd_battle_mon* b = &s->battlers[i ? 3 : 1];
        const int species = team ? s->foes[i].species : b->species, hp = team ? s->foes[i].hp : b->hp;
        const bool shiny = team ? s->foes[i].shiny : b->shiny;
        pd_chip_face(c, x, y, tw, h, i == ui->foeShown || ui->pressedId == HIT_FOE_SLOT + i);
        if (team && !(ui->foeSeen >> i & 1) && i != ui->foeShown) ui_ball(c, x + tw / 2 - 5, y + h / 2 - 5, true);
        else draw_icon(d, c, species, shiny, x + (tw - PD_ICON) / 2, y + (h - PD_ICON) / 2 - 3, hp == 0);
        if (s->isDouble && team && (i == s->foeActive || i == sk_foe_second(s))) pd_fill(c, x + 8, y + h - 5, tw - 16, 2, SK_ACCENT);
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

struct sk_facts {
    const struct pd_battle_mon* out;
    const struct pd_mon* party;
    const struct mon_view* foe;
    const struct pd_battle_mon* you;
    bool one, two;
    int level;
};

static int sk_fact(struct pd_canvas* c, int x, int y, int w, const char* label, const char* value) {
    const int lw = pd_text_sized_width(pd_tr(label), 8, 8);
    sk_text(c, x, y, 16, w, pd_tr(label), PD_MUTED, PD_MUTED_SHADOW, 8);
    sk_text(c, x + lw + 6, y, 16, w - lw - 6, value, PD_LABEL, PD_LABEL_SHADOW, 8);
    return 16;
}

static int sk_fact_stats(struct pd_canvas* c, const struct sk_facts* f, int x, int y, int w) {
    static const int ORDER[5] = { 0, 1, 3, 4, 2 }, ORDER1[4] = { 0, 1, 3, 2 };
    static const char* const LABELS[5] = { "ATK", "DEF", "SP.ATK", "SP.DEF", "SPEED" };
    static const char* const LABELS1[4] = { "ATK", "DEF", "SPECIAL", "SPEED" };
    const int n = f->one ? 4 : 5;
    int used = 0;
    char text[12];
    for (int k = 0; k < n; k++) used += pd_text_sized_width(pd_tr(f->one ? LABELS1[k] : LABELS[k]), 8, 8);
    const int spare = w > used ? (w - used) / n : 0;
    for (int k = 0; k < n; k++) {
        const int i = f->one ? ORDER1[k] : ORDER[k], stage = f->out->hasFacts ? f->out->stages[i + 1] : 0;
        const char* const label = pd_tr(f->one ? LABELS1[k] : LABELS[k]);
        const int cw = pd_text_sized_width(label, 8, 8) + spare;
        sk_text(c, x, y, 14, cw, label, PD_MUTED, PD_MUTED_SHADOW, 8);
        snprintf(text, sizeof text, "%d", f->out->stats[i]);
        sk_text(c, x, y + 13, 14, cw, text, PD_LABEL, PD_LABEL_SHADOW, 8);
        if (stage) stage_pill(c, x + pd_text_sized_width(text, 8, 8) + 3, y + 15, stage);
        x += cw;
    }
    return 30;
}

static int sk_fact_moves(struct pd_canvas* c, const struct battle_data* d, const struct sk_facts* f, int x, int y, int w) {
    const int half = (w - 10) / 2;
    int n = 0, left = 0;
    struct pd_bn_mon foe, you;
    bool worked = f->you && f->you->species;
    if (worked && f->out) pd_bn_from_battler(d->game, &foe, f->out);
    else worked = worked && f->party && pd_bn_from_party(d->game, &foe, f->party);
    if (worked) pd_bn_from_battler(d->game, &you, f->you);
    for (int i = 0; i < PD_NUM_MOVES; i++) left += f->foe->moves[i] > 0;
    for (int i = 0; i < PD_NUM_MOVES; i++) {
        const int move = f->foe->moves[i];
        if (move <= 0) continue;
        const int cw = --left || n % 2 ? half : w;
        char name[32], worth[40] = "";
        struct pd_bn_range range;
        const int cx = x + n % 2 * (half + 10), cy = y + n / 2 * 17;
        if (worked && foe.hasStats && you.hasStats && pd_move_power(d->game, move) > 0 && pd_bn_damage(d->game, &foe, &you, move, &range))
            pd_bn_words(worth, sizeof worth, &range, false);
        int ww = *worth ? pd_text_sized_width(worth, 8, 8) : 0;
        const int nw = pd_text_sized_width(move_name(d, move, name, sizeof name), 8, 8);
        if (nw + ww + 14 > cw) ww = 0;
        pd_fill(c, cx, cy + 3, 3, 11, ui_type_color(move_type(d, move)));
        sk_text(c, cx + 8, cy, 17, cw - 8 - (ww ? ww + 6 : 0), name, PD_LABEL, PD_LABEL_SHADOW, 8);
        if (ww) sk_text_right(c, cx + cw, cy, 17, ww, worth, PD_MUTED, PD_MUTED_SHADOW, 8);
        n++;
    }
    return (n + 1) / 2 * 17;
}

static int sk_facts(struct pd_canvas* c, const struct battle_data* d, const struct sk_facts* f, int x, int y, int w) {
    const int top = y;
    char name[40] = "";
    const int item = f->out ? f->out->heldItem : f->party ? f->party->heldItem : 0;
    const char* const held = item ? pd_item_name(d->game, item) : NULL;
    const bool stats = f->out && f->out->stats[0] > 0;
    if (f->out && f->out->hasFacts && !f->two && !f->one) pd_dex_ability_name(d->game, f->out->ability, name, sizeof name);
    if (f->level >= 2 && !f->one && (stats || held)) {
        const char* const value = held && *held ? held : pd_tr("NONE");
        if (*name && w >= 230) {
            sk_fact(c, x, y, w / 2 - 4, "ABILITY", name);
            y += sk_fact(c, x + w / 2 + 5, y, w / 2 - 5, "ITEM", value);
        } else {
            if (*name) y += sk_fact(c, x, y, w, "ABILITY", name);
            y += sk_fact(c, x, y, w, "ITEM", value);
        }
    }
    if (f->level >= 3 && stats) y += sk_fact_stats(c, f, x, y, w);
    if (f->level >= 1) y += sk_fact_moves(c, d, f, x, y, w);
    return y - top;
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
    const int second = sk_foe_second(s);
    if (second >= 0) {
        ui->foeSeen |= 1u << second;
        if (s->foeCount < 2) ui->foeSeen |= 1, ui->foeShown = ui->foeSelected == 1 ? 1 : 0;
        if (ui->foeSelected < 0 && !sk_alive(s, 1)) ui->foeShown = second;
        if (ui->foeShown == second || s->foeCount < 2) party = NULL, state = "";
    }
    const struct mon_view foe = party ? from_party(d, party) : from_battler(&s->battlers[second >= 0 && ui->foeShown == second ? 3 : 1]);
    int bottom = c->h;
    if (s->foeCount > 1 || second >= 0) {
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

    const int rx = x + lw + z.gap, rw = x + full - rx, side = big ? 14 : 9, inner = rw - 2 * side;
    int line = 16, headH = big ? 24 : 20, pad = big ? 10 : 7, need[2];
    struct sk_chart chart[2];
    int lines = 0;
    for (int i = 0; i < 2; i++) {
        sk_chart(d->game, &foe, !i, &chart[i]);
        lines += sk_chart_lines(NULL, &chart[i], 0, 0, inner, line);
    }
    struct sk_facts facts = { party ? NULL : &s->battlers[second >= 0 && ui->foeShown == second ? 3 : 1], party, &foe, &s->battlers[PD_POS_PLAYER_LEFT],
                              d->game->cfg && d->game->cfg->gb && d->game->cfg->gb->gen == 1, d->game->cfg && d->game->cfg->gb, 0 };
    int factsH = 0, room = h - z.gap;
    if (!pd_spoil_hiding() && !d->source) {
        pd_clip(c, 0, 0, 0, 0);
        for (facts.level = 3; facts.level > 0; facts.level--) {
            const int got = sk_facts(c, d, &facts, rx + side, y, inner);
            if (!got) continue;
            factsH = got + 2 * (big ? 7 : 4);
            if (factsH + z.gap + 4 * 5 + 2 * 16 + lines * 13 - 8 <= room) break;
            factsH = 0;
        }
        pd_unclip(c);
    }
    int top = y;
    if (factsH) {
        pd_list_box(c, rx, y, rw, factsH);
        pd_clip(c, rx, y, rw, factsH);
        sk_facts(c, d, &facts, rx + side, y + (big ? 7 : 4), inner);
        pd_unclip(c);
        top += factsH + z.gap;
        room -= factsH + z.gap;
    }
    if (4 * pad + 2 * headH + lines * line - 8 > room) line = 13, headH = 16, pad = 5;
    for (int i = 0; i < 2; i++) {
        need[i] = 2 * pad + headH + sk_chart_lines(NULL, &chart[i], 0, 0, inner, line) * line - 4;
    }
    int first = room / 2;
    if (need[1] > room - first) first = room - need[1];
    if (need[0] > first) first = need[0];
    for (int i = 0; i < 2; i++) {
        const int by = i ? top + first + z.gap : top, bh = i ? bottom - by : first, ty = by + (bh - need[i]) / 2 + pad;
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
                      int pos, struct sk_match out[PD_PARTY_SIZE]) {
    struct pd_bn_mon target;
    memset(&target, 0, sizeof target);
    if (coming) pd_bn_from_party(d->game, &target, coming);
    else pd_bn_from_battler(d->game, &target, &s->battlers[pos]);
    if (pd_spoil_hiding()) memset(target.moves, 0, sizeof target.moves);
    struct pick picks[PD_PARTY_SIZE];
    const int ranked = foe->species ? rank(d, s, foe, picks) : 0;
    bool taken[2] = { false, !s->isDouble };
    int n = 0;
    for (int i = 0; i < s->partyCount && i < PD_PARTY_SIZE; i++) {
        const struct pd_mon* m = &s->party[i];
        struct sk_match* row = &out[n++];
        memset(row, 0, sizeof *row);
        row->slot = i;
        row->foe = pos;
        row->group = m->egg ? SK_EGG : m->hp <= 0 ? SK_FAINTED : SK_HARMLESS;
        if (row->group != SK_HARMLESS) continue;
        int own = -1;
        for (int k = 0; k < 2 && own < 0; k++) {
            const struct pd_battle_mon* b = &s->battlers[2 * k];
            if (!taken[k] && b->species && b->species == m->species && b->level == m->level && b->maxHp == m->maxHp) own = 2 * k, taken[k] = true;
        }
        const bool isOut = own >= 0;
        for (int k = 0; k < ranked; k++)
            if (picks[k].mon == m) row->group = SK_ABLE, row->move = picks[k].move, row->pct = picks[k].pct, row->score = picks[k].score;
        struct pd_bn_mon mine;
        bool stats = foe->species && target.hasStats;
        if (isOut) pd_bn_from_battler(d->game, &mine, &s->battlers[own]);
        else stats = pd_bn_from_party(d->game, &mine, m) && stats;
        if (stats && mine.hasStats) {
            int best = -1;
            for (int k = 0; k < PD_NUM_MOVES && s->isDouble; k++) {
                struct pd_bn_range range;
                if (!sk_pair_damage(d, s, &mine, &target, k, &range) || range.maxPct <= 0) continue;
                if (best < 0 || sk_worth(&range) > sk_worth(&row->range)) best = k, row->range = range;
            }
            if (!s->isDouble) {
                best = pd_bn_best_move(d->game, &mine, &target);
                if (best < 0) best = pd_bn_hardest_hit(d->game, &mine, &target, &row->range);
            }
            row->has = best >= 0 && (s->isDouble || pd_bn_damage(d->game, &mine, &target, mine.moves[best], &row->range));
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

static int sk_pair_cmp(const struct sk_match* a, const struct sk_match* b) {
    if (!a->move || !b->move) return !!a->move - !!b->move;
    if (a->has && b->has) {
        const int x = sk_worth(&a->range), y = sk_worth(&b->range);
        return (x > y) - (x < y);
    }
    return (a->score > b->score) - (a->score < b->score);
}

static int sk_pair_order(const void* a, const void* b) {
    const struct sk_match *x = a, *y = b;
    if (x->group != y->group) return x->group - y->group;
    const int cmp = x->group == SK_ABLE ? sk_pair_cmp(y, x) : 0;
    return cmp ? cmp : x->slot - y->slot;
}

static bool sk_unpickable(const struct pd_ui* ui, const struct pd_snapshot* s, int slot) {
    if (!s->isDouble) return false;
    return (s->isMulti && slot >= PD_PARTY_SIZE / 2) || (ui->battleInput && ui->battleInput->taken && ui->battleInput->taken == s->party[slot].personality);
}

static int sk_pair_best(const struct pd_ui* ui, const struct pd_snapshot* s, const struct sk_match* rows, int n) {
    const struct pd_battle_mon* you = &s->battlers[sk_asked(ui, s)];
    int next = 0, own = -1;
    for (; next < n && (rows[next].group == SK_OUT || sk_unpickable(ui, s, rows[next].slot)); next++) {
        if (rows[next].group != SK_OUT) continue;
        const struct pd_mon* m = &s->party[rows[next].slot];
        if (m->species == you->species && m->level == you->level && m->maxHp == you->maxHp) own = next;
    }
    const bool bench = next < n && rows[next].group == SK_ABLE && rows[next].move;
    if (own < 0) return bench ? next : -1;
    if (!bench) return rows[own].move ? own : -1;
    if (rows[own].has && rows[next].has && sk_worth(&rows[next].range) < 2 * sk_worth(&rows[own].range)) return own;
    return sk_pair_cmp(&rows[next], &rows[own]) > 0 ? next : own;
}

static int sk_pair_matches(const struct battle_data* d, const struct pd_snapshot* s, bool hints, struct sk_match out[PD_PARTY_SIZE]) {
    struct sk_match side[2][PD_PARTY_SIZE];
    int n = 0, sides = 0;
    for (int k = 1; k < 4; k += 2) {
        if (!sk_alive(s, k)) continue;
        const struct mon_view foe = from_battler(&s->battlers[k]);
        n = sk_matches(d, s, &foe, NULL, hints, k, side[sides++]);
    }
    if (!sides) {
        const struct mon_view none = { 0 };
        return sk_matches(d, s, &none, NULL, hints, 1, out);
    }
    for (int i = 0; i < n; i++) {
        out[i] = side[0][i];
        for (int j = 0; sides == 2 && j < n; j++) {
            const struct sk_match* o = &side[1][j];
            if (o->slot != out[i].slot) continue;
            if (sk_pair_cmp(o, &out[i]) > 0) out[i] = *o;
            break;
        }
    }
    qsort(out, n, sizeof *out, sk_pair_order);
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
    const bool big = z.strip >= 38, input = sk_battle_input(ui, s), hints = ui_battle_hints_on(ui);
    const bool ready = input && !pd_binput_busy(ui->battleInput) && (s->battleState == PD_BATTLE_ACTION || s->battleState == PD_BATTLE_PARTY_OPEN);
    const bool direct = input && pd_binput_can_switch(ui->battleInput);
    const struct pd_mon* coming = s->foeNext >= 0 && s->foeNext < s->foeCount && s->foeNext != s->foeActive ? &s->foes[s->foeNext] : NULL;
    const struct mon_view foe = coming ? from_party(d, coming) : from_battler(&s->battlers[PD_POS_OPPONENT_LEFT]);
    struct sk_match rows[PD_PARTY_SIZE];
    const int n = s->isDouble ? sk_pair_matches(d, s, hints, rows) : sk_matches(d, s, &foe, coming, hints, PD_POS_OPPONENT_LEFT, rows);
    const int best = !hints ? -1 : s->isDouble ? sk_pair_best(ui, s, rows, n) : sk_best_row(rows, n);
    int start = 0;
    while (start < n - 1 && (rows[start].group == SK_OUT || sk_unpickable(ui, s, rows[start].slot))) start++;
    if (fresh) ui->battlePick = start;
    if (ui->battlePick >= n) ui->battlePick = n - 1;
    if (ui->battlePick < 0) ui->battlePick = 0;
    skFight.rowCount = n;
    const int h = c->h - y, f = pd_list_box(c, MARGIN, y, c->w - 2 * MARGIN, h), x = MARGIN + f, w = c->w - 2 * MARGIN - 2 * f;
    int rh = n ? (h - 2 * f) / n : h;
    const int most = big ? 56 : 46;
    if (rh > most) rh = most;
    const int pitch = rh >= 40 ? 20 : rh >= 36 ? 17 : 14, half = s->isDouble && !big ? w * 43 / 100 : w / 2;
    const bool focused = !ui->barFocus && !ui->pageStrip;
    for (int i = 0; i < n; i++) {
        const struct sk_match* r = &rows[i];
        const struct pd_mon* m = &s->party[r->slot];
        const bool out = r->group == SK_OUT, gone = r->group >= SK_FAINTED;
        const int cy = y + f + i * rh, id = direct ? HIT_SLOT + r->slot : HIT_BATTLE_POKEMON;
        const bool taken = sk_unpickable(ui, s, r->slot);
        const bool can = ready && !gone && !taken && !is_out(m, s), on = focused && ui->battlePick == i;
        const bool pressed = can && direct && ui->pressedId == id;
        const struct sk_ink ink = sk_row_face_in(c, x, cy, w, rh, 0, on || pressed, true);
        if (!on && !pressed && i < n - 1) pd_fill(c, x + 4, cy + rh - 1, w - 8, 1, PD_DIVIDER);
        const uint32_t name = gone || taken ? ink.muted : ink.text, nameShadow = gone || taken ? ink.mutedShadow : ink.shadow;
        const int top = cy + (rh - pitch) / 2 - 9, low = top + pitch, tx = x + 50, mx = x + half + 12;
        const bool aimed = s->isDouble && hints && r->move && !gone;
        const struct mon_view target = aimed ? from_battler(&s->battlers[r->foe]) : foe;
        const int right = x + w - 12 - (aimed ? 34 : 0);
        char text[48], buf[40];
        skFight.rows[i] = can ? id : 0;
        if (out) pd_fill(c, x, cy, 3, rh - 1, SK_ACCENT);
        pd_clip(c, x, cy, w, rh - 1);
        if (aimed) draw_icon(d, c, target.species, target.shiny, x + w - 40, cy + (rh - PD_ICON) / 2 - 3, false);
        draw_icon(d, c, m->species, m->shiny, x + 8, cy + (rh - PD_ICON) / 2 - 3, gone);
        const struct pd_battle_mon* b = &s->battlers[s->isDouble && s->battlers[2].species == m->species && s->battlers[2].maxHp == m->maxHp ? 2 : 0];
        const int hp = out ? b->hp : m->hp, maxHp = out ? b->maxHp : m->maxHp;
        const uint32_t ail = out ? b->status : m->status;
        snprintf(text, sizeof text, "Lv %d", m->level);
        const int lvW = m->egg || (s->isDouble && !big) ? 0 : pd_text_sized_width(text, 8, 8);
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
            sk_move_worth(d, text, sizeof text, r->move, 1, true, &target, r->has ? &r->range : NULL);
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
    const bool sendIn = sk_battle_input(ui, s) && s->battleState == PD_BATTLE_PARTY_OPEN && pd_binput_can_switch(ui->battleInput);
    if (sendIn != ui->battleSendIn) ui->battleTab = sendIn ? SK_SWITCH : SK_FIGHT;
    ui->battleSendIn = sendIn;
    const int asked = sk_asked(ui, s);
    const bool turned = asked != ui->battleAsked, aiming = s->isDouble && sk_battle_input(ui, s) && s->battleState == PD_BATTLE_TARGET;
    if (s->isDouble && !sendIn && ((turned && ui->battleTab == SK_SWITCH) || (aiming && !ui->battleAiming))) ui->battleTab = SK_FIGHT;
    if (aiming && !ui->battleAiming) ui->battleAim = -1;
    ui->battleAsked = asked;
    ui->battleAiming = aiming;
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
    const bool fresh = turned || ui->pageTab != (int) ui->tab + 64 * (ui->battleTab + 1);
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
    else if (s->isDouble) sk_pair_fight(ui, c, d, s, y, fresh);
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
    ui->battleSendIn = ui->battleOnStrip = ui->battleAiming = ui->battleStay = false;
    ui->battleAsked = 0;
}

void ui_battle_order(struct pd_ui* ui, int id, const struct pd_snapshot* s) {
    ui->battleStay = false;
    if (!s || !s->isDouble || !ui->battleWide) return;
    ui->battleFinal = s->isMulti || !sk_alive(s, 2) || sk_asked(ui, s) == 2;
    const bool slot = id >= HIT_SLOT && id < HIT_SLOT + PD_PARTY_SIZE;
    if (id == HIT_BATTLE_CANCEL) ui->battleFinal = false;
    ui->battleStay = id == HIT_BATTLE_CANCEL || id == HIT_BATTLE_AIM || id == HIT_BATTLE_AIM + 1 || (id >= HIT_BATTLE_MOVE && id < HIT_BATTLE_MOVE + PD_NUM_MOVES) ||
                     (slot && !ui->battleFinal && s->battleState == PD_BATTLE_ACTION);
}

void pd_ui_battle_item(struct pd_ui* ui, const struct pd_snapshot* s) {
    const bool right = sk_asked(ui, s) == 2;
    if (ui->tab != PD_TAB_BATTLE) ui_battle_start(ui);
    ui->tab = PD_TAB_BATTLE;
    ui->bagAct = 0;
    ui->battleFinal = !s->isDouble || s->isMulti || !sk_alive(s, 2) || right;
    ui->battleStay = !ui->battleFinal;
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

static bool sk_aim_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    const struct pd_snapshot* s = ui->drawn;
    const int at = ui->battleAim, left = sk_alive(s, sk_foe_pos(0)) ? 0 : 1, right = sk_alive(s, sk_foe_pos(1)) ? 1 : 0;
    if (accept) ui_press(ui, at == 2 ? HIT_BATTLE_CANCEL : HIT_BATTLE_AIM + at);
    else if (dy > 0 && at == 2) return false;
    else if (dy > 0) ui->battleAim = 2;
    else if (dy < 0 && at < 2) ui->pageStrip = 1 + sk_battle_at(ui), ui->battleOnStrip = true;
    else if (dy < 0) ui->battleAim = left;
    else if (dx && at < 2) ui->battleAim = dx < 0 ? left : right;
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
    if (ui->battleTab == SK_FIGHT && ui->battleAiming && ui->drawn) return sk_aim_control(ui, dx, dy, accept);
    if (ui->battleTab == SK_FIGHT) return sk_fight_control(ui, dx, dy, accept);
    if (ui->battleTab == SK_FOE) {
        const struct pd_snapshot* s = ui->drawn;
        if (dy > 0) return false;
        if (dy < 0) ui->pageStrip = 1 + sk_battle_at(ui), ui->battleOnStrip = true;
        const int foes = !s ? 0 : s->isDouble && s->foeCount < 2 ? 2 : s->foeCount;
        for (int i = ui->foeShown + dx; dx && foes > 1 && i >= 0 && i < foes; i += dx)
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
