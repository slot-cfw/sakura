static struct {
    int rows[MAX_ENTRIES], count, toggle;
    bool bosses;
} skGuide;

static const char* sk_reveal_label(const struct pd_ui* ui, const struct view_entry* e, int level) {
    if (level >= steps(e)) return "";
    return e->hint && !level && !ui->settings->noGuideHints ? "HINT" : "ANSWER";
}

static int sk_guide_body(const struct pd_ui* ui, int i, int w, int* hintLines, int* answerLines) {
    const struct view_entry* e = &entries[i];
    *hintLines = *answerLines = 0;
    if (ui->guideOpen != i) return 0;
    if (ui->guideLevel >= 1 && e->hint) *hintLines = pd_text_wrap(NULL, 0, 0, w, 16, 4, e->hint, 0, 0);
    if (ui->guideLevel >= steps(e) && steps(e)) *answerLines = pd_text_wrap(NULL, 0, 0, w, 16, 6, e->answer, 0, 0);
    const int lines = *hintLines + *answerLines;
    return lines ? lines * 16 + (*hintLines && *answerLines ? 4 : 0) + 4 : 0;
}

static void sk_guide_hit(struct pd_ui* ui, int x, int y, int w, int h, int top, int bottom, int id) {
    const int y0 = y < top ? top : y, y1 = y + h > bottom ? bottom : y + h;
    if (y1 > y0) ui_add_scroll_hit(ui, x, y0, w, y1 - y0, id);
}

static int sk_guide_pin(struct pd_ui* ui, struct pd_canvas* c, int i, int right, int y, int top, int bottom) {
    const struct sk_size z = sk_size();
    const struct view_entry* e = &entries[i];
    const char* const label = pd_tr(pinned_row(ui, e) ? "UNPIN" : "PIN");
    const int least = z.corner - 4, tw = pd_text_sized_width(label, 8, 8) + 16, w = tw > least ? tw : least, x = right - w;
    const bool ready = !ui->wildPinBlocked, on = pinned_row(ui, e) || ui->pressedId == HIT_GUIDE_PIN + i;
    const uint32_t* before = ready ? NULL : ui_save_rect(c, x, y + 3, w, z.row - 7);
    pd_chip_face(c, x, y + 3, w, z.row - 7, on);
    sk_text_mid(c, x, y + 3, w, z.row - 7, label, pd_chip_text(on), pd_chip_shadow(on), 8);
    if (before) ui_fade_rect(c, before, x, y + 3, w, z.row - 7, 115);
    sk_guide_hit(ui, x, y, w, z.row, top, bottom, ready ? HIT_GUIDE_PIN + i : HIT_GUIDE_PIN_OFF);
    return x - 10;
}

