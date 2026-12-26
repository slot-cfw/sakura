static struct {
    bool withdraw, ready, swap, seek;
} skBox;

static int sk_box_slots(const struct pd_boxes* b) { return b->slots ? b->slots : PD_BOX_SLOTS; }
static int sk_box_columns(const struct pd_boxes* b) { return b->list ? 5 : PD_BOX_COLUMNS; }

static int sk_box_free(const struct pd_boxes* b) {
    for (int i = 0; i < sk_box_slots(b); i++)
        if (!b->has[i]) return i;
    return -1;
}

static int sk_box_snap(const struct pd_boxes* b, int slot) { return b->list && !b->has[slot] ? sk_box_free(b) : slot; }

static void sk_box_order(struct pd_ui* ui, enum pd_action action) {
    if (!ui->boxes->saves || ui->boxes->current == ui->boxShown) {
        ui->action = action;
        return;
    }
    ui->boxOrder = action;
    if (!ui->boxGrid && !ui->boxPlacing && !ui->monPage && !ui->partyCards) {
        ui->overlay = PD_OVERLAY_CONFIRM_BOX;
        return;
    }
    if (ui->tab == PD_TAB_BOXES) {
        ui->boxSummary = -1;
        ui->boxCursor = ui->boxSlot;
    }
    ui->boxAsking = true;
    ui->boxAskNo = ui->barFocus = false;
    ui->boxAskTab = ui->tab;
}

bool sk_box_answer(struct pd_ui* ui, int id) {
    if (!ui->boxAsking) return false;
    ui->boxAsking = false;
    if (id == HIT_YES) ui->action = ui->boxOrder;
    return !(id >= HIT_TAB && id < HIT_TAB + PD_TAB_COUNT) && id != HIT_MORE && id != HIT_CLOSE_MENU;
}

static bool sk_box_ask_control(struct pd_ui* ui, int dx, bool accept) {
    if (!ui->boxAsking) return false;
    if (dx) ui->boxAskNo = dx < 0;
    if (accept) ui_press(ui, ui->boxAskNo ? HIT_NO : HIT_YES);
    return true;
}

bool sk_box_drop(struct pd_ui* ui, int from, int to) {
    if (!ui->boxes->list) return false;
    const int last = ui->boxes->count[ui->boxes->shown] - 1;
    if (to > last) to = last;
    if (ui->boxShown != ui->boxes->shown || from == to) return true;
    ui->boxSlot = from;
    ui->boxCursor = from;
    ui->boxTarget = ui->boxShown;
    ui->boxTargetSlot = to;
    sk_box_order(ui, PD_ACTION_BOX_ORDER);
    return true;
}

static int sk_box_seen(const struct pd_ui* ui, const struct pd_boxes* b, int i) {
    const bool asked = ui->boxAsking && ui->boxOrder == PD_ACTION_BOX_ORDER;
    const int from = asked ? ui->boxSlot : ui->boxDragFrom;
    int to = asked ? ui->boxTargetSlot : ui->boxDragTo;
    if ((!ui->dragging && !asked) || from < 0 || to < 0) return i;
    if (!b->list) return i == to ? from : i == from ? to : i;
    if (to >= b->count[b->shown]) to = b->count[b->shown] - 1;
    if (i == to) return from;
    if (from < to && i >= from && i < to) return i + 1;
    if (from > to && i > to && i <= from) return i - 1;
    return i;
}

static void sk_box_icon(struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int x, int y, int w, int h) {
    const uint32_t* px = pd_mon_icon_pixels(g, m->species, m->shiny);
    int l = PD_ICON, t = PD_ICON, r = 0, b = 0;
    for (int i = 0; px && i < PD_ICON * PD_ICON; i++) {
        if (px[i] & 0xFF000000u) continue;
        const int ix = i % PD_ICON, iy = i / PD_ICON;
        if (ix < l) l = ix;
        if (ix >= r) r = ix + 1;
        if (iy < t) t = iy;
        if (iy >= b) b = iy + 1;
    }
    if (r > l) sk_picture(c, x + (w - (r - l)) / 2 - l, y + (h - (b - t)) / 2 - t, PD_ICON, px, PD_ICON);
}

