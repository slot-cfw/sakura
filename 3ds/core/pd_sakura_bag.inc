static bool sk_bag_shown(const struct pd_ui* ui, const struct pd_canvas* c, const struct pd_host_info* host) {
    return sk_fits(c) && !ui->bagSource && !(host && (host->itemCanUse || host->itemCanGive));
}

static const char* sk_pocket(int pocket, bool brief) {
    if (!brief) return pd_pocket_name(pocket);
    return pocket == PD_POCKET_BALLS ? pd_tr("BALLS") : pocket == PD_POCKET_TMHM ? pd_tr("TMs")
         : pocket == PD_POCKET_KEY ? pd_tr("KEY") : pd_pocket_name(pocket);
}

static void sk_bag(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct bag_view* v) {
    static const char* const SORTS[3] = { "SORT", "A-Z", "99-1" };
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, descH = z.strip + 12;
    sk_enter(ui);
    if (ui->bagSelected >= 0) ui->bagCursor = ui->bagSelected;
    ui->bagSelected = -1;
    if (ui->bagCursorPocket != ui->bagPocket) {
        ui->bagCursorPocket = ui->bagPocket;
        ui->bagCursor = 0;
        ui->pageFollow = true;
    }
    ui->bagRowCount = v->count;
    if (ui->bagCursor >= v->count) ui->bagCursor = v->count - 1;
    if (ui->bagCursor < 0) ui->bagCursor = 0;

    const char* names[MAX_TABS];
    int ids[MAX_TABS];
    int wide = z.corner;
    for (int i = 1; i < v->tabs; i++) wide += z.gap + sk_chip_room(sk_pocket(v->pockets[i], false), w);
    for (int i = 1; i < v->tabs; i++) {
        names[i] = sk_pocket(v->pockets[i], wide > w);
        ids[i] = HIT_BAG_TAB + i;
    }
    const int cursor = ui->barFocus ? -1 : ui->pageStrip - 1;
    if (v->tabs > 1)
        sk_strip(ui, c, x, CONTENT_Y, w - z.corner - z.gap, names + 1, ids + 1, v->tabs - 1, v->active - 1, cursor - 1);
    sk_chip(ui, c, x + w - z.corner, CONTENT_Y, z.corner, z.strip, ui->bagSort ? SORTS[ui->bagSort] : pd_tr(SORTS[0]),
            false, cursor == v->tabs, HIT_BAG_SORT);

    const int y = CONTENT_Y + z.strip + z.gap, descY = c->h - descH, h = descY - z.gap - y;
    const int f = pd_list_box(c, x, y, w, h), ix = x + f, iy = y + f, ih = h - 2 * f;
    ui_add_scroll_hit(ui, ix, iy, w - 2 * f, ih, HIT_BAG_LIST);
    const int df = pd_list_box(c, x, descY, w, descH);
    if (!v->count) {
        ui->bagScroll = 0;
        sk_text(c, ix + 12, iy, z.row, w - 2 * f - 24, pd_tr("The bag is empty."), PD_MUTED, PD_MUTED_SHADOW, z.num);
        return;
    }
    const int total = (v->count + 1) / 2 * z.row, iw = w - 2 * f - (total > ih ? 10 : 0), cw = iw / 2;
    ui->bagScroll = sk_scroll(ui, ui->bagScroll, ui->bagCursor / 2 * z.row, z.row, total, ih);
    pd_clip(c, ix, iy, iw, ih);
    for (int i = ui->bagScroll / z.row * 2; i < v->count; i++) {
        const int cx = ix + i % 2 * cw, cy = iy + i / 2 * z.row - ui->bagScroll;
        if (cy >= iy + ih) break;
        const struct bag_row* row = &v->rows[i];
        const int id = HIT_BAG_ROW + i;
        const bool pressed = ui->pressedId == id;
        const struct sk_ink ink = sk_row_face(c, cx, cy, cw, z.row, i == ui->bagCursor || pressed,
                                              pressed || (!ui->barFocus && !ui->pageStrip));
        pd_draw_item_icon(c, g, row->item.id, cx + 6, cy + (z.row - PD_ITEM_ICON) / 2, false);
        char fallback[16], qty[12] = "";
        const char* name = row->name;
        if (!*name) {
            snprintf(fallback, sizeof fallback, pd_tr("ITEM %d"), row->item.id);
            name = fallback;
        }
        if (row->quantity) snprintf(qty, sizeof qty, "×%d", row->item.quantity);
        const int qw = *qty ? pd_text_sized_width(qty, z.num, 8) + 6 : 0;
        sk_text(c, cx + 36, cy, z.row, cw - 44 - qw, name, ink.text, ink.shadow, z.num);
        if (*qty) sk_text_right(c, cx + cw - 8, cy, z.row, qw, qty, ink.value, ink.valueShadow, z.num);
        const int top = cy < iy ? iy : cy, bottom = cy + z.row > iy + ih ? iy + ih : cy + z.row;
        ui_add_scroll_hit(ui, cx, top, cw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, x + w - f, iy, ih, ui->bagScroll, total);

    ui->bagItemShown = v->rows[ui->bagCursor].item.id;
    const char* text = pd_item_description(g, ui->bagItemShown);
    if (!*text) text = v->rows[ui->bagCursor].name;
    const int tx = x + df + 8, tw = w - 2 * (df + 8), lh = 16;
    const int lines = sk_wrap_lines(c, tw, 2, text);
    pd_text_wrap(c, tx, descY + (descH - lines * lh) / 2, tw, lh, 2, text, PD_LABEL, PD_LABEL_SHADOW);
}

bool pd_ui_bag_grid_control(struct pd_ui* ui, int dx, int dy, bool accept, bool sort) {
    const int last = ui->bagRowCount - 1;
    if (sort) {
        pd_ui_bag_cycle_sort(ui);
        return true;
    }
    if (ui->pageStrip) {
        int at = ui->pageStrip - 1 + dx;
        if (at < 1) at = 1;
        if (at > ui->bagTabCount) at = ui->bagTabCount;
        ui->pageStrip = at + 1;
        if (dx && at < ui->bagTabCount && at != ui->bagPocket) {
            ui->bagPocket = at;
            ui->bagScroll = 0;
        }
        if (accept && at == ui->bagTabCount) pd_ui_bag_cycle_sort(ui);
        else if (accept || dy > 0) {
            ui->pageStrip = 0;
            return last >= 0;
        }
        return true;
    }
    ui->pageFollow = dx || dy;
    if (dx > 0 && ui->bagCursor % 2 == 0 && ui->bagCursor < last) ui->bagCursor++;
    if (dx < 0 && ui->bagCursor % 2) ui->bagCursor--;
    if (dy < 0) {
        if (ui->bagCursor < 2) ui->pageStrip = ui->bagPocket + 1;
        else ui->bagCursor -= 2;
    }
    if (dy > 0) {
        if (last < 0 || ui->bagCursor / 2 == last / 2) return false;
        ui->bagCursor = ui->bagCursor + 2 < last ? ui->bagCursor + 2 : last;
    }
    return true;
}

bool ui_bag_step(struct pd_ui* ui, int dir) {
    const int sort = ui->bagTabCount, at = ui->pageStrip == sort + 1 ? sort : ui->bagPocket;
    if (sort < 2) return false;
    const int next = 1 + (at - 1 + sort + dir) % sort;
    ui->pageStrip = next == sort ? sort + 1 : 0;
    if (next == sort) {
        ui->barFocus = false;
    } else if (next != ui->bagPocket) {
        ui->bagPocket = next;
        ui->bagScroll = 0;
    }
    return true;
}
