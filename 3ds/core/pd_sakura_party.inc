enum { SK_MON_PAGES = 4, SK_MON_ACTIONS = 3 };
enum { SK_MOVES, SK_STATS, SK_LEARN, SK_INFO };

static struct {
    int pages[SK_MON_PAGES], pageCount, actions[SK_MON_ACTIONS], actionCount, moves, rows, prev, next;
    bool scrolls, take;
} skMon;

static const uint32_t* sk_mon_picture(const struct pd_game* g, const struct pd_mon* m) {
    static struct {
        unsigned rom;
        int species;
        bool shiny, ok;
        uint32_t px[PD_SPRITE * PD_SPRITE];
    } kept[PD_PARTY_SIZE + 2];
    static int next;
    const unsigned rom = pd_rom_id(g);
    const int count = (int) (sizeof kept / sizeof *kept);
    for (int i = 0; i < count; i++)
        if (kept[i].species == m->species && kept[i].shiny == m->shiny && kept[i].rom == rom) return kept[i].ok ? kept[i].px : NULL;
    const int at = next;
    next = (next + 1) % count;
    kept[at].rom = rom;
    kept[at].species = m->species;
    kept[at].shiny = m->shiny;
    kept[at].ok = pd_dex_sprite(g, m->species, kept[at].px);
    if (kept[at].ok && m->shiny) pd_shiny_recolor(g, m->species, kept[at].px, PD_SPRITE * PD_SPRITE);
    return kept[at].ok ? kept[at].px : NULL;
}

static void sk_mon_draw(const struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int size) {
    const bool egg = party_egg(ui, m);
    const uint32_t* px = egg || size < PD_SPRITE ? NULL : sk_mon_picture(g, m);
    int from = PD_SPRITE;
    if (!px) {
        px = pd_mon_icon_pixels(g, m->species, m->shiny);
        from = PD_ICON;
        const int icon = size < PD_SPRITE ? PD_ICON : PD_SPRITE;
        x += (size - icon) / 2;
        y += (size - icon) / 2;
        size = icon;
    }
    static uint32_t faint[PD_SPRITE * PD_SPRITE];
    if (px && !egg && !m->hp) {
        for (int i = 0; i < from * from; i++) {
            const uint32_t v = px[i], grey = ((v >> 16 & 255) * 3 + (v >> 8 & 255) * 6 + (v & 255)) / 10;
            faint[i] = v & 0xFF000000u ? v : grey << 16 | grey << 8 | grey;
        }
        px = faint;
    }
    sk_picture(c, x, y, size, px, from);
}

static void sk_meter(struct pd_canvas* c, int x, int y, int w, int h, long value, long max, uint32_t color) {
    int fill = max > 0 ? (int) ((w - 2) * value / max) : 0;
    if (fill < 1 && value > 0) fill = 1;
    if (fill > w - 2) fill = w - 2;
    pd_fill(c, x, y, w, h, 0x404048);
    pd_fill(c, x + 1, y + 1, w - 2, h - 2, 0xB0B0B8);
    if (fill > 0) pd_fill(c, x + 1, y + 1, fill, h - 2, color);
}

static uint32_t sk_hp_color(const struct pd_mon* m) {
    return m->hp * 2 > m->maxHp ? 0x48C868 : m->hp * 5 > m->maxHp ? 0xF8C838 : 0xF04838;
}

static int sk_status(struct pd_canvas* c, int x, int y, const struct pd_mon* m) {
    if (!m->hp) return ui_game_tag(c, x, y + 1, pd_tr("FNT"), 0xB03838, 0xFFFFFF, 0);
    const char* label = pd_status_label(m->status);
    if (!*label) return 0;
    if (c) ui_status_badge(c, x, y, m->status);
    return ui_game_tag(NULL, 0, 0, label, 0, 0, 0);
}

static void sk_card(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y,
                    int w, int h, bool on) {
    const struct sk_size z = sk_size();
    const bool egg = party_egg(ui, m);
    const int size = h >= 130 ? 96 : h >= 68 ? 64 : 32;
    const bool tall = h >= size + 34;
    const uint32_t ink = pd_chip_text(on), shade = pd_chip_shadow(on);
    char text[40];
    pd_chip_face(c, x, y, w, h, on);
    sk_mon_draw(ui, c, g, m, x + 6, tall ? y + 4 : y + (h - size) / 2, size);
    if (!egg && m->heldItem) held_mark(c, x + size - 2, (tall ? y + 4 : y + (h - size) / 2) + size - 10);
    const int tx = x + size + 12, right = x + w - 10, room = right - tx;
    const bool low = h < 66;
    const int top = tall ? y + (h >= 120 ? 18 : 12) : low ? y + 2 : y + (h - 62) / 2, step = tall ? h >= 120 ? 26 : 22 : low ? 15 : 17;
    sk_text(c, tx, top, 18, room, mon_display_name(ui, g, m, text, sizeof text), ink, shade, z.title);
    if (!egg) {
        snprintf(text, sizeof text, "Lv %d", m->level);
        int at = tx + pd_text_sized(c, tx, top + step - 1, text, ink, shade, 8, 8) + 4;
        gender_mark(c, at, top + step - 1, m->gender);
        if (m->gender != PD_GENDER_NONE) at += 10;
        if (m->shiny) at += pd_text(c, at, top + step - 1, "*", SHINY_MARK, shade) + 2;
        const int tag = sk_status(NULL, 0, 0, m), bar = tall ? 8 : 7, by = tall ? y + h - (h >= 120 ? 26 : 20) : low ? y + h - 11 : top + 53;
        if (tag && at + tag <= right) sk_status(c, right - tag, top + step + 1, m);
        else if (tag) sk_status(c, tx, by - 17, m);
        snprintf(text, sizeof text, "%d / %d", m->hp, m->maxHp);
        sk_text_right(c, right, by - 18, 16, room, text, ink, shade, 8);
        sk_meter(c, tall ? x + 10 : tx, by, tall ? w - 20 : room, bar, m->hp, m->maxHp, sk_hp_color(m));
    }
}