static void sk_guide_row(struct pd_ui* ui, struct pd_canvas* c, int i, int x, int y, int w, int h, int top, int bottom) {
    const struct sk_size z = sk_size();
    const struct view_entry* e = &entries[i];
    const bool at = i == ui->guideRowFocus, open = ui->guideOpen == i, pressed = ui->pressedId == HIT_GUIDE_ROW + i;
    const struct sk_ink ink = sk_row_face(c, x, y, w, h, at || open || pressed, pressed || (at && !ui->barFocus && !ui->pageStrip));
    sk_guide_hit(ui, x, y, w, h, top, bottom, HIT_GUIDE_ROW + i);
    int tx = x + 10, right = x + w - 10;
    if (e->species || e->unseen) {
        const uint32_t* px = e->species ? pd_mon_icon_pixels(ui->drawnGame, e->species, false) : NULL;
        if (px) sk_picture(c, x + 6, y + (z.row - PD_ICON) / 2 - 1, PD_ICON, px, PD_ICON);
        else sk_text_mid(c, x + 6, y, PD_ICON, z.row, "?", ink.muted, ink.mutedShadow, 14);
        tx = x + 46;
    }
    if (e->pinSpecies) right = sk_guide_pin(ui, c, i, right + 4, y, top, bottom);
    const char* const tag = sk_reveal_label(ui, e, open ? ui->guideLevel : 0);
    if (*tag) {
        const int tw = pd_text_sized_width(pd_tr(tag), 8, 8);
        sk_text_right(c, right, y, z.row, tw, pd_tr(tag), ink.muted, ink.mutedShadow, 8);
        right -= tw + 10;
    }
    if (e->high) {
        char text[24];
        snprintf(text, sizeof text, "%d%%", e->share);
        sk_text_right(c, right, y, z.row, 40, text, ink.text, ink.shadow, 8);
        right -= pd_text_sized_width("100%", 8, 8) + 8;
        if (e->low == e->high) snprintf(text, sizeof text, "Lv %d", e->low);
        else snprintf(text, sizeof text, "Lv %d-%d", e->low, e->high);
        sk_text_right(c, right, y, z.row, 80, text, ink.muted, ink.mutedShadow, 8);
        right -= pd_text_sized_width(text, 8, 8) + 8;
    } else if (*e->detail) {
        const int dw = pd_text_sized_width(e->detail, 8, 8);
        sk_text_right(c, right, y, z.row, dw, e->detail, ink.text, ink.shadow, 8);
        right -= dw + 8;
    }
    if (e->owned) {
        ui_ball(c, right - 10, y + z.row / 2 - 5, true);
        right -= 16;
    }
    sk_text(c, tx, y, z.row, right - tx, e->title, ink.text, ink.shadow, z.num);
    int hint, answer, ly = y + z.row - 6;
    if (!sk_guide_body(ui, i, w - 20, &hint, &answer)) return;
    if (hint) {
        pd_text_wrap(c, x + 10, ly, w - 20, 16, 4, e->hint, ink.muted, ink.mutedShadow);
        ly += hint * 16 + 4;
    }
    if (answer) pd_text_wrap(c, x + 10, ly, w - 20, 16, 6, e->answer, ink.text, ink.shadow);
}

static int sk_guide_head(struct pd_ui* ui, struct pd_canvas* c, int y) {
    const struct sk_size z = sk_size();
    if (!sectionCount || sections[0].count) return y;
    int w = c->w - 2 * MARGIN;
    if (skGuide.toggle >= 0) {
        const struct view_entry* e = &entries[skGuide.toggle];
        char text[96];
        snprintf(text, sizeof text, "%s: %s", e->title, e->detail);
        const int most = w * 45 / 100, tw = pd_text_sized_width(text, 8, 8) + 24, bw = tw > most ? most : tw;
        sk_chip(ui, c, MARGIN + w - bw, y, bw, z.strip, "", ui->settings->wildUncaught,
                !ui->barFocus && ui->pageStrip == ui->guidePageCount + 1, HIT_GUIDE_ROW + skGuide.toggle);
        const bool on = ui->settings->wildUncaught || ui->pressedId == HIT_GUIDE_ROW + skGuide.toggle;
        sk_text_mid(c, MARGIN + w - bw + 4, y, bw - 8, z.strip, text, pd_chip_text(on), pd_chip_shadow(on), 8);
        w -= bw + z.gap;
    }
    pd_chip_face(c, MARGIN, y, w, z.strip, false);
    sk_text(c, MARGIN + 12, y, z.strip, w - 24, pd_tr(sections[0].heading), pd_chip_text(false), pd_chip_shadow(false), z.title);
    return y + z.strip + z.gap;
}

static bool sk_guide_section(int si) {
    const struct view_section* sec = &sections[si];
    if (!si && !sec->count) return false;
    return *sec->note || sec->count > (skGuide.toggle >= sec->first && skGuide.toggle < sec->first + sec->count);
}

