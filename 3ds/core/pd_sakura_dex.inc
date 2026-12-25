enum { SK_DEX_TOTAL = PD_DEX_SECTIONS };
static const int SK_FILTERS[DEX_FILTERS] = { DEX_SEEN, DEX_CAUGHT, DEX_UNSEEN, DEX_ALL };
static const int SK_PAGES[SK_DEX_TOTAL] = { PD_DEX_INFO, PD_DEX_MOVES, PD_DEX_EVOLVE, PD_DEX_AREA };

static struct {
    const struct pd_game* game;
    const struct cartridge_moves* moves;
    int links[24], linkCount, rows;
    bool shut, region;
} skDex;

static void sk_dex_begin(struct pd_ui* ui, const struct pd_canvas* c, const struct pd_game* g) {
    const bool split = sk_fits(c) && ui->handheldDex && !ui->dexSource;
    if (split && !ui->dexSplit) ui->dexFilter = DEX_SEEN;
    ui->dexSplit = split;
    skDex.game = g;
    skDex.region = !g->cfg->gb && g->cfg->regionalCount > 0;
    if (!split) return;
    sk_enter(ui);
    ui->dexType = ui->dexLetter = 0;
}

static bool sk_dex_match(int filter, int entry) {
    return filter == DEX_ALL || filter == entry || (filter == DEX_SEEN && entry == DEX_CAUGHT);
}

static int sk_dex_at(const struct pd_ui* ui) {
    for (int i = 0; i < lastCount; i++)
        if (lastList[i] == ui->dexCursor) return i;
    return 0;
}

static void sk_picture(struct pd_canvas* c, int x, int y, int size, const uint32_t* px, int from) {
    for (int j = 0; px && j < size; j++)
        for (int i = 0; i < size; i++) {
            const uint32_t v = px[j * from / size * from + i * from / size];
            if (!(v & 0xFF000000u)) pd_put(c, x + i, y + j, v);
        }
}

static void sk_types(const struct pd_game* g, int type1, int type2, char* out, size_t len) {
    const bool dual = type1 != type2 && type2 != PD_TYPE_NONE;
    snprintf(out, len, "%s%s%s", pd_type_name(g, type1), dual ? " / " : "", dual ? pd_type_name(g, type2) : "");
}

static void sk_dex_strip(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const int counts[DEX_FILTERS]) {
    static const char* const NAMES[DEX_FILTERS] = { "SEEN", "CAUGHT", "MISSING", "ALL" };
    const struct sk_size z = sk_size();
    const int w = c->w - 2 * MARGIN, shown[DEX_FILTERS] = { counts[DEX_SEEN] + counts[DEX_CAUGHT], counts[DEX_CAUGHT], counts[DEX_UNSEEN], counts[DEX_ALL] };
    char text[DEX_FILTERS][40];
    const char* labels[DEX_FILTERS];
    int ids[DEX_FILTERS], open = 0, corner = 0;
    for (int i = 0; i < DEX_FILTERS; i++) {
        snprintf(text[i], sizeof text[i], "%s %d", pd_tr(NAMES[i]), shown[i]);
        labels[i] = text[i];
        ids[i] = HIT_DEX_FILTER + SK_FILTERS[i];
        if (SK_FILTERS[i] == ui->dexFilter) open = i;
    }
    const int cursor = ui->barFocus ? -1 : ui->pageStrip - 1;
    if (skDex.region) {
        const char* const all = pd_tr("NATIONAL");
        const char* const one = pd_tr(g->cfg->regionName);
        const int aw = pd_text_sized_width(all, 8, 8), bw = pd_text_sized_width(one, 8, 8);
        corner = (aw > bw ? aw : bw) + 12;
        sk_chip(ui, c, MARGIN + w - corner, CONTENT_Y, corner, z.strip, lastNational ? all : one, false,
                cursor == DEX_FILTERS, HIT_DEX_TOGGLE);
        corner += z.gap;
    }
    int wide = corner - z.gap;
    for (int i = 0; i < DEX_FILTERS; i++) wide += z.gap + sk_chip_room(labels[i], w);
    for (int i = 0; wide > w && i < DEX_FILTERS; i++) labels[i] = pd_tr(NAMES[i]);
    sk_strip(ui, c, MARGIN, CONTENT_Y, w - corner, labels, ids, DEX_FILTERS, open, cursor);
}