enum { SK_LIFT = 4, SK_SETTLE = 6, SK_GRAB = 8, SK_HOLD = 18 };

static void sk_darken(struct pd_canvas* c, int x, int y, int w, int h, int alpha) {
    const int part[3][4] = {{x + 2, y, w - 4, h}, {x, y + 2, 2, h - 4}, {x + w - 2, y + 2, 2, h - 4}};
    for (int i = 0; i < 3; i++) {
        pd_clip(c, part[i][0], part[i][1], part[i][2], part[i][3]);
        pd_dim(c, alpha);
        pd_unclip(c);
    }
}

bool ui_party_cards(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s) {
    if (!sk_fits(c) || ui->partySource || s->partyCount < 1) return false;
    const int gap = sk_size().gap, rows = s->partyCount > 4 ? 3 : 2;
    const int w = (c->w - 2 * MARGIN - gap) / 2, h = (c->h - CONTENT_Y - gap * (rows - 1)) / rows;
    int selected = ui->barFocus ? -1 : 0;
    for (int i = 0; i < s->partyCount; i++)
        if (ui->focusId == HIT_SLOT + i && !ui->barFocus) selected = i;
    for (int i = 0; i < s->partyCount; i++)
        if (ui->pressedId == HIT_SLOT + i) selected = i;
    const bool party = ui->tab == PD_TAB_PARTY, lifted = party && ui->partyDragging && ui->partyHeld;
    int from = -1, to = -1;
    if (party && ui->partyMoving) from = ui->switchFrom, to = ui->switchTo;
    else if (party && ui->partyHeld && !lifted) from = ui->partyHeld - 1, to = selected;
    if (from >= 0 && to < 0) to = from;
    if (from >= 0) selected = to;
    if (!party || lifted) ui->partySettle = 0;
    const int settle = ui->partySettle, home = lifted ? ui->partyHeld - 1 : ui->partySettleFrom, top = lifted ? home : settle ? ui->partySettleTo : -1;
    if (top >= 0) selected = top;
    if (top >= 0) sk_darken(c, MARGIN + home % 2 * (w + gap), CONTENT_Y + home / 2 * (h + gap), w, h, 45);
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < s->partyCount; i++) {
            if (pass != (i == top ? 2 : settle && i == home ? 1 : 0)) continue;
            const int mon = i == to ? from : i == from ? to : i, sx = MARGIN + i % 2 * (w + gap), sy = CONTENT_Y + i / 2 * (h + gap);
            int x = sx, y = sy;
            if (mon < 0 || mon >= s->partyCount) continue;
            if (lifted && i == top) {
                x += ui->partyDragX;
                y += ui->partyDragY - SK_LIFT;
            } else if (settle && pass) {
                const int other = i == top ? home : top, k = settle * settle, all = SK_SETTLE * SK_SETTLE;
                const int ox = MARGIN + other % 2 * (w + gap), oy = CONTENT_Y + other / 2 * (h + gap);
                x += (ox + (i == top ? ui->partyDragX : 0) - sx) * k / all;
                y += (oy + (i == top ? ui->partyDragY - SK_LIFT : 0) - sy) * k / all;
            }
            if (pass == 2) {
                if (lifted && ui->partyDragTo >= 0 && ui->partyDragTo < s->partyCount && ui->partyDragTo != home) {
                    const int tx = MARGIN + ui->partyDragTo % 2 * (w + gap), ty = CONTENT_Y + ui->partyDragTo / 2 * (h + gap);
                    sk_ring(c, tx, ty, w, h);
                    sk_ring(c, tx + 2, ty + 2, w - 4, h - 4);
                }
                sk_darken(c, x + SK_LIFT, y + SK_LIFT + 2, w, h, 110);
            }
            sk_card(ui, c, g, &s->party[mon], x, y, w, h, i == selected);
            ui_add_hit(ui, sx, sy, w, h, HIT_SLOT + i);
            if (!ui->partyHeld || lifted || i != to) continue;
            sk_ring(c, x, y, w, h);
            sk_ring(c, x + 2, y + 2, w - 4, h - 4);
        }
    if (settle) ui->partySettle--;
    return true;
}

void ui_item_cards(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s, int y) {
    const int gap = sk_size().gap, rows = s->partyCount > 4 ? 3 : 2, w = (c->w - 2 * MARGIN - gap) / 2, h = (c->h - y - gap * (rows - 1)) / rows;
    for (int i = 0; i < s->partyCount; i++) {
        const int cx = MARGIN + i % 2 * (w + gap), cy = y + i / 2 * (h + gap);
        const bool ok = ui->itemSlots[i].ok;
        sk_card(ui, c, g, &s->party[i], cx, cy, w, h, ok && (i == ui->itemCursor || ui->pressedId == HIT_ITEM_SLOT + i));
        if (!ok) sk_darken(c, cx, cy, w, h, ui->settings && ui->settings->darkMode ? 130 : 80);
        if (i == ui->itemCursor && !ok) sk_ring(c, cx, cy, w, h);
        if (ok) ui_add_hit(ui, cx, cy, w, h, HIT_ITEM_SLOT + i);
    }
}