static void sk_box_neighbours(const struct pd_boxes* b, int shown, int* prev, int* next) {
    *prev = *next = 0;
    for (int i = 1; i < sk_box_slots(b); i++) {
        const int after = (shown + i) % sk_box_slots(b), before = (shown + sk_box_slots(b) - i) % sk_box_slots(b);
        if (!*next && b->has[after]) {
            columnSlots[1] = after;
            *next = HIT_SUMMARY_MON + 1;
        }
        if (!*prev && b->has[before]) {
            columnSlots[0] = before;
            *prev = HIT_SUMMARY_MON;
        }
    }
}

static bool sk_box_mon(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_boxes* b) {
    int prev, next;
    sk_box_neighbours(b, ui->boxSummary, &prev, &next);
    ui->centerOffer = 0;
    if (!ui_mon_page(ui, c, g, &b->mons[ui->boxSummary], prev, next)) return false;
    ui->boxCursor = ui->boxSummary;
    return true;
}

static const char* sk_box_name(const struct pd_boxes* b, int box, char* buf, size_t len) {
    static const char* const WORDS[] = { "BOX", "BOITE", "BOÎTE", "CAJA" };
    for (int i = 0; i < 4; i++) {
        char whole[24];
        snprintf(whole, sizeof whole, "%s%d", WORDS[i], box + 1);
        if (strcasecmp(b->names[box], whole)) continue;
        snprintf(buf, len, "%.*s %d", (int) strlen(WORDS[i]), b->names[box], box + 1);
        return buf;
    }
    return b->names[box];
}

static void sk_box_head(struct pd_ui* ui, struct pd_canvas* c, const struct pd_boxes* b, int cursor) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, aw = z.corner + 12, nx = x + aw + z.gap, nw = w - 2 * (aw + z.gap);
    char text[48], name[32];
    sk_chip(ui, c, x, CONTENT_Y, aw, z.strip, "", false, cursor == 1, HIT_BOX_PREV);
    pd_triangle(c, x + aw / 2 - 3, CONTENT_Y + z.strip / 2 - 6, 6, PD_LEFT, pd_chip_text(ui->pressedId == HIT_BOX_PREV));
    sk_chip(ui, c, x + w - aw, CONTENT_Y, aw, z.strip, "", false, cursor == 3, HIT_BOX_NEXT);
    pd_triangle(c, x + w - aw / 2 - 3, CONTENT_Y + z.strip / 2 - 6, 6, PD_RIGHT, pd_chip_text(ui->pressedId == HIT_BOX_NEXT));
    sk_chip(ui, c, nx, CONTENT_Y, nw, z.strip, "", false, cursor == 2, HIT_BOX_NAME);
    snprintf(text, sizeof text, "%s   %d / %d", sk_box_name(b, b->shown, name, sizeof name), b->count[b->shown], sk_box_slots(b));
    const bool named = ui->pressedId == HIT_BOX_NAME;
    sk_text_mid(c, nx + 6, CONTENT_Y, nw - 12, z.strip, text, pd_chip_text(named), pd_chip_shadow(named), z.title);
}

static void sk_box_mon_cell(struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, bool named, bool lit, int x, int y, int w, int h) {
    if (!named) {
        sk_box_icon(c, g, m, x, y, w, h);
        return;
    }
    char buf[40];
    const char* const name = m->egg ? pd_tr("EGG") : pd_species_name(g, m->species, buf, sizeof buf);
    const int top = (h - 34) / 2 > 0 ? (h - 34) / 2 : 0;
    sk_box_icon(c, g, m, x, y + top, w, 18);
    const uint32_t ink = lit && pd_style ? pd_style->tabOpen.text : PD_LABEL, shadow = lit && pd_style ? pd_style->tabOpen.shadow : PD_LABEL_SHADOW;
    sk_text_mid(c, x, y + top + 18, w, 16, name, ink, shadow, 8);
}