static void sk_dex_list(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s,
                        const int counts[DEX_FILTERS]) {
    static struct pd_dex_entry e;
    static uint32_t sprite[PD_SPRITE * PD_SPRITE];
    static bool spriteOk;
    static int loaded;
    static unsigned loadedRom;
    const struct sk_size z = sk_size();
    const bool big = z.strip > 30;
    sk_dex_strip(ui, c, g, counts);
    if (ui->dexReturn) ui->pageFollow = true;
    ui->dexReturn = 0;
    const int y = CONTENT_Y + z.strip + z.gap, h = c->h - y, lw = big ? 186 : 128;
    const int rx = MARGIN + lw + z.gap, rw = c->w - MARGIN - rx;
    pd_list_box(c, MARGIN, y, lw, h);
    const int f = pd_list_box(c, rx, y, rw, h), ix = rx + f, iy = y + f, ih = h - 2 * f;
    ui_add_scroll_hit(ui, ix, iy, rw - 2 * f, ih, HIT_DEX_LIST);
    if (!lastCount) {
        ui->dexScroll = 0;
        pd_text_wrap(c, ix + 10, iy + 10, rw - 2 * f - 20, 16, 3, pd_tr("No matching entries."), PD_MUTED, PD_MUTED_SHADOW);
        return;
    }
    const int at = sk_dex_at(ui), nat = ui->dexCursor = lastList[at];
    char buf[64], num[16];

    if (loaded != nat || loadedRom != pd_rom_id(g)) {
        if (!pd_dex_entry(g, nat, &e)) {
            e.species = pd_dex_species(g, nat);
            pd_species_type_pair(g, e.species, &e.type1, &e.type2);
        }
        spriteOk = pd_dex_sprite(g, e.species, sprite);
        loaded = nat;
        loadedRom = pd_rom_id(g);
    }
    const bool hidden = pd_spoil_hides_national(g, s, nat);
    const int size = big ? 128 : 96, tx = MARGIN + 8, tw = lw - 16;
    int ty = y + (h - size - 62) / 2;
    if (ty < y + 4) ty = y + 4;
    if (hidden) sk_text_mid(c, tx, ty, tw, size, "?", PD_MUTED, PD_MUTED_SHADOW, 24);
    else if (spriteOk) sk_picture(c, MARGIN + (lw - size) / 2, ty, size, sprite, PD_SPRITE);
    else sk_picture(c, MARGIN + (lw - 64) / 2, ty + (size - 64) / 2, 64, pd_mon_icon_pixels(g, e.species, false), PD_ICON);
    ty += size + 2;
    sk_text_mid(c, tx, ty, tw, 22, hidden ? "???" : pd_species_name(g, e.species, buf, sizeof buf), PD_LABEL, PD_LABEL_SHADOW, z.title);
    snprintf(num, sizeof num, "No.%03d", shown_number(g, lastNational, nat));
    sk_text_mid(c, tx, ty + 22, tw, 16, num, PD_MUTED, PD_MUTED_SHADOW, 8);
    if (!hidden) {
        sk_types(g, e.type1, e.type2, buf, sizeof buf);
        sk_text_mid(c, tx, ty + 39, tw, 16, buf, PD_VALUE, PD_VALUE_SHADOW, 8);
    }
    ui_add_hit(ui, MARGIN, y, lw, h, HIT_DEX_ROW + nat);

    const int total = lastCount * z.row, iw = rw - 2 * f - (total > ih ? 10 : 0);
    ui->dexScroll = sk_scroll(ui, ui->dexScroll, at * z.row, z.row, total, ih);
    pd_clip(c, ix, iy, iw, ih);
    for (int i = ui->dexScroll / z.row; i < lastCount; i++) {
        const int ry = iy + i * z.row - ui->dexScroll, id = HIT_DEX_ROW + lastList[i];
        if (ry >= iy + ih) break;
        const int species = pd_dex_species(g, lastList[i]), mark = filter_of(g, s, lastList[i]);
        const bool secret = pd_spoil_hides_national(g, s, lastList[i]), pressed = ui->pressedId == id;
        const struct sk_ink ink = sk_row_face(c, ix, ry, iw, z.row, i == at || pressed, pressed || (!ui->barFocus && !ui->pageStrip));
        if (secret) {
            snprintf(num, sizeof num, "%03d", shown_number(g, lastNational, lastList[i]));
            sk_text(c, ix + 10, ry, z.row, 30, num, ink.muted, ink.mutedShadow, 8);
        } else pd_draw_mon_icon(c, g, species, ix + 6, ry + (z.row - PD_ICON) / 2 - 1, mark == DEX_UNSEEN);
        sk_text(c, ix + 46, ry, z.row, iw - 72, secret ? "???" : pd_species_name(g, species, buf, sizeof buf),
                mark == DEX_UNSEEN ? ink.muted : ink.text, mark == DEX_UNSEEN ? ink.mutedShadow : ink.shadow, z.num);
        if (mark == DEX_CAUGHT) ui_ball(c, ix + iw - 20, ry + z.row / 2 - 5, true);
        const int top = ry < iy ? iy : ry, bottom = ry + z.row > iy + ih ? iy + ih : ry + z.row;
        ui_add_scroll_hit(ui, ix, top, iw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, rx + rw - f, iy, ih, ui->dexScroll, total);
}

static void sk_dex_head(struct pd_ui* ui, struct pd_canvas* c, const char* name, int number, bool caught) {
    const struct sk_size z = sk_size();
    const int aw = z.strip > 30 ? 52 : 40, y = CONTENT_Y, bw = c->w - 2 * MARGIN - 2 * (aw + z.gap);
    char num[16];
    snprintf(num, sizeof num, "No.%03d", number);
    const int nw = pd_text_sized_width(num, 8, 8);
    sk_chip(ui, c, MARGIN, y, bw, z.strip, "", false, false, HIT_BACK);
    const bool on = ui->pressedId == HIT_BACK;
    pd_triangle(c, MARGIN + 9, y + z.strip / 2 - 6, 6, PD_LEFT, pd_chip_text(on));
    sk_text(c, MARGIN + 24, y, z.strip, bw - 24 - nw - 32, name, pd_chip_text(on), pd_chip_shadow(on), z.title);
    sk_text(c, MARGIN + bw - 10 - nw, y, z.strip, nw, num, pd_chip_text(on), pd_chip_shadow(on), 8);
    if (caught) ui_ball(c, MARGIN + bw - nw - 26, y + z.strip / 2 - 5, true);
    for (int i = 0; i < 2; i++) {
        const int x = MARGIN + bw + z.gap + i * (aw + z.gap), id = i ? HIT_DEX_NEXT : HIT_DEX_PREV;
        sk_chip(ui, c, x, y, aw, z.strip, "", false, false, id);
        pd_triangle(c, x + aw / 2 - 6, y + z.strip / 2 - 3, 6, i ? PD_DOWN : PD_UP, pd_chip_text(ui->pressedId == id));
    }
}

static void sk_dex_shut(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g) {
    const struct sk_size z = sk_size();
    ui->dexCursor = ui->dexOpen;
    ui->dexPages = 1u << PD_DEX_INFO;
    ui->dexPage = PD_DEX_INFO;
    skDex.shut = true;
    skDex.rows = 0;
    sk_dex_head(ui, c, "???", shown_number(g, lastNational, ui->dexOpen), false);
    const int y = CONTENT_Y + z.strip + z.gap, w = c->w - 2 * MARGIN, h = c->h - y, mid = y + h / 2;
    pd_list_box(c, MARGIN, y, w, h);
    pd_text_wrap_centered(c, MARGIN + 16, mid - 40, w - 32, 16, 2, pd_tr("You haven't seen this POKéMON yet."), PD_LABEL, PD_LABEL_SHADOW);
    sk_chip(ui, c, c->w / 2 - 70, mid, 140, z.row, pd_tr("SHOW IT"), false, !ui->barFocus, HIT_SPOIL_REVEAL);
}

struct sk_dex_view {
    const struct pd_dex_card* card;
    const struct pd_dex_entry* entry;
    const struct cartridge_moves* moves;
    const struct cartridge_links* links;
    const struct pd_spot* spots;
    bool stats;
};

static void sk_dex_facts(struct pd_canvas* c, const struct sk_dex_view* v, int y, int w, int h) {
    const struct pd_dex_card* card = v->card;
    const int size = w > 120 ? 96 : 64, x = MARGIN + 3, room = w - 6, bottom = y + h - 6;
    int ty = y + (w > 120 ? 8 : 6);
    if (card->pictureSize == PD_SPRITE) sk_picture(c, MARGIN + (w - size) / 2, ty, size, card->pixels, PD_SPRITE);
    else sk_picture(c, MARGIN + (w - 64) / 2, ty + (size - 64) / 2, 64, card->pixels, PD_ICON);
    ty += size + 4;
    char measures[48];
    snprintf(measures, sizeof measures, "%s", card->measurements);
    char* const split = strstr(measures, "  ");
    if (split && pd_text_sized_width(measures, 8, 8) > room) memmove(split, split + 1, strlen(split));
    const char* const category = pd_text_sized_width(card->category, 8, 8) > room ? v->entry->category : card->category;
    const char* const lines[] = { card->types, measures, category, v->entry->ability1, v->entry->ability2 };
    for (int i = 0; i < 5 && ty + 16 <= bottom; i++) {
        if (!lines[i] || !*lines[i]) continue;
        sk_text_mid(c, x, ty, room, 16, lines[i], i == 0 ? PD_VALUE : i < 2 ? PD_LABEL : PD_MUTED,
                    i == 0 ? PD_VALUE_SHADOW : i < 2 ? PD_LABEL_SHADOW : PD_MUTED_SHADOW, 8);
        ty += 17;
    }
}

static void sk_dex_info(struct pd_canvas* c, const struct sk_dex_view* v, int x, int y, int w, int h) {
    static const char* const STATS[6] = { "HP", "ATTACK", "DEFENSE", "SP. ATK", "SP. DEF", "SPEED" };
    static const char* const STATS1[5] = { "HP", "ATTACK", "DEFENSE", "SPEED", "SPECIAL" };
    const struct pd_dex_entry* e = v->entry;
    const int step = w > 260 ? 22 : 17, statsY = y + h - 8 - 3 * step, col = (w - 24) / 2;
    const int bottom = v->stats ? statsY - 6 : y + h - 8;
    const char* text = *e->description ? e->description : pd_tr("Species details unavailable for this cartridge.");
    const int lines = sk_wrap_lines(c, w - 24, 8, text), tall = bottom - y - 8;
    int lh = lines ? tall / lines : 16;
    lh = lh > 16 ? 16 : lh < 13 ? 13 : lh;
    pd_text_wrap(c, x + 12, y + 8, w - 24, lh, tall / lh, text, PD_LABEL, PD_LABEL_SHADOW);
    if (!v->stats) return;
    pd_fill(c, x + 10, statsY - 5, w - 20, 1, PD_DIVIDER);
    for (int i = 0; i < (e->gen1Stats ? 5 : 6); i++) {
        const int cx = x + 12 + i / 3 * (col + 4), cy = statsY + i % 3 * step;
        char value[12];
        snprintf(value, sizeof value, "%d", e->stats[i]);
        sk_text(c, cx, cy, 16, col - 32, pd_tr(e->gen1Stats ? STATS1[i] : STATS[i]), PD_LABEL, PD_LABEL_SHADOW, 8);
        sk_text_right(c, cx + col - 6, cy, 16, 26, value, PD_VALUE, PD_VALUE_SHADOW, 8);
    }
}

static void sk_dex_move(struct pd_canvas* c, const struct sk_dex_view* v, int levels, int i, int x, int y, int w, int h, struct sk_ink ink) {
    struct pd_dex_move_row row = {0};
    char tag[16] = "";
    cartridge_move_row(v->moves, i >= levels, i >= levels ? i - levels : i, &row);
    if (i >= levels && row.number) snprintf(tag, sizeof tag, "%s%02d", row.hm ? "HM" : "TM", row.number);
    else if (i < levels && row.number) snprintf(tag, sizeof tag, "Lv%d", row.number);
    else if (i < levels) snprintf(tag, sizeof tag, "%s", pd_tr("EVO."));
    sk_text(c, x + 8, y, h, 40, tag, ink.value, ink.valueShadow, 8);
    const int type = pd_text_sized_width(row.type, 8, 8);
    sk_text(c, x + 50, y, h, w - 66 - type, row.name, ink.text, ink.shadow, sk_size().num);
    sk_text_right(c, x + w - 8, y, h, type, row.type, ink.muted, ink.mutedShadow, 8);
}

static void sk_dex_link(struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s, const struct sk_dex_view* v, int i,
                        int x, int y, int w, int h, struct sk_ink ink) {
    const struct pd_dex_evolution* link = &v->links->links[i];
    const int other = link->to == v->links->species ? link->from : link->to;
    struct pd_dex_link_row row = {0};
    cartridge_link_row(v->links, i, &row);
    if (!pd_spoil_hides(g, s, other)) pd_draw_mon_icon(c, g, other, x + 6, y + (h - PD_ICON) / 2 - 1, false);
    sk_text(c, x + 46, y + h / 2 - 17, 16, w - 66, row.name, ink.text, ink.shadow, 8);
    sk_text(c, x + 46, y + h / 2, 16, w - 66, row.requirement, ink.value, ink.valueShadow, 8);
    pd_triangle(c, x + w - 14, y + h / 2 - 6, 6, PD_RIGHT, ink.muted);
}

static void sk_dex_spot(struct pd_canvas* c, const struct pd_game* g, const struct pd_spot* spot, int x, int y, int w, int h, struct sk_ink ink) {
    static const char* const HOW[] = { "GRASS", "SURF", "ROCK", "FISH" };
    char text[40];
    if (spot->minLevel == spot->maxLevel) snprintf(text, sizeof text, "%s  Lv%d", pd_tr(HOW[spot->method]), spot->minLevel);
    else snprintf(text, sizeof text, "%s  Lv%d-%d", pd_tr(HOW[spot->method]), spot->minLevel, spot->maxLevel);
    const int right = pd_text_sized_width(text, 8, 8);
    sk_text(c, x + 8, y, h, w - 24 - right, pd_mapsec_name(g, spot->mapsec), ink.text, ink.shadow, sk_size().num);
    sk_text_right(c, x + w - 8, y, h, right, text, ink.value, ink.valueShadow, 8);
}

static void sk_dex_entry(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s, const struct sk_dex_view* v) {
    static const char* const NAMES[SK_DEX_TOTAL] = { "INFO", "MOVES", "EVOLVE", "AREA" };
    const struct sk_size z = sk_size();
    const char* labels[SK_DEX_TOTAL];
    int ids[SK_DEX_TOTAL], n = 0, open = 0;
    ui->dexCursor = ui->dexOpen;
    ui->pageStrip = 0;
    skDex.shut = false;
    skDex.moves = v->moves;
    skDex.linkCount = ui->dexLinkCount;
    for (int i = 0; i < ui->dexLinkCount; i++) {
        const struct pd_dex_evolution* link = &v->links->links[i];
        skDex.links[i] = pd_dex_national(g, link->to == v->links->species ? link->from : link->to);
    }
    sk_dex_head(ui, c, v->card->name, v->card->number, v->card->caught);
    for (int i = 0; i < SK_DEX_TOTAL; i++) {
        if (!(ui->dexPages & (1u << SK_PAGES[i]))) continue;
        if (SK_PAGES[i] == ui->dexPage) open = n;
        ids[n] = HIT_DEX_PAGE + SK_PAGES[i];
        labels[n++] = pd_tr(NAMES[i]);
    }
    int y = CONTENT_Y + z.strip + z.gap;
    sk_strip(ui, c, MARGIN, y, c->w - 2 * MARGIN, labels, ids, n, open, -1);
    y += z.strip + z.gap;
    const int h = c->h - y, lw = z.strip > 30 ? 152 : 104, rx = MARGIN + lw + z.gap, rw = c->w - MARGIN - rx;
    pd_list_box(c, MARGIN, y, lw, h);
    sk_dex_facts(c, v, y, lw, h);
    const int f = pd_list_box(c, rx, y, rw, h), ix = rx + f, iy = y + f, ih = h - 2 * f;
    const int key = ui->dexOpen * PD_DEX_SECTIONS + ui->dexPage;
    if (ui->dexPaneKey != key) {
        ui->dexPaneKey = key;
        ui->dexPageScroll = ui->dexDetailRow = 0;
        ui->pageFollow = false;
    }
    const bool moves = ui->dexPage == PD_DEX_MOVES, links = ui->dexPage == PD_DEX_EVOLVE;
    const int levels = moves ? ui->dexLevelCount : 0;
    skDex.rows = moves ? levels + ui->dexMachineCount : links ? ui->dexLinkCount : ui->dexPage == PD_DEX_AREA ? ui->dexSpotCount : 0;
    if (ui->dexPage == PD_DEX_INFO) {
        sk_dex_info(c, v, rx, y, rw, h);
        return;
    }
    if (!skDex.rows) {
        sk_text(c, ix + 10, iy, z.row, rw - 2 * f - 20, pd_tr(links ? "No evolution links found." : moves ? "NONE" : "Not found in the wild."),
                PD_MUTED, PD_MUTED_SHADOW, 8);
        return;
    }
    if (ui->dexDetailRow >= skDex.rows) ui->dexDetailRow = skDex.rows - 1;
    const int rowH = links ? z.row : z.line, band = moves && ui->dexMachineCount ? 22 : 0;
    const int total = skDex.rows * rowH + band, iw = rw - 2 * f - (total > ih ? 10 : 0), at = ui->dexDetailRow;
    ui->dexPageScroll = sk_scroll(ui, ui->dexPageScroll, at * rowH + (at >= levels ? band : 0) - (at == levels ? band : 0),
                                  rowH + (at == levels ? band : 0), total, ih);
    ui_add_scroll_hit(ui, ix, iy, iw, ih, HIT_DEX_LIST);
    pd_clip(c, ix, iy, iw, ih);
    if (band) {
        const int by = iy + levels * rowH - ui->dexPageScroll;
        pd_fill(c, ix, by, iw, band, PD_ROW_SELECTED);
        sk_text(c, ix + 8, by, band, iw - 16, pd_tr("TM / HM"), PD_MUTED, PD_MUTED_SHADOW, 8);
    }
    for (int i = 0; i < skDex.rows; i++) {
        const int ry = iy + i * rowH + (i >= levels ? band : 0) - ui->dexPageScroll, id = HIT_DEX_DETAIL + i;
        if (ry + rowH <= iy) continue;
        if (ry >= iy + ih) break;
        const struct sk_ink ink = sk_row_face(c, ix, ry, iw, rowH, i == at || ui->pressedId == id, !ui->barFocus);
        if (moves) sk_dex_move(c, v, levels, i, ix, ry, iw, rowH, ink);
        else if (links) sk_dex_link(c, g, s, v, i, ix, ry, iw, rowH, ink);
        else sk_dex_spot(c, g, &v->spots[i], ix, ry, iw, rowH, ink);
        const int top = ry < iy ? iy : ry, bottom = ry + rowH > iy + ih ? iy + ih : ry + rowH;
        ui_add_scroll_hit(ui, ix, top, iw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, rx + rw - f, iy, ih, ui->dexPageScroll, total);
}

static void sk_dex_detail(struct pd_ui* ui, int row, bool jump) {
    if (row < 0 || row >= skDex.rows) return;
    ui->dexDetailRow = row;
    if (ui->dexPage == PD_DEX_EVOLVE && row < skDex.linkCount && skDex.links[row] > 0) {
        ui->dexOpen = skDex.links[row];
        ui->dexPage = PD_DEX_INFO;
    } else if (ui->dexPage == PD_DEX_MOVES && skDex.moves) {
        const struct pd_level_move m = skDex.moves->levels[row < ui->dexLevelCount ? row : 0];
        if (row < ui->dexLevelCount && pd_spoil_move_ahead(skDex.moves->species, m.level, m.move)) {
            pd_spoil_reveal_move(skDex.moves->species, m.level, m.move);
        } else if (jump) {
            ui->dexDetailRow = row < ui->dexLevelCount && ui->dexMachineCount ? ui->dexLevelCount : 0;
            ui->pageFollow = true;
        }
    }
}

static bool sk_dex_entry_control(struct pd_ui* ui, int dx, int dy, bool accept, bool next) {
    if (next) return ui_dex_act(ui, HIT_DEX_NEXT) || true;
    int page = 0;
    for (int i = 0; i < SK_DEX_TOTAL; i++)
        if (SK_PAGES[i] == ui->dexPage) page = i;
    for (int i = page + dx; dx && i >= 0 && i < SK_DEX_TOTAL; i += dx) {
        if (!(ui->dexPages & (1u << SK_PAGES[i]))) continue;
        ui_dex_act(ui, HIT_DEX_PAGE + SK_PAGES[i]);
        return true;
    }
    if (accept) {
        if (skDex.shut) ui_dex_act(ui, HIT_SPOIL_REVEAL);
        else sk_dex_detail(ui, ui->dexDetailRow, true);
        return true;
    }
    if (!dy) return true;
    if (ui->dexPage == PD_DEX_INFO) return ui_dex_act(ui, dy > 0 ? HIT_DEX_NEXT : HIT_DEX_PREV) || true;
    if (dy > 0 && ui->dexDetailRow >= skDex.rows - 1) return false;
    ui->dexDetailRow += ui->dexDetailRow + dy < 0 ? 0 : dy;
    ui->pageFollow = true;
    return true;
}

bool pd_ui_dex_split_control(struct pd_ui* ui, int dx, int dy, bool accept, bool select) {
    if (ui->dexOpen) return sk_dex_entry_control(ui, dx, dy, accept, select);
    if (select) return !skDex.region || ui_dex_act(ui, HIT_DEX_TOGGLE);
    int open = 0;
    for (int i = 0; i < DEX_FILTERS; i++)
        if (SK_FILTERS[i] == ui->dexFilter) open = i;
    const int last = ui->pageStrip && skDex.region ? DEX_FILTERS : DEX_FILTERS - 1;
    int at = (ui->pageStrip ? ui->pageStrip - 1 : open) + dx;
    at = at < 0 ? 0 : at > last ? last : at;
    if (dx && at < DEX_FILTERS && at != open) ui_dex_act(ui, HIT_DEX_FILTER + SK_FILTERS[at]);
    if (ui->pageStrip) {
        ui->pageStrip = at + 1;
        if (accept && at == DEX_FILTERS) return ui_dex_act(ui, HIT_DEX_TOGGLE);
        if (accept || dy > 0) {
            ui->pageStrip = 0;
            ui->pageFollow = true;
            return lastCount > 0;
        }
        return true;
    }
    if (dx > 0 && open == DEX_FILTERS - 1 && skDex.region) ui->pageStrip = DEX_FILTERS + 1;
    if (dx) return true;
    if (dy < 0 && (!lastCount || sk_dex_at(ui) == 0)) ui->pageStrip = open + 1;
    else if (dy > 0 && (!lastCount || sk_dex_at(ui) == lastCount - 1)) return false;
    else if (dy) {
        ui->dexCursor = lastList[sk_dex_at(ui) + dy];
        ui->pageFollow = true;
    } else if (accept && lastCount) ui_dex_act(ui, HIT_DEX_ROW + lastList[sk_dex_at(ui)]);
    return true;
}

bool ui_dex_step(struct pd_ui* ui, int dir) {
    int at = 0;
    if (ui->dexOpen) {
        for (int i = 0; i < SK_DEX_TOTAL; i++)
            if (SK_PAGES[i] == ui->dexPage) at = i;
        do at = (at + SK_DEX_TOTAL + dir) % SK_DEX_TOTAL;
        while (!(ui->dexPages & (1u << SK_PAGES[at])));
        return ui_dex_act(ui, HIT_DEX_PAGE + SK_PAGES[at]);
    }
    for (int i = 0; i < DEX_FILTERS; i++)
        if (SK_FILTERS[i] == ui->dexFilter) at = i;
    if (ui->pageStrip == DEX_FILTERS + 1) at = DEX_FILTERS;
    const int stops = DEX_FILTERS + skDex.region;
    at = (at + stops + dir) % stops;
    ui->pageStrip = at == DEX_FILTERS ? DEX_FILTERS + 1 : 0;
    if (at == DEX_FILTERS) {
        ui->barFocus = false;
        return true;
    }
    return SK_FILTERS[at] == ui->dexFilter || ui_dex_act(ui, HIT_DEX_FILTER + SK_FILTERS[at]);
}