bool ui_party_drag(struct pd_ui* ui, int x, int y, int id) {
    const int over = id >= HIT_SLOT && id < HIT_SLOT + PD_PARTY_SIZE ? id - HIT_SLOT : -1;
    const int dx = x - ui->touchX0, dy = y - ui->touchY0;
    if (!ui->partyDragging) {
        const int from = ui->pressedId - HIT_SLOT;
        if (!ui->partyCards || !ui->summaryCanSwitch || ui->partyMoving || ui->partyHeld || from < 0 || from >= PD_PARTY_SIZE ||
            (over == from && abs(dx) < SK_GRAB && abs(dy) < SK_GRAB && ++ui->partyPress < SK_HOLD)) return false;
        ui->partyDragging = true;
        ui->partyHeld = from + 1;
        ui->pressedId = -1;
    }
    ui->partyDragTo = over;
    ui->partyDragX = dx;
    ui->partyDragY = dy;
    return true;
}

bool ui_party_drop(struct pd_ui* ui) {
    ui->partyPress = 0;
    if (!ui->partyDragging) return false;
    ui->partyDragging = false;
    if (!ui->partyHeld) return true;
    ui->partySettle = SK_SETTLE;
    ui->partySettleFrom = ui->partySettleTo = ui->partyHeld - 1;
    if (ui->partyDragTo >= 0) ui_press(ui, HIT_SLOT + ui->partyDragTo);
    if (ui->partyMoving) ui->partySettleTo = ui->switchTo;
    ui->partyHeld = 0;
    return true;
}

bool pd_ui_party_hold(struct pd_ui* ui, int slot) {
    if (ui->partyDragging || ui->partyMoving || *ui->boxMessage) return true;
    if (slot < 0 || slot >= PD_PARTY_SIZE) return true;
    if (ui->partyHeld) ui_press(ui, HIT_SLOT + slot);
    else if (!ui->summaryCanSwitch) return false;
    else ui->partyHeld = slot + 1;
    return true;
}

static int sk_mon_page(const struct pd_ui* ui) {
    return ui->summaryStats ? SK_STATS : ui->summaryLearn ? SK_LEARN : ui->summaryInfo ? SK_INFO : SK_MOVES;
}

void ui_mon_page_open(struct pd_ui* ui, int page) {
    ui->summaryStats = page == SK_STATS;
    ui->summaryLearn = page == SK_LEARN;
    ui->summaryInfo = page == SK_INFO;
    ui->summaryMove = -1;
    ui->summaryLearnRow = ui->monScroll = 0;
}

static void sk_mon_head(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m) {
    const struct sk_size z = sk_size();
    const int aw = z.strip > 30 ? 52 : 40, y = CONTENT_Y;
    const int bw = c->w - 2 * MARGIN - (skMon.next ? 2 * (aw + z.gap) : 0);
    char level[16] = "", name[40];
    if (!party_egg(ui, m)) snprintf(level, sizeof level, "Lv %d", m->level);
    const int lw = pd_text_sized_width(level, 8, 8);
    sk_chip(ui, c, MARGIN, y, bw, z.strip, "", false, false, HIT_BACK);
    const bool on = ui->pressedId == HIT_BACK;
    pd_triangle(c, MARGIN + 9, y + z.strip / 2 - 6, 6, PD_LEFT, pd_chip_text(on));
    sk_text(c, MARGIN + 24, y, z.strip, bw - 44 - lw, mon_display_name(ui, g, m, name, sizeof name), pd_chip_text(on), pd_chip_shadow(on), z.title);
    sk_text(c, MARGIN + bw - 10 - lw, y, z.strip, lw, level, pd_chip_text(on), pd_chip_shadow(on), 8);
    for (int i = 0; skMon.next && i < 2; i++) {
        const int x = MARGIN + bw + z.gap + i * (aw + z.gap), id = i ? skMon.next : skMon.prev;
        sk_chip(ui, c, x, y, aw, z.strip, "", false, false, id);
        pd_triangle(c, x + aw / 2 - 6, y + z.strip / 2 - 3, 6, i ? PD_DOWN : PD_UP, pd_chip_text(ui->pressedId == id));
    }
}

static bool sk_mon_exp(const struct pd_game* g, const struct pd_mon* m, struct pd_exp* exp) {
    if (!m->hasExperience) return false;
    if (g->cfg->gb && pd_polished_growth(g, m->species) >= 0) return pd_exp_progress(pd_polished_growth(g, m->species), m->level, m->experience, 100, exp);
    if (g->cfg->gb) return pd_retail_exp_progress(m->species, m->level, m->experience, 100, exp);
    if (!g->hackMaps && pd_retail_exp_progress(m->species, m->level, m->experience, 100, exp)) return true;
    const int rate = pd_growth_rate(g, m->species);
    if (rate < 0 || m->level < 1 || m->level > 100) return false;
    const long at = pd_exp_at(rate, m->level), next = m->level < 100 ? pd_exp_at(rate, m->level + 1) : at, now = (long) m->experience;
    if (now < at || (next > at && now > next)) return false;
    exp->toNext = (uint32_t) (next - now);
    exp->filled = next > at ? (int) ((now - at) * 100 / (next - at)) : 100;
    return true;
}