static void sk_guide_list(struct pd_ui* ui, struct pd_canvas* c, int y) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, h = c->h - y, headH = z.strip >= 38 ? 24 : 20;
    const int f = pd_list_box(c, x, y, w, h), ix = x + f, iy = y + f, ih = h - 2 * f, tw = w - 2 * f - 30;
    ui_add_scroll_hit(ui, ix, iy, w - 2 * f, ih, HIT_GUIDE_LIST);
    if (!skGuide.count) {
        ui->guideScroll = 0;
        ui->guideRowFocus = -1;
        const char* note = "";
        for (int i = 0; i < sectionCount; i++)
            if (*sections[i].note) note = sections[i].note;
        pd_text_wrap(c, ix + 12, iy + 10, tw, 16, 4, pd_tr(note), PD_MUTED, PD_MUTED_SHADOW);
        return;
    }
    int total = 0, focusTop = 0, focusH = 0, hint, answer;
    for (int si = 0; si < sectionCount; si++) {
        const struct view_section* sec = &sections[si];
        if (!sk_guide_section(si)) continue;
        int from = total;
        if (*sec->heading) total += headH;
        if (*sec->note) total += 16 * pd_text_wrap(NULL, 0, 0, tw, 16, 3, pd_tr(sec->note), 0, 0) + 8;
        for (int i = sec->first; i < sec->first + sec->count; i++) {
            if (entries[i].toggle) continue;
            const int rh = z.row + sk_guide_body(ui, i, tw + 10 - 10, &hint, &answer);
            if (i == ui->guideRowFocus) focusTop = from, focusH = total + rh - from;
            total += rh;
            from = total;
        }
    }
    ui->guideScroll = sk_scroll(ui, ui->guideScroll, focusTop, focusH, total, ih);
    const int iw = w - 2 * f - 10, bottom = iy + ih;
    pd_clip(c, ix, iy, iw, ih);
    int cy = iy - ui->guideScroll;
    for (int si = 0; si < sectionCount; si++) {
        const struct view_section* sec = &sections[si];
        if (!sk_guide_section(si)) continue;
        if (*sec->heading) {
            if (cy + headH > iy && cy < bottom) {
                pd_fill(c, ix, cy, iw, headH, pd_mix(PD_ROW_SELECTED, pd_style ? pd_style->well : PD_DIVIDER, 128));
                sk_text(c, ix + 10, cy, headH, iw - 20, pd_tr(sec->heading), PD_LABEL, PD_LABEL_SHADOW, 8);
            }
            cy += headH;
        }
        if (*sec->note) cy += 16 * pd_text_wrap(c, ix + 10, cy + 4, tw, 16, 3, pd_tr(sec->note), PD_MUTED, PD_MUTED_SHADOW) + 8;
        for (int i = sec->first; i < sec->first + sec->count; i++) {
            if (entries[i].toggle) continue;
            const int rh = z.row + sk_guide_body(ui, i, iw - 20, &hint, &answer);
            if (cy + rh > iy && cy < bottom) sk_guide_row(ui, c, i, ix, cy, iw, rh, iy, bottom);
            cy += rh;
        }
    }
    pd_unclip(c);
    ui_list_rail(ui, c, x + w - f, iy, ih, ui->guideScroll, total);
}

static void sk_boss_to(struct pd_ui* ui, int boss) {
    if (boss == ui->guideBoss) return;
    ui->guideBoss = boss;
    ui->guideRowFocus = -1;
    ui->guideSettled = ui->guideDragged = false;
    memset(ui->guideShown, 0, sizeof ui->guideShown);
}

static const uint32_t* sk_boss_picture(const struct pd_game* g, int species) {
    static struct {
        unsigned rom;
        int species;
        bool ok;
        uint32_t px[PD_SPRITE * PD_SPRITE];
    } kept[2 * PD_TEAM_MAX];
    static int next;
    const unsigned rom = pd_rom_id(g);
    const int count = (int) (sizeof kept / sizeof *kept);
    for (int i = 0; i < count; i++)
        if (kept[i].species == species && kept[i].rom == rom) return kept[i].ok ? kept[i].px : NULL;
    const int at = next;
    next = (next + 1) % count;
    kept[at].rom = rom;
    kept[at].species = species;
    kept[at].ok = pd_dex_sprite(g, species, kept[at].px);
    return kept[at].ok ? kept[at].px : NULL;
}