static void sk_box_cells(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_boxes* b, int at, bool focused,
                         const struct pd_mon* incoming) {
    const struct sk_size z = sk_size();
    if (ui->dragging && ui->boxDragFrom >= 0) {
        at = ui->boxDragTo < 0 ? ui->boxDragFrom : ui->boxDragTo;
        if (b->list && at >= b->count[b->shown]) at = b->count[b->shown] - 1;
    }
    if (ui->boxAsking && ui->boxOrder == PD_ACTION_BOX_ORDER) at = ui->boxTargetSlot;
    const int x = MARGIN, w = c->w - 2 * MARGIN, y = CONTENT_Y + z.strip + z.gap, h = c->h - z.strip - z.gap - y;
    const int f = pd_list_box(c, x, y, w, h), rows = sk_box_slots(b) / sk_box_columns(b), iw = w - 2 * f, ih = h - 2 * f;
    for (int i = 0; i < sk_box_slots(b); i++) {
        const int col = i % sk_box_columns(b), row = i / sk_box_columns(b), id = HIT_BOX_SLOT + i;
        const int cx = x + f + col * iw / sk_box_columns(b), cw = x + f + (col + 1) * iw / sk_box_columns(b) - cx;
        const int cy = y + f + row * ih / rows, ch = y + f + (row + 1) * ih / rows - cy;
        const bool pressed = ui->pressedId == id && !ui->dragging;
        const int from = sk_box_seen(ui, b, i);
        if (i == at || pressed) {
            const int bw = b->list || ch + 10 > cw ? cw - (b->list ? 4 : 0) : ch + 10, bx = cx + (cw - bw) / 2;
            pd_round_rect(c, bx, cy, bw, ch, 3, (pressed || focused) && pd_style ? pd_style->tabOpen.low : PD_ROW_SELECTED);
        }
        const struct pd_mon* const m = b->has[from] ? &b->mons[from] : incoming && i == at ? incoming : NULL;
        if (m) sk_box_mon_cell(c, g, m, b->list, (i == at || pressed) && (pressed || focused), cx, cy, cw, ch);
        else pd_fill(c, cx + cw / 2 - 2, cy + ch / 2 - 2, 4, 4, i == at ? PD_MUTED : PD_DIVIDER);
        ui_add_hit(ui, cx, cy, cw, ch, id);
    }
}

static int sk_box_action(struct pd_ui* ui, struct pd_canvas* c, int right, const char* label, bool cursor, int id) {
    const struct sk_size z = sk_size();
    const int bw = pd_text_sized_width(label, z.num, 8) + 20;
    sk_chip(ui, c, right - bw, c->h - z.strip + 2, bw, z.strip - 4, label, false, cursor, id);
    return right - bw - z.gap;
}

static void sk_box_who(struct pd_canvas* c, const struct pd_mon* m, int right) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, y = c->h - z.strip;
    char text[16] = "", name[32];
    if (!m->egg) snprintf(text, sizeof text, "Lv %d", m->level);
    const int lw = pd_text_sized_width(text, 8, 8), room = right - x - 24 - lw;
    const char* const who = shown_name(m, name, sizeof name);
    sk_text(c, x + 12, y, z.strip, room, who, PD_LABEL, PD_LABEL_SHADOW, z.title);
    sk_text(c, x + 22 + sk_text_width(who, z.title, room), y, z.strip, lw, text, PD_MUTED, PD_MUTED_SHADOW, 8);
}

static bool sk_box_swap_ask(struct pd_ui* ui, struct pd_canvas* c, const char* text) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    pd_list_box(c, MARGIN, c->h - z.strip, c->w - 2 * MARGIN, z.strip);
    const int right = sk_box_action(ui, c, c->w - MARGIN - 2, pd_tr("CANCEL"), false, HIT_BOX_CANCEL);
    sk_text(c, MARGIN + 12, c->h - z.strip, z.strip, right - MARGIN - 18, text, PD_LABEL, PD_LABEL_SHADOW, z.num);
    return true;
}

static bool sk_box_asks(struct pd_ui* ui, struct pd_canvas* c) {
    if (!ui->boxAsking) return false;
    const struct sk_size z = sk_size();
    int right = sk_box_action(ui, c, c->w - MARGIN - 2, pd_tr("SAVE"), !ui->boxAskNo, HIT_YES);
    right = sk_box_action(ui, c, right, pd_tr("CANCEL"), ui->boxAskNo, HIT_NO);
    sk_text(c, MARGIN + 12, c->h - z.strip, z.strip, right - MARGIN - 18, pd_tr("Changing box saves your game."), PD_LABEL, PD_LABEL_SHADOW, z.num);
    return true;
}