static void sk_mon_facts(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int y, int w, int h) {
    const int size = w > 120 ? 96 : 64, x = MARGIN + 10, room = w - 20, bottom = y + h - 6;
    int ty = y + 4;
    char text[40];
    sk_mon_draw(ui, c, g, m, MARGIN + (w - size) / 2, ty, size);
    if (party_egg(ui, m)) return;
    gender_mark(c, x, y + 6, m->gender);
    if (m->shiny) pd_text_right(c, x + room, y + 6, "*", SHINY_MARK, PD_LABEL_SHADOW);
    ty += size + 4;
    int type1, type2, tags = 0;
    pd_species_type_pair(g, m->species, &type1, &type2);
    if (type1 != PD_TYPE_NONE) tags = ui_type_badge_for(NULL, 0, 0, g, type1);
    const bool dual = tags && type2 != type1 && type2 != PD_TYPE_NONE;
    if (dual) tags += 3 + ui_type_badge_for(NULL, 0, 0, g, type2);
    const int status = sk_status(NULL, 0, 0, m);
    if (status && tags + 3 + status <= room) tags += 3 + status;
    int at = MARGIN + (w - tags) / 2;
    if (type1 != PD_TYPE_NONE) at += ui_type_badge_for(c, at, ty, g, type1) + 3;
    if (dual) at += ui_type_badge_for(c, at, ty, g, type2) + 3;
    if (status) {
        if (at + status <= MARGIN + w - 10) sk_status(c, at, ty - 1, m);
        else sk_status(c, MARGIN + w - 10 - status, ty - 16, m);
    }
    ty += 15;
    snprintf(text, sizeof text, "%d / %d", m->hp, m->maxHp);
    sk_text(c, x, ty, 16, 30, pd_tr("HP"), PD_LABEL, PD_LABEL_SHADOW, 8);
    sk_text_right(c, x + room, ty, 16, room - 30, text, PD_VALUE, PD_VALUE_SHADOW, 8);
    sk_meter(c, x, ty + 17, room, 6, m->hp, m->maxHp, sk_hp_color(m));
    ty += 26;
    struct pd_exp exp;
    if (ty + 23 > bottom || !sk_mon_exp(g, m, &exp)) return;
    if (m->level >= 100) snprintf(text, sizeof text, "%s", pd_tr("MAX"));
    else snprintf(text, sizeof text, pd_tr("NEXT %lu"), (unsigned long) exp.toNext);
    const int named = pd_text_sized_width(pd_tr("EXP"), 8, 8) + 6, fits = pd_text_sized_width(text, 8, 8) + named <= room;
    if (fits) sk_text(c, x, ty, 16, named, pd_tr("EXP"), PD_LABEL, PD_LABEL_SHADOW, 8);
    sk_text_right(c, x + room, ty, 16, fits ? room - named : room, text, PD_VALUE, PD_VALUE_SHADOW, 8);
    sk_meter(c, x, ty + 17, room, 6, m->level >= 100 ? 100 : exp.filled, 100, EXP_BLUE);
}

static void sk_mon_moves(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int w, int h) {
    const struct sk_size z = sk_size();
    const bool focused = !ui->barFocus && !ui->pageStrip;
    char name[40], numbers[40];
    for (int i = 0; i < skMon.moves; i++) {
        const int top = y + i * h / PD_NUM_MOVES, rowH = y + (i + 1) * h / PD_NUM_MOVES - top, move = m->moves[i], id = HIT_SUMMARY_MOVE + i;
        const struct sk_ink ink = sk_row_face(c, x, top, w, rowH, i == ui->summaryMoveRow || ui->pressedId == id, focused || ui->pressedId == id);
        const int badge = ui_type_badge_for(c, x + 6, top + rowH / 2 - 6, g, pd_move_type(g, move)), power = pd_move_power(g, move);
        if (power > 1 && w >= 260) snprintf(numbers, sizeof numbers, "%s %d  %s %d", pd_tr("PWR"), power, pd_tr("PP"), m->pp[i]);
        else snprintf(numbers, sizeof numbers, "%s %d", pd_tr("PP"), m->pp[i]);
        const int nw = pd_text_sized_width(numbers, 8, 8), tx = x + badge + 12;
        sk_text(c, tx, top, rowH, x + w - 14 - nw - tx, pd_move_name(g, move, name, sizeof name), ink.text, ink.shadow, z.num);
        sk_text_right(c, x + w - 8, top, rowH, nw, numbers, ink.muted, ink.mutedShadow, 8);
        ui_add_hit(ui, x, top, w, rowH, id);
    }
}