static int sk_boss_types(struct pd_canvas* c, const struct pd_game* g, int species, int x, int y) {
    int one, two;
    pd_species_types(g, species, &one, &two);
    if (one == 255 || one == PD_TYPE_NONE) return 0;
    int w = ui_type_badge_for(c, x, y, g, one);
    if (two != one && two != PD_TYPE_NONE) w += 3 + ui_type_badge_for(c, x + w + 3, y, g, two);
    return w;
}

static void sk_boss_prompt(const struct pd_ui* ui, struct pd_canvas* c, const struct view_entry* e, int level, int x, int y, int w,
                           uint32_t ink, uint32_t shade) {
    const char* const next = sk_reveal_label(ui, e, level);
    if (*next) sk_text_mid(c, x + 4, y, w - 8, 18, pd_tr(*next == 'H' ? "SHOW HINT" : "SHOW ANSWER"), ink, shade, 8);
}

static void sk_boss_card(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, int i, int level, int x, int y, int w, int h, bool on) {
    const struct sk_size z = sk_size();
    const struct view_entry* e = &entries[i];
    const bool big = z.strip >= 38, shown = level >= steps(e);
    const uint32_t ink = pd_chip_text(on), shade = pd_chip_shadow(on), dim = on ? ink : PD_MUTED, dimShade = on ? shade : PD_MUTED_SHADOW;
    char lv[16], name[40];
    snprintf(lv, sizeof lv, "Lv %d", e->mon.level);
    pd_chip_face(c, x, y, w, h, on);
    if (!shown) {
        sk_text_mid(c, x, y + (big ? 12 : 6), w, 40, "?", dim, dimShade, 24);
        sk_text_mid(c, x, y + (big ? 60 : 48), w, 16, lv, ink, shade, 8);
        if (level) {
            const int tw = sk_boss_types(NULL, g, e->mon.species, 0, 0);
            sk_boss_types(c, g, e->mon.species, x + (w - tw) / 2, y + (big ? 84 : 68));
        }
        sk_boss_prompt(ui, c, e, level, x, y + h - (big ? 28 : 24), w, dim, dimShade);
        return;
    }
    const uint32_t* px = sk_boss_picture(g, e->mon.species);
    const int tx = x + (big ? 70 : 49), room = x + w - (big ? 6 : 3) - tx;
    if (px) sk_picture(c, x + (big ? 4 : -9), y + (big ? 4 : -4), PD_SPRITE, px, PD_SPRITE);
    sk_text(c, tx, y + (big ? 12 : 10), 18, room, pd_species_name(g, e->mon.species, name, sizeof name), ink, shade, z.num);
    sk_text(c, tx, y + (big ? 32 : 28), 16, room, lv, dim, dimShade, 8);
    if (sk_boss_types(NULL, g, e->mon.species, 0, 0) <= room) sk_boss_types(c, g, e->mon.species, tx, y + (big ? 52 : 46));
    const int step = big ? 20 : 16;
    int at = y + (big ? 74 : 60);
    for (int k = 0; k < 4; k++) {
        if (!e->mon.moves[k]) continue;
        sk_text(c, x + 10, at, 16, w - 18, pd_move_name(g, e->mon.moves[k], name, sizeof name), ink, shade, 8);
        at += step;
    }
    if (e->mon.item && at + 18 <= y + h) sk_text(c, x + 10, at + 2, 16, w - 18, pd_item_name(g, e->mon.item), dim, dimShade, 8);
}