static bool sk_boxes(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_boxes* b) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    ui->boxGrid = true;
    sk_enter_page(ui, 0);
    ui->boxSlot = ui->boxCursor;
    const struct pd_mon* m = b->has[ui->boxCursor] ? &b->mons[ui->boxCursor] : NULL;
    skBox.withdraw = m && ui->boxMoves && ui->boxShown == b->shown;
    if (ui->pageStrip == 4 && !skBox.withdraw) ui->pageStrip = 0;
    const int cursor = ui->barFocus ? 0 : ui->pageStrip;
    sk_box_head(ui, c, b, cursor);
    sk_box_cells(ui, c, g, b, ui->boxCursor, !ui->barFocus && !ui->pageStrip, NULL);
    pd_list_box(c, MARGIN, c->h - z.strip, c->w - 2 * MARGIN, z.strip);
    if (sk_box_asks(ui, c)) return true;
    int right = c->w - MARGIN - 2;
    if (skBox.withdraw) right = sk_box_action(ui, c, right, pd_tr("WITHDRAW"), cursor == 4, HIT_SUMMARY_PC);
    if (m) sk_box_who(c, m, right - 6);
    else sk_text(c, MARGIN + 12, c->h - z.strip, z.strip, right - MARGIN - 18, pd_tr("EMPTY"), PD_MUTED, PD_MUTED_SHADOW, z.num);
    return true;
}

static void sk_box_seek(struct pd_ui* ui, const struct pd_boxes* b) {
    const int from = b->list ? b->current : ui->boxShown;
    skBox.seek = false;
    for (int i = 0; i < b->boxCount; i++) {
        const int box = (from + i) % b->boxCount;
        if (b->count[box] >= sk_box_slots(b)) continue;
        ui->boxShown = box;
        break;
    }
}

bool ui_box_place(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m) {
    const struct pd_boxes* b = ui->boxes;
    if (!sk_fits(c) || !ui->boxDepositing || !b || !b->ok || !b->boxCount) return false;
    const struct sk_size z = sk_size();
    ui->boxPlacing = true;
    if (skBox.seek) sk_box_seek(ui, b);
    skBox.ready = b->shown == ui->boxShown;
    if (skBox.ready && ui->boxPlaceAt < 0) ui->boxPlaceAt = sk_box_free(b) >= 0 ? sk_box_free(b) : 0;
    const int at = skBox.ready ? ui->boxPlaceAt : -1;
    skBox.swap = at >= 0 && b->has[at];
    sk_enter_page(ui, 2);
    sk_box_head(ui, c, b, ui->barFocus ? 0 : ui->pageStrip);
    sk_box_cells(ui, c, g, b, at, !ui->barFocus && !ui->pageStrip, m);
    pd_list_box(c, MARGIN, c->h - z.strip, c->w - 2 * MARGIN, z.strip);
    if (sk_box_asks(ui, c)) return true;
    int right = c->w - MARGIN - 2;
    if (at >= 0) right = sk_box_action(ui, c, right, pd_tr(skBox.swap ? "SWAP" : "DEPOSIT"), false, HIT_SUMMARY_PC);
    right = sk_box_action(ui, c, right, pd_tr("CANCEL"), false, HIT_BOX_CANCEL);
    sk_box_who(c, m, right - 6);
    return true;
}

static void sk_box_ask(struct pd_ui* ui) {
    ui->boxDepositing = skBox.seek = true;
    ui->boxPlaceAt = -1;
}

bool ui_box_step(struct pd_ui* ui, int dir) {
    const int n = ui->boxes->boxCount;
    ui->boxAsking = false;
    ui->boxShown = (ui->boxShown + n + dir) % n;
    ui->boxPlaceAt = -1;
    return true;
}