static void sk_mon_move(struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int slot, int x, int y, int w, int bottom) {
    static const char* const HEADS[3] = { "SUPER EFFECTIVE ON", "NOT VERY EFFECTIVE ON", "NO EFFECT ON" };
    const int move = m->moves[slot], type = pd_move_type(g, move), power = pd_move_power(g, move), accuracy = pd_move_accuracy(g, move);
    const int most = pd_move_max_pp(g, move), priority = pd_move_priority(g, move), col = (w - 12) / 2;
    char text[40], values[4][16];
    const char* const category = summary_move_category(pd_move_category(g, move));
    int badge = ui_type_badge_for(NULL, 0, 0, g, type);
    const int cw = category ? pd_text_sized_width(category, 8, 8) : 0;
    sk_text(c, x, y, 18, w - badge - cw - 16, pd_move_name(g, move, text, sizeof text), PD_LABEL, PD_LABEL_SHADOW, sk_size().title);
    if (category) sk_text(c, x + w - cw, y, 18, cw, category, PD_MUTED, PD_MUTED_SHADOW, 8);
    ui_type_badge_for(c, x + w - cw - (cw ? 6 : 0) - badge, y + 3, g, type);
    y += 24;
    if (power > 1) snprintf(values[0], sizeof *values, "%d", power);
    else snprintf(values[0], sizeof *values, "%s", power == 1 ? pd_tr("VAR") : "-");
    if (accuracy > 0) snprintf(values[1], sizeof *values, "%d", accuracy);
    else snprintf(values[1], sizeof *values, "-");
    if (most > 0) snprintf(values[2], sizeof *values, "%d/%d", m->pp[slot], most);
    else snprintf(values[2], sizeof *values, "%d", m->pp[slot]);
    snprintf(values[3], sizeof *values, "%+d", priority);
    static const char* const FACTS[4] = { "POWER", "ACCURACY", "PP", "PRIORITY" };
    for (int i = 0; i < (priority ? 4 : 3); i++) {
        const int fx = x + i % 2 * (col + 12), fy = y + i / 2 * 18;
        sk_text(c, fx, fy, 16, col - 34, pd_tr(FACTS[i]), PD_MUTED, PD_MUTED_SHADOW, 8);
        sk_text_right(c, fx + col, fy, 16, 34, values[i], PD_VALUE, PD_VALUE_SHADOW, 8);
    }
    y += 40;
    if (power <= 0 || type < 0) return;
    pd_fill(c, x, y - 3, w, 1, PD_DIVIDER);
    for (int group = 0; group < 3; group++) {
        int cx = x;
        bool any = false;
        for (int t = 0; t < 32; t++) {
            if (!*pd_type_name(g, t)) continue;
            const int pct = pd_type_multiplier_pct(g, type, t, -1);
            if (!(group == 0 ? pct > 100 : group == 1 ? pct > 0 && pct < 100 : pct == 0)) continue;
            if (!any) {
                if (y + 28 > bottom) return;
                sk_text(c, x, y, 14, w, pd_tr(HEADS[group]), PD_MUTED, PD_MUTED_SHADOW, 8);
                y += 15;
                any = true;
            }
            const int tag = ui_matchup_tag(NULL, 0, 0, g, t, pct);
            if (cx + tag > x + w) {
                cx = x;
                y += 14;
            }
            if (y + UI_TAG_H > bottom) return;
            ui_matchup_tag(c, cx, y, g, t, pct);
            cx += tag + 3;
        }
        if (any) y += 15;
    }
}

static void sk_mon_stats(struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int w, int h) {
    const struct pd_mon_stats* s = &m->stats;
    const bool gb = g->cfg->gb, gen1 = gb && g->cfg->gb->gen == 1;
    static const int GEN1[5] = { 0, 1, 2, 4, 3 };
    static const char* const NAMES1[5] = { "HP", "ATTACK", "DEFENSE", "SPECIAL", "SPEED" };
    const int n = gen1 ? 5 : 6, extra = s->hasHiddenPower ? 1 : 0, row = h / (n + 1 + extra);
    const int ev = x + w - 10, iv = ev - (s->hasEvs ? 40 : 0), stat = iv - (s->hasIvs ? 40 : 0);
    const int up = s->hasNature ? pd_nature_raises(s->nature) : -1, down = s->hasNature ? pd_nature_lowers(s->nature) : -1;
    char text[64];
    sk_text_right(c, stat, y, row, 40, pd_tr("STAT"), PD_MUTED, PD_MUTED_SHADOW, 8);
    if (s->hasIvs) sk_text_right(c, iv, y, row, 36, pd_tr(gb ? "DV" : "IV"), PD_MUTED, PD_MUTED_SHADOW, 8);
    if (s->hasEvs) sk_text_right(c, ev, y, row, 36, pd_tr("EV"), PD_MUTED, PD_MUTED_SHADOW, 8);
    if (s->hasNature) {
        const char* const nature = s->nature >= PD_MONOMYTH_NATURE_BASE ? pd_monomyth_natures[s->nature - PD_MONOMYTH_NATURE_BASE]
            : s->nature >= 0 && s->nature < 25 ? NATURES[s->nature] : "?";
        sk_text(c, x + 10, y, row, stat - x - 54, nature, PD_VALUE, PD_VALUE_SHADOW, 8);
    }
    for (int j = 0; j < n; j++) {
        const int i = gen1 ? GEN1[j] : STAT_ORDER[j], ry = y + (j + 1) * row;
        const char* const label = pd_tr(gen1 ? NAMES1[j] : STAT_LABELS[j]);
        pd_fill(c, x + 4, ry, w - 8, 1, PD_DIVIDER);
        sk_text(c, x + 10, ry, row, stat - x - 54, label, PD_LABEL, PD_LABEL_SHADOW, 8);
        const int arrow = x + 14 + sk_text_width(label, 8, stat - x - 54);
        if (i == up) pd_triangle(c, arrow, ry + row / 2 - 2, 5, PD_UP, 0xE04040);
        if (i == down) pd_triangle(c, arrow, ry + row / 2 - 2, 5, PD_DOWN, 0x3984F7);
        snprintf(text, sizeof text, "%d", s->values[i]);
        sk_text_right(c, stat, ry, row, 36, text, PD_LABEL, PD_LABEL_SHADOW, 8);
        if (s->hasIvs) {
            snprintf(text, sizeof text, "%d", s->ivs[i]);
            sk_text_right(c, iv, ry, row, 36, text, PD_VALUE, PD_VALUE_SHADOW, 8);
        }
        if (s->hasEvs) {
            snprintf(text, sizeof text, "%d", s->evs[i]);
            sk_text_right(c, ev, ry, row, 36, text, PD_VALUE, PD_VALUE_SHADOW, 8);
        }
    }
    if (!extra) return;
    const int ry = y + (n + 1) * row;
    pd_fill(c, x + 4, ry, w - 8, 1, PD_DIVIDER);
    if (s->hasHiddenPower) {
        const char* const type = pd_type_name(NULL, s->hiddenPowerType);
        if (s->hiddenPowerPower > 0) snprintf(text, sizeof text, pd_tr("HIDDEN POWER  %s %d"), type, s->hiddenPowerPower);
        else snprintf(text, sizeof text, pd_tr("HIDDEN POWER  %s"), type);
        sk_text_right(c, ev, ry, row, ev - x - 10, text, PD_MUTED, PD_MUTED_SHADOW, 8);
    }
}