static void sk_boss_small(struct pd_canvas* c, const struct pd_game* g, int i, int level, int x, int y, int w, int h, bool on) {
    const struct view_entry* e = &entries[i];
    const uint32_t ink = pd_chip_text(on), shade = pd_chip_shadow(on), dim = on ? ink : PD_MUTED, dimShade = on ? shade : PD_MUTED_SHADOW;
    const bool shown = level >= steps(e);
    const int tx = x + 44, room = x + w - 6 - tx;
    char lv[16], name[40];
    snprintf(lv, sizeof lv, "Lv %d", e->mon.level);
    pd_chip_face(c, x, y, w, h, on);
    const uint32_t* px = shown ? pd_mon_icon_pixels(g, e->mon.species, false) : NULL;
    if (px) sk_picture(c, x + 6, y + (h - PD_ICON) / 2 - 2, PD_ICON, px, PD_ICON);
    else sk_text_mid(c, x + 6, y, PD_ICON, h, "?", dim, dimShade, 14);
    if (shown) sk_text(c, tx, y + h / 2 - 17, 16, room, pd_species_name(g, e->mon.species, name, sizeof name), ink, shade, 8);
    sk_text(c, tx, shown ? y + h / 2 - 1 : y + h / 2 - 9, 16, room, lv, shown ? dim : ink, shown ? dimShade : shade, 8);
}

static void sk_boss_panel(const struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, int i, int level, int x, int y, int w, int h) {
    const struct sk_size z = sk_size();
    const struct view_entry* e = &entries[i];
    const bool big = z.strip >= 38;
    pd_list_box(c, x, y, w, h);
    if (level < steps(e)) {
        const int tw = level ? sk_boss_types(NULL, g, e->mon.species, 0, 0) : 0, ty = y + h / 2;
        if (tw) sk_boss_types(c, g, e->mon.species, x + (w - tw) / 2, ty - 16);
        sk_boss_prompt(ui, c, e, level, x, tw ? ty + 2 : ty - 9, w, PD_LABEL, PD_LABEL_SHADOW);
        return;
    }
    char name[40];
    const int step = big ? 18 : 15, top = y + (h - 3 * step) / 2 - 1, half = (w - 24) / 2;
    const char* const who = pd_species_name(g, e->mon.species, name, sizeof name);
    sk_text(c, x + 12, top, step, half, who, PD_LABEL, PD_LABEL_SHADOW, z.num);
    const int nw = sk_text_width(who, z.num, half) + 8;
    const int tw = sk_boss_types(c, g, e->mon.species, x + 12 + nw, top + (step - 12) / 2) + nw + 8;
    if (e->mon.item) sk_text_right(c, x + w - 12, top, step, w - 24 - tw, pd_item_name(g, e->mon.item), PD_MUTED, PD_MUTED_SHADOW, 8);
    for (int k = 0; k < 4; k++)
        if (e->mon.moves[k])
            sk_text(c, x + 12 + k % 2 * half, top + (1 + k / 2) * step, step, half - 6, pd_move_name(g, e->mon.moves[k], name, sizeof name),
                    PD_LABEL, PD_LABEL_SHADOW, 8);
}

static int sk_boss_columns(int count) { return count > 4 ? 3 : count == 4 ? 2 : count; }