static bool sk_box_place_act(struct pd_ui* ui, int id) {
    if (id >= HIT_BOX_SLOT && id < HIT_BOX_SLOT + PD_BOX_SLOTS) {
        ui->boxPlaceAt = sk_box_snap(ui->boxes, id - HIT_BOX_SLOT);
        ui->pageStrip = 0;
        return true;
    }
    switch (id) {
    case HIT_BOX_PREV:
    case HIT_BOX_NEXT:
        return ui_box_step(ui, id == HIT_BOX_NEXT ? 1 : -1);
    case HIT_BOX_NAME:
        ui->overlay = PD_OVERLAY_PICK_BOX;
        return true;
    case HIT_BOX_CANCEL:
        ui->boxDepositing = false;
        return true;
    case HIT_SUMMARY_PC:
        if (!skBox.ready || ui->boxPlaceAt < 0 || ui->summarySlot < 0) return true;
        ui->boxTarget = ui->boxShown;
        ui->boxTargetSlot = ui->boxPlaceAt;
        ui->boxPartySlot = ui->summarySlot;
        if (skBox.swap) ui->boxSlot = ui->boxPlaceAt;
        sk_box_order(ui, skBox.swap ? PD_ACTION_BOX_SWAP : PD_ACTION_BOX_DEPOSIT);
        return true;
    default: return false;
    }
}

bool pd_ui_place_control(struct pd_ui* ui, int dx, int dy, bool accept, bool select) {
    static const int STRIP[] = { HIT_BOX_PREV, HIT_BOX_NAME, HIT_BOX_NEXT };
    if (sk_box_ask_control(ui, dx, accept)) return true;
    if (*ui->boxMessage) {
        if (accept) ui_press(ui, HIT_BOX_MESSAGE);
        return true;
    }
    if (select) {
        ui_press(ui, HIT_BOX_NAME);
        return true;
    }
    if (ui->pageStrip) {
        const int to = ui->pageStrip + dx;
        if (accept) ui_press(ui, STRIP[ui->pageStrip - 1]);
        else if (dy > 0) ui->pageStrip = 0;
        else if (to >= 1 && to <= 3) ui->pageStrip = to;
        return true;
    }
    if (accept) {
        ui_press(ui, HIT_SUMMARY_PC);
        return true;
    }
    if (ui->boxPlaceAt < 0) return true;
    const int at = ui->boxPlaceAt, col = at % sk_box_columns(ui->boxes) + dx, row = at / sk_box_columns(ui->boxes) + dy;
    if (row < 0) ui->pageStrip = 2;
    else if (row >= sk_box_slots(ui->boxes) / sk_box_columns(ui->boxes)) return false;
    else if (col >= 0 && col < sk_box_columns(ui->boxes)) {
        const int to = sk_box_snap(ui->boxes, row * sk_box_columns(ui->boxes) + col);
        if (dy > 0 && to == at) return false;
        ui->boxPlaceAt = to;
    }
    return true;
}

static bool sk_box_list(struct pd_ui* ui, struct pd_canvas* c, const struct pd_boxes* b) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int w = c->w - 2 * MARGIN, y = CONTENT_Y + z.strip + z.gap, h = c->h - CONTENT_Y - y;
    pd_fill(c, 0, 0, c->w, c->h, pd_style ? pd_style->well : pd_backdrop_colors[0]);
    sk_chip(ui, c, MARGIN, CONTENT_Y, w, z.strip, "", false, false, HIT_NO);
    const bool back = ui->pressedId == HIT_NO;
    pd_triangle(c, MARGIN + 9, CONTENT_Y + z.strip / 2 - 6, 6, PD_LEFT, pd_chip_text(back));
    sk_text(c, MARGIN + 24, CONTENT_Y, z.strip, w - 34, pd_tr("PC"), pd_chip_text(back), pd_chip_shadow(back), z.title);
    const int f = pd_list_box(c, MARGIN, y, w, h), ix = MARGIN + f, iy = y + f, ih = h - 2 * f, rowH = sk_row_fit(z.line, ih), total = b->boxCount * rowH;
    const int iw = w - 2 * f - (total > ih ? 10 : 0), at = ui->focusId - HIT_BOX_PICK;
    static int seen = -1;
    if (!ui->boxListOpen) ui->placesScroll = ui_scroll_to(0, ui->boxShown * rowH, rowH, ih);
    else if (ui->focusId != seen && at >= 0 && at < b->boxCount) ui->placesScroll = ui_scroll_to(ui->placesScroll, at * rowH, rowH, ih);
    ui->boxListOpen = true;
    seen = ui->focusId;
    ui->placesScroll = ui_clamp_scroll(ui->placesScroll, total, ih);
    ui->startId = HIT_BOX_PICK + ui->boxShown;
    ui_add_scroll_hit(ui, ix, iy, iw, ih, HIT_SCRIM);
    pd_clip(c, ix, iy, iw, ih);
    for (int i = ui->placesScroll / rowH; i < b->boxCount; i++) {
        const int ry = iy + i * rowH - ui->placesScroll, top = ry < iy ? iy : ry;
        const int bottom = ry + rowH > iy + ih ? iy + ih : ry + rowH, id = HIT_BOX_PICK + i;
        if (ry >= iy + ih) break;
        char text[16], name[32];
        const bool pressed = ui->pressedId == id;
        const struct sk_ink ink = sk_row_face(c, ix, ry, iw, rowH, i == ui->boxShown || pressed, i == ui->boxShown || pressed);
        snprintf(text, sizeof text, "%d / %d", b->count[i], sk_box_slots(b));
        const int nw = pd_text_sized_width(text, z.num, 8);
        sk_text(c, ix + 12, ry, rowH, iw - 36 - nw, sk_box_name(b, i, name, sizeof name), ink.text, ink.shadow, z.title);
        sk_text_right(c, ix + iw - 12, ry, rowH, nw, text, ink.muted, ink.mutedShadow, z.num);
        ui_add_scroll_hit(ui, ix, top, iw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, MARGIN + w - f, iy, ih, ui->placesScroll, total);
    return true;
}