static const struct native_learnset* sk_learnset(const struct pd_game* g, int species, int* count) {
    static struct native_learnset set;
    static unsigned rom;
    static int kept, n = -1;
    if (rom != pd_rom_id(g) || kept != species) {
        n = pd_dex_level_moves(g, species, set.moves, 100);
        rom = pd_rom_id(g);
        kept = species;
    }
    set.game = g;
    set.species = species;
    *count = n;
    return &set;
}

static void sk_mon_learn(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int w, int h) {
    const struct sk_size z = sk_size();
    int count;
    const struct native_learnset* set = sk_learnset(g, m->species, &count);
    skMon.rows = count > 0 ? count : 0;
    if (count <= 0) {
        sk_text(c, x + 10, y, z.row, w - 20, pd_tr(count ? "No learnset data." : "No level-up moves."), PD_MUTED, PD_MUTED_SHADOW, 8);
        return;
    }
    if (ui->summaryLearnRow >= count) ui->summaryLearnRow = count - 1;
    const int rowH = sk_row_fit(z.line, h), total = count * rowH, iw = w - (total > h ? 10 : 0);
    ui->monScroll = sk_scroll(ui, ui->monScroll, ui->summaryLearnRow * rowH, rowH, total, h);
    ui_add_scroll_hit(ui, x, y, w, h, HIT_SUMMARY_LIST);
    pd_clip(c, x, y, iw, h);
    for (int i = ui->monScroll / rowH; i < count; i++) {
        const int ry = y + i * rowH - ui->monScroll;
        if (ry >= y + h) break;
        char scratch[48], level[16];
        const struct pd_summary_learn_row row = native_learn_row(set, i, scratch, sizeof scratch);
        const struct sk_ink ink = sk_row_face(c, x, ry, iw, rowH, i == ui->summaryLearnRow, !ui->barFocus && !ui->pageStrip);
        const bool past = row.level && row.level <= m->level;
        if (row.level) snprintf(level, sizeof level, "Lv %d", row.level);
        else snprintf(level, sizeof level, "%s", pd_tr("EVO."));
        sk_text(c, x + 8, ry, rowH, 44, level, past ? ink.muted : ink.value, past ? ink.mutedShadow : ink.valueShadow, 8);
        sk_text(c, x + 56, ry, rowH, iw - 64, row.name, past ? ink.muted : ink.text, past ? ink.mutedShadow : ink.shadow, z.num);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, x + w, y, h, ui->monScroll, total);
}

struct sk_match_up {
    const char* label;
    int type[32], count, lines;
};

static int sk_badges(struct pd_canvas* c, const struct pd_game* g, const struct sk_match_up* up, int x, int y, int w) {
    int at = x, lines = 1;
    for (int i = 0; i < up->count; i++) {
        const int bw = ui_type_badge_for(NULL, 0, 0, g, up->type[i]);
        if (at > x && at + bw > x + w) at = x, lines++;
        if (c) ui_type_badge_for(c, at, y + (lines - 1) * 16, g, up->type[i]);
        at += bw + 4;
    }
    return lines;
}