static void sk_boss_page(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, int si, int y, int w, int h) {
    static const char DOT[] = " · ";
    const struct sk_size z = sk_size();
    const struct view_section* sec = &sections[si];
    const int x = MARGIN, headH = z.strip + 8;
    char note[160], first[32];
    const char* title = pd_tr(sec->heading);
    snprintf(first, sizeof first, pd_tr("NEXT: %s"), "");
    if (*first && !strncmp(title, first, strlen(first))) title += strlen(first);
    pd_chip_face(c, x, y, w, headH, false);
    if (!sec->count) {
        sk_text(c, x + 12, y, headH, w - 24, title, pd_chip_text(false), pd_chip_shadow(false), z.title);
        pd_list_box(c, x, y + headH + z.gap, w, h - headH - z.gap);
        pd_text_wrap(c, x + 14, y + headH + z.gap + 12, w - 28, 16, 4, pd_tr(sec->note), PD_MUTED, PD_MUTED_SHADOW);
        return;
    }
    snprintf(note, sizeof note, "%s", sec->note);
    const char* ends[3] = { "", "", "" };
    for (int k = 0; k < 3; k++) {
        char* cut = NULL;
        for (char* p = strstr(note, DOT); p; p = strstr(p + 1, DOT)) cut = p;
        if (!cut) break;
        *cut = 0;
        ends[k] = cut + sizeof DOT - 1;
    }
    const int half = headH / 2, r0 = pd_text_sized_width(ends[1], 8, 8), r1 = pd_text_sized_width(ends[0], 8, 8);
    sk_text_right(c, x + w - 12, y + 2, half, w / 2, ends[1], pd_chip_text(false), pd_chip_shadow(false), 8);
    sk_text_right(c, x + w - 12, y + half - 2, half, w / 2, ends[0], PD_MUTED, PD_MUTED_SHADOW, 8);
    sk_text(c, x + 12, y + 2, half, w - 32 - (r0 < w / 2 ? r0 : w / 2), title, pd_chip_text(false), pd_chip_shadow(false), z.title);
    sk_text(c, x + 12, y + half - 2, half, w - 32 - (r1 < w / 2 ? r1 : w / 2), note, PD_MUTED, PD_MUTED_SHADOW, 8);

    const int top = y + headH + z.gap, room = h - headH - z.gap, n = sec->count < PD_TEAM_MAX ? sec->count : PD_TEAM_MAX;
    const int cols = sk_boss_columns(n), panelH = n > 3 ? z.strip >= 38 ? 68 : 54 : 0;
    const int ch = panelH ? (room - panelH - 2 * z.gap) / 2 : room, cw = (w - z.gap * (cols - 1)) / cols;
    const bool here = si == ui->guideBoss, still = here && ui->guideSettled;
    for (int k = 0; k < n; k++) {
        const int i = sec->first + k, cx = x + k % cols * (cw + z.gap), cy = top + k / cols * (ch + z.gap), level = here ? ui->guideShown[k] : 0;
        const bool on = ui->pressedId == HIT_GUIDE_ROW + i || (here && i == ui->guideRowFocus && !ui->barFocus && !ui->pageStrip);
        if (panelH) sk_boss_small(c, g, i, level, cx, cy, cw, ch, on);
        else sk_boss_card(ui, c, g, i, level, cx, cy, cw, ch, on);
        if (still) ui_add_scroll_hit(ui, cx, cy, cw, ch, HIT_GUIDE_ROW + i);
    }
    const int at = here && ui->guideRowFocus >= sec->first ? ui->guideRowFocus - sec->first : 0;
    if (panelH) sk_boss_panel(ui, c, g, sec->first + at, here ? ui->guideShown[at] : 0, x, y + h - panelH, w, panelH);
}

static void sk_bosses(struct pd_ui* ui, struct pd_canvas* c, int y) {
    const int h = c->h - y, page = h + sk_size().gap, last = sectionCount - 1, w = c->w - 2 * MARGIN - (last ? 10 : 0);
    if (ui->guideBoss > last) sk_boss_to(ui, last);
    ui->guideScroll = ui_clamp_scroll(ui->guideScroll, last * page + h, h);
    const int off = ui->guideScroll - ui->guideBoss * page;
    if (ui->touching) {
        ui->guideDragged |= off != 0;
    } else if (off && (ui->guideDragged || ui->guideSettled)) {
        ui->guideDragged = false;
        const int to = (ui->guideScroll + (off > 0 ? page * 7 / 8 : page / 8)) / page;
        sk_boss_to(ui, to > last ? last : to);
    }
    if (!ui->touching) {
        const int left = ui->guideBoss * page - ui->guideScroll;
        ui->guideScroll += abs(left) < 4 ? left : left / 2;
    }
    ui->guideSettled = ui->guideScroll == ui->guideBoss * page;
    const struct view_section* sec = &sections[ui->guideBoss];
    if (ui->guideRowFocus < sec->first || ui->guideRowFocus >= sec->first + sec->count) ui->guideRowFocus = sec->count ? sec->first : -1;
    ui_add_scroll_hit(ui, MARGIN, y, w, h, HIT_GUIDE_LIST);
    pd_clip(c, 0, y, c->w, h);
    for (int i = 0; i <= last; i++) {
        const int py = y + i * page - ui->guideScroll;
        if (py < c->h && py + h > y) sk_boss_page(ui, c, ui->drawnGame, i, py, w, h);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, c->w - MARGIN, y, h, ui->guideScroll, last * page + h);
}

