static bool sk_bag_shown(const struct pd_ui* ui, const struct pd_canvas* c, const struct pd_host_info* host) {
    return sk_fits(c) && !ui->bagSource && (!host || host->bagActs || (!host->itemCanUse && !host->itemCanGive));
}

static const char* sk_pocket(int pocket, bool brief) {
    if (!brief) return pd_pocket_name(pocket);
    return pocket == PD_POCKET_BALLS ? pd_tr("BALLS") : pocket == PD_POCKET_TMHM ? pd_tr("TMs")
         : pocket == PD_POCKET_KEY ? pd_tr("KEY") : pd_pocket_name(pocket);
}

static int sk_bag_buttons(struct pd_ui* ui, struct pd_canvas* c, int right, int y, int h) {
    static const char* const LABEL[2] = { "USE", "GIVE" };
    const int gap = sk_size().gap, w = sk_size().corner;
    int x = right;
    for (int i = 1; i >= 0; i--) {
        if (!(ui->bagActs >> i & 1)) continue;
        x -= w;
        sk_chip(ui, c, x, y, w, h, pd_tr(LABEL[i]), ui->bagAct == i + 1, false, HIT_BAG_USE + i);
        x -= gap;
    }
    return right - x;
}

static void sk_bag(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_host_info* host, const struct bag_view* v) {
    static const char* const SORTS[3] = { "SORT", "A-Z", "99-1" };
    const struct sk_size z = sk_size();
    const bool gb = g->cfg && g->cfg->gb, plain = gb && g->cfg->gb->gen == 1 && !(host && host->bagActs);
    const int x = MARGIN, w = c->w - 2 * MARGIN, descH = plain ? 0 : z.strip + 12, inset = gb ? 10 : 36;
    sk_enter(ui);
    if (ui->bagSelected >= 0) ui->bagCursor = ui->bagSelected;
    ui->bagSelected = -1;
    if (ui->bagCursorPocket != ui->bagPocket) {
        ui->bagCursorPocket = ui->bagPocket;
        ui->bagCursor = 0;
        ui->pageFollow = true;
    }
    ui->bagRowCount = v->count;
    ui->bagActs = 0;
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

    const int y = CONTENT_Y + z.strip + z.gap, descY = c->h - descH, h = descY - (plain ? 0 : z.gap) - y;
    const int f = pd_list_box(c, x, y, w, h), ix = x + f, iy = y + f, ih = h - 2 * f;
    ui_add_scroll_hit(ui, ix, iy, w - 2 * f, ih, HIT_BAG_LIST);
    const int df = plain ? 0 : pd_list_box(c, x, descY, w, descH);
    if (!v->count) ui->bagAct = 0;
    if (!v->count) {
        ui->bagScroll = 0;
        sk_text(c, ix + 12, iy, z.row, w - 2 * f - 24, pd_tr("The bag is empty."), PD_MUTED, PD_MUTED_SHADOW, z.num);
        return;
    }
    const int rowH = sk_row_fit(z.row, ih), total = (v->count + 1) / 2 * rowH, iw = w - 2 * f - (total > ih ? 10 : 0), cw = iw / 2;
    ui->bagScroll = sk_scroll(ui, ui->bagScroll, ui->bagCursor / 2 * rowH, rowH, total, ih);
    pd_clip(c, ix, iy, iw, ih);
    for (int i = ui->bagScroll / rowH * 2; i < v->count; i++) {
        const int cx = ix + i % 2 * cw, cy = iy + i / 2 * rowH - ui->bagScroll;
        if (cy >= iy + ih) break;
        const struct bag_row* row = &v->rows[i];
        const int id = HIT_BAG_ROW + i;
        const bool pressed = ui->pressedId == id;
        const struct sk_ink ink = sk_row_face(c, cx, cy, cw, rowH, i == ui->bagCursor || pressed,
                                              pressed || (!ui->barFocus && !ui->pageStrip && !ui->bagAct));
        pd_draw_item_icon(c, g, row->item.id, cx + 6, cy + (rowH - PD_ITEM_ICON) / 2, false);
        char fallback[16], qty[12] = "";
        const char* name = row->name;
        if (!*name) {
            snprintf(fallback, sizeof fallback, pd_tr("ITEM %d"), row->item.id);
            name = fallback;
        }
        if (row->quantity) snprintf(qty, sizeof qty, "×%d", row->item.quantity);
        const int qw = *qty ? pd_text_sized_width(qty, z.num, 8) + 6 : 0;
        sk_text(c, cx + inset, cy, rowH, cw - inset - 8 - qw, name, ink.text, ink.shadow, z.num);
        if (*qty) sk_text_right(c, cx + cw - 8, cy, rowH, qw, qty, ink.value, ink.valueShadow, z.num);
        const int top = cy < iy ? iy : cy, bottom = cy + rowH > iy + ih ? iy + ih : cy + rowH;
        ui_add_scroll_hit(ui, cx, top, cw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, x + w - f, iy, ih, ui->bagScroll, total);

    if (ui->bagItemShown != v->rows[ui->bagCursor].item.id) ui->bagAct = 0;
    ui->bagItemShown = v->rows[ui->bagCursor].item.id;
    if (plain) {
        ui->bagAct = 0;
        return;
    }
    const char* text = pd_item_description(g, ui->bagItemShown);
    if (!*text) text = v->rows[ui->bagCursor].name;
    if (host && host->bagActs) {
        if (host->itemCanUse && host->itemCanUse(ui->bagItemShown)) ui->bagActs |= 1;
        if (host->itemCanGive && host->itemCanGive(ui->bagItemShown)) ui->bagActs |= 2;
    }
    if (ui->barFocus || ui->pageStrip || !ui->bagActs) ui->bagAct = 0;
    if (ui->bagAct && !(ui->bagActs >> (ui->bagAct - 1) & 1)) ui->bagAct = ui->bagActs & 1 ? 1 : 2;
    const int taken = ui->bagActs ? sk_bag_buttons(ui, c, x + w - df - 2, descY + df + 2, descH - 2 * df - 4) : 0;
    const int tx = x + df + 8, tw = w - 2 * (df + 8) - taken, most = descH >= 60 ? 3 : 2, lh = 16;
    const int lines = sk_wrap_lines(c, tw, most, text);
    pd_text_wrap(c, tx, descY + (descH - lines * lh) / 2, tw, lh, most, text, PD_LABEL, PD_LABEL_SHADOW);
}

bool pd_ui_bag_grid_control(struct pd_ui* ui, int dx, int dy, bool accept, bool sort) {
    const int last = ui->bagRowCount - 1;
    if (ui->bagAct && !sort) {
        if (accept) ui_press(ui, HIT_BAG_USE + ui->bagAct - 1);
        else if (dx && ui->bagActs == 3) ui->bagAct = dx > 0 ? 2 : 1;
        if (!accept && dy) ui->bagAct = 0;
        return accept || dy <= 0;
    }
    ui->bagAct = 0;
    if (accept && !sort && !ui->pageStrip) {
        ui->bagAct = ui->bagActs & 1 ? 1 : ui->bagActs ? 2 : 0;
        return true;
    }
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

static int sk_item_row(const struct pd_ui* ui, int at, int dy) {
    const struct pd_item_slot* slot = &ui->itemSlots[ui->itemMoveSlot];
    for (int i = at + dy; i >= 0 && i < PD_NUM_MOVES; i += dy)
        if (slot->moves[i]) return i;
    return at;
}

static void sk_item_moves(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_mon* m, int y) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, h = (c->h - y - 3 * z.gap) / PD_NUM_MOVES;
    char text[40];
    if (ui->itemCursor < 0 || ui->itemCursor >= PD_NUM_MOVES || !ui->itemSlots[ui->itemMoveSlot].moves[ui->itemCursor]) ui->itemCursor = sk_item_row(ui, -1, 1);
    for (int i = 0; i < PD_NUM_MOVES; i++) {
        const int top = y + i * (h + z.gap), move = m->moves[i], id = HIT_ITEM_MOVE + i;
        const bool ok = move && ui->itemSlots[ui->itemMoveSlot].moves[i], on = ok && (ui->itemCursor == i || ui->pressedId == id);
        if (!move) continue;
        pd_chip_face(c, x, top, w, h, on);
        const uint32_t ink = ok ? pd_chip_text(on) : PD_MUTED, shadow = ok ? pd_chip_shadow(on) : PD_MUTED_SHADOW;
        const int badge = ui_type_badge_for(c, x + 12, top + h / 2 - 6, g, pd_move_type(g, move)), most = pd_move_max_pp(g, move);
        if (most > 0) snprintf(text, sizeof text, "PP %d / %d", m->pp[i], most);
        else snprintf(text, sizeof text, "PP %d", m->pp[i]);
        const int pw = pd_text_sized_width(text, z.num, 8);
        sk_text_right(c, x + w - 12, top, h, pw, text, ink, shadow, z.num);
        sk_text(c, x + badge + 20, top, h, w - badge - pw - 40, pd_move_name(g, move, text, sizeof text), ink, shadow, z.title);
        if (ok) ui_add_hit(ui, x, top, w, h, id);
    }
}

static void sk_item_pick(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_snapshot* s) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, back = z.corner + 12, y = CONTENT_Y + z.strip + z.gap;
    const bool moves = ui->itemMoveSlot >= 0 && ui->itemMoveSlot < s->partyCount;
    char text[96];
    ui->itemPage = true;
    bool any = moves;
    for (int i = 0; i < s->partyCount; i++) any |= ui->itemSlots[i].ok;
    if (!any) ui->itemCursor = PD_PARTY_SIZE;
    if (moves && ui->itemForget) snprintf(text, sizeof text, "%s", pd_tr("Forget which move?"));
    else snprintf(text, sizeof text, pd_tr(!any && !ui->itemGive ? "%s won't help anyone" : moves ? "Use %s on which move?" : ui->itemGive ? "Give %s to:" : "Use %s on:"), pd_item_name(g, ui->itemId));
    pd_draw_item_icon(c, g, ui->itemId, x + 2, CONTENT_Y + (z.strip - PD_ITEM_ICON) / 2, false);
    sk_text(c, x + 32, CONTENT_Y, z.strip, w - back - 40, text, PD_LABEL, PD_LABEL_SHADOW, z.title);
    if (!moves && ui->itemCursor < 0) {
        for (int i = 0; i < s->partyCount; i++) {
            const struct pd_mon *m = &s->party[i], *best = ui->itemCursor < 0 ? NULL : &s->party[ui->itemCursor];
            if (ui->itemSlots[i].ok && (!best || (!ui->itemGive && m->hp * best->maxHp < best->hp * m->maxHp))) ui->itemCursor = i;
        }
    }
    if (ui->itemCursor > PD_PARTY_SIZE) ui->itemCursor = PD_PARTY_SIZE;
    sk_chip(ui, c, x + w - back, CONTENT_Y, back, z.strip, pd_tr("BACK"), ui->itemCursor == PD_PARTY_SIZE, false, HIT_ITEM_CANCEL);
    if (moves) sk_item_moves(ui, c, g, &s->party[ui->itemMoveSlot], y);
    else ui_item_cards(ui, c, g, s, y);
}

bool pd_ui_item_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    if (ui->itemMoveSlot >= 0) {
        if (accept && ui->itemCursor >= 0) ui_press(ui, HIT_ITEM_MOVE + ui->itemCursor);
        else if (dy) ui->itemCursor = sk_item_row(ui, ui->itemCursor, dy > 0 ? 1 : -1);
        return true;
    }
    const int count = ui->drawn ? ui->drawn->partyCount : 0, at = ui->itemCursor;
    if (at >= PD_PARTY_SIZE) {
        if (accept) ui_press(ui, HIT_ITEM_CANCEL);
        else if (dy > 0) ui->itemCursor = count > 1 ? 1 : 0;
        return true;
    }
    if (accept) {
        ui_press(ui, HIT_ITEM_SLOT + at);
        return true;
    }
    if (dx > 0 && at % 2 == 0 && at + 1 < count) ui->itemCursor++;
    if (dx < 0 && at % 2) ui->itemCursor--;
    if (dy > 0 && at / 2 < (count - 1) / 2) ui->itemCursor = at + 2 < count ? at + 2 : count - 1;
    if (dy < 0) ui->itemCursor = at < 2 ? PD_PARTY_SIZE : at - 2;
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