static void sk_mon_info(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int w, int h) {
    static const char* const HEADS[3] = { "WEAK TO", "RESISTS", "IMMUNE" };
    const struct sk_size z = sk_size();
    const int left = x + 12, right = x + w - 12, itemH = z.strip - 8;
    struct sk_match_up ups[3];
    struct pd_exp exp;
    char text[40];
    const bool hasExp = sk_mon_exp(g, m, &exp);
    int label = m->hasHeldItem ? pd_text_sized_width(pd_tr("HELD ITEM"), 8, 8) : 0, t1, t2;
    pd_species_type_pair(g, m->species, &t1, &t2);
    for (int k = 0; k < 3; k++) {
        ups[k].label = pd_tr(HEADS[k]);
        ups[k].count = 0;
        const int lw = pd_text_sized_width(ups[k].label, 8, 8);
        if (lw > label) label = lw;
        for (int t = 0; t < 32; t++) {
            const char* const name = pd_type_name(g, t);
            const int pct = pd_type_multiplier_pct(g, t, t1, t2);
            if (!*name || *name == '?' || !strcasecmp(name, "MYSTERY")) continue;
            if (k == 0 ? pct > 100 : k == 1 ? pct > 0 && pct < 100 : !pct) ups[k].type[ups[k].count++] = t;
        }
    }
    const bool slim = w < 260;
    if (label > w * 2 / 5) label = w * 2 / 5;
    const int vx = left + label + 12, vw = right - vx;
    int total = hasExp ? 16 : 0, blocks = hasExp;
    for (int k = 0; k < 3; k++) {
        if (!ups[k].count) continue;
        ups[k].lines = sk_badges(NULL, g, &ups[k], vx, 0, vw);
        total += ups[k].lines * 16;
        blocks++;
    }
    const char* const desc = m->hasHeldItem && m->heldItem ? pd_item_description(g, m->heldItem) : "";
    int words = *desc ? sk_wrap_lines(c, slim ? right - left : vw, 3, desc) : 0;
    if (m->hasHeldItem) total += itemH, blocks++;
    while (words && total + words * 16 + (blocks + 1) * 7 > h) words--;
    total += words * 16;
    int gap = blocks ? (h - total) / (blocks + 1) : 0;
    if (gap > 18) gap = 18;
    if (gap < 3) gap = 3;
    int at = y + gap;
    if (hasExp) {
        snprintf(text, sizeof text, "%lu", (unsigned long) m->experience);
        sk_text(c, left, at, 16, label, pd_tr("EXP"), PD_MUTED, PD_MUTED_SHADOW, 8);
        sk_text(c, vx, at, 16, vw, text, PD_LABEL, PD_LABEL_SHADOW, 8);
        at += 16 + gap;
    }
    if (m->hasHeldItem) {
        const char* name = m->heldItem ? pd_item_name(g, m->heldItem) : pd_tr("NONE");
        const bool bare = slim && m->heldItem;
        const int nx = bare ? left : vx;
        int room = right - nx;
        if (!*name) name = pd_tr("UNKNOWN ITEM");
        if (blocks > 1 && hasExp) pd_fill(c, x + 4, at - gap / 2 - 1, w - 8, 1, PD_DIVIDER);
        if (!bare) sk_text(c, left, at, itemH, label, pd_tr("HELD ITEM"), PD_MUTED, PD_MUTED_SHADOW, 8);
        if (skMon.take) {
            const char* const word = pd_tr("TAKE");
            const int bw = pd_text_sized_width(word, z.num, 8) + 24;
            sk_chip(ui, c, right - bw, at, bw, itemH, word, !ui->barFocus && !ui->pageStrip, false, HIT_SUMMARY_TAKE);
            room -= bw + 8;
        }
        sk_text(c, nx, at, itemH, room, name, m->heldItem ? PD_LABEL : PD_MUTED, m->heldItem ? PD_LABEL_SHADOW : PD_MUTED_SHADOW, z.num);
        at += itemH;
        if (words) at += pd_text_wrap(c, nx, at, right - nx, 16, words, desc, PD_LABEL, PD_LABEL_SHADOW) * 16;
        at += gap;
    }
    for (int k = 0, first = 1; k < 3; k++) {
        if (!ups[k].count) continue;
        if (first && (hasExp || m->hasHeldItem)) pd_fill(c, x + 4, at - gap / 2 - 1, w - 8, 1, PD_DIVIDER);
        first = 0;
        if (at + 14 > y + h) break;
        sk_text(c, left, at - 2, 16, label, ups[k].label, PD_MUTED, PD_MUTED_SHADOW, 8);
        sk_badges(c, g, &ups[k], vx, at, vw);
        at += ups[k].lines * 16 + gap;
    }
}