static bool sk_guide(struct pd_ui* ui, struct pd_canvas* c, const char* const* labels) {
    if (!sk_fits(c)) return false;
    int ids[MAX_PAGES];
    ui->guideWide = true;
    sk_enter(ui);
    skGuide.count = 0;
    skGuide.toggle = -1;
    skGuide.bosses = sectionCount && sections[0].boss;
    for (int i = 0; i < entryCount; i++) {
        if (entries[i].toggle) skGuide.toggle = i;
        else skGuide.rows[skGuide.count++] = i;
    }
    for (int i = 0; i < ui->guidePageCount; i++) ids[i] = HIT_GUIDE_PAGE + i;
    if (ui->pageStrip == ui->guidePageCount + 1 && skGuide.toggle < 0) ui->pageStrip = 0;
    sk_strip(ui, c, MARGIN, CONTENT_Y, c->w - 2 * MARGIN, labels, ids, ui->guidePageCount, ui->guidePage,
             ui->barFocus ? -1 : ui->pageStrip - 1);
    const int y = CONTENT_Y + sk_size().strip + sk_size().gap;
    if (skGuide.bosses) {
        sk_bosses(ui, c, y);
        return true;
    }
    if (skGuide.count && (ui->guideRowFocus < 0 || ui->guideRowFocus == skGuide.toggle)) {
        ui->guideRowFocus = skGuide.rows[0];
        ui->pageFollow = true;
    }
    sk_guide_list(ui, c, sk_guide_head(ui, c, y));
    return true;
}

static bool sk_boss_reveal(struct pd_ui* ui, int i) {
    if (!ui->guideWide || !entries[i].boss) return false;
    const int at = i - sections[ui->guideBoss].first, all = steps(&entries[i]);
    ui->guideRowFocus = i;
    ui->pageStrip = 0;
    if (at < 0 || at >= PD_TEAM_MAX) return true;
    ui->guideShown[at] = ui->guideShown[at] >= all ? 0 : ui->settings->noGuideHints ? all : ui->guideShown[at] + 1;
    return true;
}

static bool sk_boss_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    const struct view_section* sec = &sections[ui->guideBoss];
    const int cols = sk_boss_columns(sec->count), at = ui->guideRowFocus - sec->first, to = at + dy * cols;
    if (accept) {
        if (sec->count) ui_guide_act(ui, HIT_GUIDE_ROW + ui->guideRowFocus);
    } else if (dx) {
        if (sec->count && at + dx >= 0 && at + dx < sec->count && (at + dx) / cols == at / cols) ui->guideRowFocus += dx;
    } else if (dy && sec->count > 3 && to >= 0 && at / cols + dy <= (sec->count - 1) / cols) {
        ui->guideRowFocus = sec->first + (to < sec->count ? to : sec->count - 1);
    } else if (dy < 0) {
        if (ui->guideBoss) sk_boss_to(ui, ui->guideBoss - 1);
        else ui->pageStrip = ui->guidePage + 1;
    } else if (dy > 0) {
        if (ui->guideBoss >= sectionCount - 1) return false;
        sk_boss_to(ui, ui->guideBoss + 1);
    }
    return true;
}

