static struct {
    bool withdraw;
} skBox;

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
    for (int i = 1; i < PD_BOX_SLOTS; i++) {
        const int after = (shown + i) % PD_BOX_SLOTS, before = (shown + PD_BOX_SLOTS - i) % PD_BOX_SLOTS;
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

static bool sk_boxes(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_boxes* b) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, aw = z.corner + 12, y = CONTENT_Y + z.strip + z.gap, barY = c->h - z.strip;
    char text[48], name[32];
    ui->boxGrid = true;
    sk_enter_page(ui, 0);
    ui->boxSlot = ui->boxCursor;
    const struct pd_mon* m = b->has[ui->boxCursor] ? &b->mons[ui->boxCursor] : NULL;
    skBox.withdraw = m && ui->boxMoves && ui->boxShown == b->shown;
    if (ui->pageStrip == 4 && !skBox.withdraw) ui->pageStrip = 0;
    const int cursor = ui->barFocus ? 0 : ui->pageStrip;

    sk_chip(ui, c, x, CONTENT_Y, aw, z.strip, "", false, cursor == 1, HIT_BOX_PREV);
    pd_triangle(c, x + aw / 2 - 3, CONTENT_Y + z.strip / 2 - 6, 6, PD_LEFT, pd_chip_text(ui->pressedId == HIT_BOX_PREV));
    sk_chip(ui, c, x + w - aw, CONTENT_Y, aw, z.strip, "", false, cursor == 3, HIT_BOX_NEXT);
    pd_triangle(c, x + w - aw / 2 - 3, CONTENT_Y + z.strip / 2 - 6, 6, PD_RIGHT, pd_chip_text(ui->pressedId == HIT_BOX_NEXT));
    const int nx = x + aw + z.gap, nw = w - 2 * (aw + z.gap);
    sk_chip(ui, c, nx, CONTENT_Y, nw, z.strip, "", false, cursor == 2, HIT_BOX_NAME);
    snprintf(text, sizeof text, "%s   %d / %d", b->names[b->shown], b->count[b->shown], PD_BOX_SLOTS);
    const bool named = ui->pressedId == HIT_BOX_NAME;
    sk_text_mid(c, nx + 6, CONTENT_Y, nw - 12, z.strip, text, pd_chip_text(named), pd_chip_shadow(named), z.title);

    const int h = barY - z.gap - y, f = pd_list_box(c, x, y, w, h), rows = PD_BOX_SLOTS / PD_BOX_COLUMNS, iw = w - 2 * f, ih = h - 2 * f;
    for (int i = 0; i < PD_BOX_SLOTS; i++) {
        const int col = i % PD_BOX_COLUMNS, row = i / PD_BOX_COLUMNS, id = HIT_BOX_SLOT + i;
        const int cx = x + f + col * iw / PD_BOX_COLUMNS, cw = x + f + (col + 1) * iw / PD_BOX_COLUMNS - cx;
        const int cy = y + f + row * ih / rows, ch = y + f + (row + 1) * ih / rows - cy;
        const bool pressed = ui->pressedId == id;
        if (i == ui->boxCursor || pressed) {
            const int bw = ch + 10 < cw ? ch + 10 : cw, bx = cx + (cw - bw) / 2;
            const bool focused = pressed || (!ui->barFocus && !ui->pageStrip);
            pd_round_rect(c, bx, cy, bw, ch, 3, focused && pd_style ? pd_style->tabOpen.low : PD_ROW_SELECTED);
        }
        if (b->has[i]) sk_box_icon(c, g, &b->mons[i], cx, cy, cw, ch);
        else pd_fill(c, cx + cw / 2 - 2, cy + ch / 2 - 2, 4, 4, i == ui->boxCursor ? PD_MUTED : PD_DIVIDER);
        ui_add_hit(ui, cx, cy, cw, ch, id);
    }

    const int bf = pd_list_box(c, x, barY, w, z.strip);
    int right = x + w - 10;
    if (skBox.withdraw) {
        const char* const label = pd_tr("WITHDRAW");
        const int bw = pd_text_sized_width(label, z.num, 8) + 20;
        sk_chip(ui, c, x + w - bf - bw, barY + bf, bw, z.strip - 2 * bf, label, false, cursor == 4, HIT_SUMMARY_PC);
        right = x + w - bf - bw - 8;
    }
    if (!m) {
        sk_text(c, x + 12, barY, z.strip, right - x - 12, pd_tr("EMPTY"), PD_MUTED, PD_MUTED_SHADOW, z.num);
        return true;
    }
    if (!m->egg) snprintf(text, sizeof text, "Lv %d", m->level);
    else *text = 0;
    const int lw = pd_text_sized_width(text, 8, 8), room = right - x - 24 - lw;
    const char* const who = shown_name(m, name, sizeof name);
    sk_text(c, x + 12, barY, z.strip, room, who, PD_LABEL, PD_LABEL_SHADOW, z.title);
    sk_text(c, x + 22 + sk_text_width(who, z.title, room), barY, z.strip, lw, text, PD_MUTED, PD_MUTED_SHADOW, 8);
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
    else ui->action = PD_ACTION_BOX_WITHDRAW;
    return true;
}

bool pd_ui_boxes_control(struct pd_ui* ui, int dx, int dy, bool accept, bool select) {
    static const int STRIP[] = { HIT_BOX_PREV, HIT_BOX_NAME, HIT_BOX_NEXT };
    if (*ui->boxMessage) {
        if (accept) ui_press(ui, HIT_BOX_MESSAGE);
        return true;
    }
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
    const int col = ui->boxCursor % PD_BOX_COLUMNS + dx, row = ui->boxCursor / PD_BOX_COLUMNS + dy;
    if (accept) {
        ui_press(ui, HIT_BOX_SLOT + ui->boxCursor);
        return true;
    }
    if (row < 0) ui->pageStrip = 2;
    else if (row >= PD_BOX_SLOTS / PD_BOX_COLUMNS) {
        if (!skBox.withdraw) return false;
        ui->pageStrip = 4;
    } else if (col >= 0 && col < PD_BOX_COLUMNS) ui->boxCursor = row * PD_BOX_COLUMNS + col;
    return true;
}