bool ui_mon_page(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int prev, int next) {
    static const char* const NAMES[SK_MON_PAGES] = { "MOVES", "STATS", "LEARN", "INFO" };
    if (!sk_fits(c) || ui->partySource || ui->centerOffer) return false;
    const struct sk_size z = sk_size();
    const bool egg = party_egg(ui, m), box = ui->tab == PD_TAB_BOXES;
    const char* labels[SK_MON_PAGES + SK_MON_ACTIONS];
    int ids[SK_MON_PAGES + SK_MON_ACTIONS], n = 0, open = -1, learn = 0;
    ui->monPage = true;
    sk_enter_page(ui, 1);
    skMon.prev = prev;
    skMon.next = next;
    skMon.take = !box && !egg && ui->summaryTake && m->heldItem;
    skMon.pageCount = skMon.actionCount = skMon.moves = skMon.rows = 0;
    while (skMon.moves < PD_NUM_MOVES && m->moves[skMon.moves]) skMon.moves++;
    if (!egg) sk_learnset(g, m->species, &learn);
    const bool offered[SK_MON_PAGES] = { true, m->stats.valid, learn > 0, true };
    if (!offered[sk_mon_page(ui)]) ui_mon_page_open(ui, SK_MOVES);
    const int page = sk_mon_page(ui);
    for (int i = 0; i < SK_MON_PAGES && !egg; i++) {
        if (!offered[i]) continue;
        if (i == page) open = n;
        skMon.pages[skMon.pageCount++] = i;
        ids[n] = HIT_SUMMARY_PAGE + i;
        labels[n++] = pd_tr(NAMES[i]);
    }
    const struct { bool shown; int id; const char* label; } ACTIONS[SK_MON_ACTIONS] = {
        { ui->boxMoves, HIT_SUMMARY_PC, box ? "WITHDRAW" : "DEPOSIT" },
        { !box && ui->summaryEvolve, HIT_SUMMARY_EVOLVE, "EVOLVE" },
        { !box && ui->summaryHatch, HIT_SUMMARY_HATCH, "HATCH" },
    };
    for (int i = 0; i < SK_MON_ACTIONS; i++) {
        if (!ACTIONS[i].shown) continue;
        skMon.actions[skMon.actionCount++] = ids[n] = ACTIONS[i].id;
        labels[n++] = pd_tr(ACTIONS[i].label);
    }
    if (ui->pageStrip > skMon.actionCount) ui->pageStrip = skMon.actionCount;
    sk_mon_head(ui, c, g, m);
    int y = CONTENT_Y + z.strip + z.gap;
    if (n) {
        sk_strip(ui, c, MARGIN, y, c->w - 2 * MARGIN, labels, ids, n, open,
                 ui->pageStrip && !ui->barFocus ? skMon.pageCount + ui->pageStrip - 1 : -1);
        y += z.strip + z.gap;
    }
    const int h = c->h - y, lw = z.strip > 30 ? 152 : 112, rx = MARGIN + lw + z.gap, rw = c->w - MARGIN - rx;
    pd_list_box(c, MARGIN, y, lw, h);
    sk_mon_facts(ui, c, g, m, y, lw, h);
    const int f = pd_list_box(c, rx, y, rw, h), ix = rx + f, iy = y + f, iw = rw - 2 * f, ih = h - 2 * f;
    if (ui->summaryMoveRow >= skMon.moves) ui->summaryMoveRow = skMon.moves ? skMon.moves - 1 : 0;
    if (ui->summaryMove >= skMon.moves) ui->summaryMove = -1;
    if (egg) pd_text_wrap(c, ix + 10, iy + 8, iw - 20, 16, 3, pd_tr("It will hatch in time."), PD_MUTED, PD_MUTED_SHADOW);
    else if (page == SK_STATS) sk_mon_stats(c, g, m, ix, iy, iw, ih);
    else if (page == SK_LEARN) sk_mon_learn(ui, c, g, m, ix, iy, iw, ih);
    else if (page == SK_INFO) sk_mon_info(ui, c, g, m, ix, iy, iw, ih);
    else if (ui->summaryMove >= 0) {
        sk_mon_move(c, g, m, ui->summaryMove, ix + 8, iy + 5, iw - 16, iy + ih - 2);
        ui_add_hit(ui, ix, iy, iw, ih, HIT_SUMMARY_LIST);
    } else sk_mon_moves(ui, c, g, m, ix, iy, iw, ih);
    return true;
}

static int sk_mon_at(const struct pd_ui* ui) {
    if (ui->pageStrip) return skMon.pageCount + ui->pageStrip - 1;
    for (int i = 0; i < skMon.pageCount; i++)
        if (skMon.pages[i] == sk_mon_page(ui)) return i;
    return 0;
}

static void sk_mon_go(struct pd_ui* ui, int at) {
    ui->pageStrip = at < skMon.pageCount ? 0 : at - skMon.pageCount + 1;
    if (!ui->pageStrip && skMon.pages[at] != sk_mon_page(ui)) ui_mon_page_open(ui, skMon.pages[at]);
}

bool ui_mon_step(struct pd_ui* ui, int dir) {
    if (*ui->boxMessage || !skMon.next) return false;
    ui->barFocus = false;
    ui_press(ui, dir > 0 ? skMon.next : skMon.prev);
    return true;
}

bool pd_ui_mon_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    const int n = skMon.pageCount + skMon.actionCount;
    if (*ui->boxMessage) {
        if (accept) ui_press(ui, HIT_BOX_MESSAGE);
        return true;
    }
    if (dx && n) {
        const int at = sk_mon_at(ui) + dx;
        if (!skMon.pageCount && !ui->pageStrip) ui->pageStrip = 1;
        else if (at >= 0 && at < n) sk_mon_go(ui, at);
        return true;
    }
    if (ui->pageStrip) {
        if (accept) ui_press(ui, skMon.actions[ui->pageStrip - 1]);
        else if (dy > 0) ui->pageStrip = 0;
        return true;
    }
    const int page = sk_mon_page(ui);
    const bool list = skMon.pageCount && (page == SK_LEARN || (page == SK_MOVES && ui->summaryMove < 0 && skMon.moves));
    if (accept && page == SK_INFO && skMon.take) ui_press(ui, HIT_SUMMARY_TAKE);
    else if (accept && list && page == SK_MOVES) ui_press(ui, HIT_SUMMARY_MOVE + ui->summaryMoveRow);
    else if (accept && ui->summaryMove >= 0) ui->summaryMove = -1;
    if (!dy) return true;
    if (!list) {
        if (ui->summaryMove >= 0) {
            const int to = ui->summaryMove + dy;
            if (to >= 0 && to < skMon.moves) ui->summaryMove = ui->summaryMoveRow = to;
        } else if (skMon.next) ui_press(ui, dy > 0 ? skMon.next : skMon.prev);
        else return dy < 0;
        return true;
    }
    int* const row = page == SK_LEARN ? &ui->summaryLearnRow : &ui->summaryMoveRow;
    if (dy > 0 && *row >= (page == SK_LEARN ? skMon.rows : skMon.moves) - 1) return false;
    if (*row + dy >= 0) *row += dy;
    ui->pageFollow = true;
    return true;
}