bool pd_ui_guide_wide_control(struct pd_ui* ui, int dx, int dy, bool accept, bool filter) {
    const int tabs = ui->guidePageCount;
    if (filter) {
        if (skGuide.toggle >= 0) ui_guide_act(ui, HIT_GUIDE_ROW + skGuide.toggle);
        return true;
    }
    if (ui->pageStrip && ui->pageStrip <= tabs) {
        const int to = ui->guidePage + dx;
        if (dx && to >= 0 && to < tabs) ui_guide_act(ui, HIT_GUIDE_PAGE + to);
        ui->pageStrip = ui->guidePage + 1;
        if (!accept && dy <= 0) return true;
        ui->pageStrip = skGuide.toggle >= 0 ? tabs + 1 : 0;
        return ui->pageStrip || skGuide.count || skGuide.bosses;
    }
    if (ui->pageStrip) {
        if (accept) ui_guide_act(ui, HIT_GUIDE_ROW + skGuide.toggle);
        else if (dy < 0) ui->pageStrip = ui->guidePage + 1;
        else if (dy > 0) {
            ui->pageStrip = 0;
            return skGuide.count > 0;
        }
        return true;
    }
    if (skGuide.bosses) return sk_boss_control(ui, dx, dy, accept);
    int at = 0;
    for (int i = 0; i < skGuide.count; i++)
        if (skGuide.rows[i] == ui->guideRowFocus) at = i;
    ui->pageFollow = true;
    if (accept && skGuide.count) {
        const int i = ui->guideRowFocus, all = steps(&entries[i]);
        const bool pin = entries[i].pinSpecies && (!all || (ui->guideOpen == i && ui->guideLevel >= all));
        ui_guide_act(ui, (pin ? HIT_GUIDE_PIN : HIT_GUIDE_ROW) + i);
    } else if (dy > 0) {
        if (at >= skGuide.count - 1) return false;
        ui->guideRowFocus = skGuide.rows[at + 1];
    } else if (dy < 0) {
        if (at) ui->guideRowFocus = skGuide.rows[at - 1];
        else ui->pageStrip = skGuide.toggle >= 0 ? tabs + 1 : ui->guidePage + 1;
    }
    return true;
}

static bool sk_guide_notice(struct pd_ui* ui, struct pd_canvas* c, const char* text) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, by = c->h - MARGIN - z.strip, y = CONTENT_Y + z.strip + z.gap;
    pd_fill(c, 0, 0, c->w, c->h, pd_style ? pd_style->well : pd_backdrop_colors[0]);
    ui_add_hit(ui, 0, 0, c->w, c->h, HIT_SCRIM);
    pd_chip_face(c, x, CONTENT_Y, w, z.strip, false);
    sk_text(c, x + 12, CONTENT_Y, z.strip, w - 24, pd_tr("BEFORE YOU READ"), pd_chip_text(false), pd_chip_shadow(false), z.title);
    pd_list_box(c, x, y, w, by - z.gap - y);
    const char* const more = pd_tr("HERE and BOSS come straight from the game's own data.");
    const int lines = sk_wrap_lines(c, w - 28, 7, text), all = lines + (*more ? sk_wrap_lines(c, w - 28, 2, more) + 1 : 0);
    const int top = y + (by - z.gap - y - all * 17) / 2;
    pd_text_wrap_centered(c, x + 14, top, w - 28, 17, 7, text, PD_LABEL, PD_LABEL_SHADOW);
    if (*more) pd_text_wrap_centered(c, x + 14, top + (lines + 1) * 17, w - 28, 17, 2, more, PD_MUTED, PD_MUTED_SHADOW);
    sk_chip(ui, c, x, by, w, z.strip, pd_tr("OK"), true, false, HIT_NOTICE_OK);
    ui->guideNoticeConfirm = true;
    return true;
}