static bool sk_boxes_act(struct pd_ui* ui, int id, const struct pd_snapshot* s) {
    if (!ui->boxGrid || ui->boxSummary >= 0 || ui->boxSwapPick) return false;
    if (id >= HIT_BOX_SLOT && id < HIT_BOX_SLOT + PD_BOX_SLOTS && id - HIT_BOX_SLOT != ui->boxCursor) {
        ui->boxCursor = ui->boxSlot = id - HIT_BOX_SLOT;
        return true;
    }
    if (id == HIT_BOX_SLOT + ui->boxCursor && ui->boxes->has[ui->boxCursor]) {
        ui_mon_page_open(ui, 0);
        ui->summaryMoveRow = 0;
        return false;
    }
    if (id != HIT_SUMMARY_PC || !skBox.withdraw) return false;
    ui->boxSlot = ui->boxCursor;
    if (s && s->partyCount >= PD_PARTY_SIZE) ui->boxSwapPick = true;
    else sk_box_order(ui, PD_ACTION_BOX_WITHDRAW);
    return true;
}

bool pd_ui_boxes_control(struct pd_ui* ui, int dx, int dy, bool accept, bool select) {
    static const int STRIP[] = { HIT_BOX_PREV, HIT_BOX_NAME, HIT_BOX_NEXT };
    if (sk_box_ask_control(ui, dx, accept)) return true;
    if (*ui->boxMessage) {
        if (accept) ui_press(ui, HIT_BOX_MESSAGE);
        return true;
    }
    if (ui->dragging) return true;
    if (select) {
        ui_press(ui, HIT_BOX_NAME);
        return true;
    }
    if (ui->pageStrip == 4) {
        if (accept) ui_press(ui, HIT_SUMMARY_PC);
        else if (dy) ui->pageStrip = 0;
        return dy <= 0;
    }
    if (ui->pageStrip) {
        const int to = ui->pageStrip + dx;
        if (accept) ui_press(ui, STRIP[ui->pageStrip - 1]);
        else if (dy > 0) ui->pageStrip = 0;
        else if (to >= 1 && to <= 3) ui->pageStrip = to;
        return true;
    }
    const int col = ui->boxCursor % sk_box_columns(ui->boxes) + dx, row = ui->boxCursor / sk_box_columns(ui->boxes) + dy;
    if (accept) {
        ui_press(ui, HIT_BOX_SLOT + ui->boxCursor);
        return true;
    }
    if (row < 0) ui->pageStrip = 2;
    else if (row >= sk_box_slots(ui->boxes) / sk_box_columns(ui->boxes)) {
        if (!skBox.withdraw) return false;
        ui->pageStrip = 4;
    } else if (col >= 0 && col < sk_box_columns(ui->boxes)) ui->boxCursor = row * sk_box_columns(ui->boxes) + col;
    return true;
}
