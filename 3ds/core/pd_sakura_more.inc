static void sk_more_status(const struct pd_ui* ui, const struct pd_game* g, enum pd_tab tab, char* out, size_t len) {
    const struct pd_snapshot* s = ui->drawn;
    *out = 0;
    if (tab == PD_TAB_GUIDE && s && s->valid && g->cfg) {
        snprintf(out, len, "%s", pd_mapsec_name(g, s->mapsec));
    } else if (tab == PD_TAB_NUZLOCKE) {
        snprintf(out, len, "%s", pd_tr(ui->nuzlockeRunning ? "ON" : "OFF"));
    } else if (tab == PD_TAB_HUNT) {
        const struct pd_hunt* h = pd_hunt_active();
        if (h) snprintf(out, len, "%s%s%d", h->targetName, *h->targetName ? "  " : "", h->count);
        else snprintf(out, len, "%s", pd_tr("OFF"));
    } else if (tab == PD_TAB_CARD && s && s->valid) {
        struct pd_card_info card;
        if (!pd_card_info(g, s, &card)) return;
        int n = 0;
        for (int i = 0; i < 16; i++) n += card.badges >> i & 1;
        snprintf(out, len, "%s %d", pd_tr("BADGES"), n);
    }
}

static bool sk_more(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g) {
    enum pd_tab more[UI_BAR_CHOICES];
    const int n = ui_more_tabs(ui, g, more);
    if (!sk_fits(c) || !n) return false;
    const struct sk_size z = sk_size();
    const bool big = z.strip >= 38;
    const int cols = n < 2 ? 1 : n > 8 ? 3 : 2, rows = (n + cols - 1) / cols, w = c->w - 2 * MARGIN;
    const int fit = n < 2 ? 3 : rows, cw = (w - z.gap * (cols - 1)) / cols, ch = (c->h - CONTENT_Y - z.gap * (fit - 1)) / fit;
    int icon = big ? 48 : 32;
    if (icon > ch - 12) icon = ch - 12 >= 32 ? 32 : 16;
    if (cols > 2 && icon > 32) icon = 32;
    ui->moreTiles = true;
    for (int i = 0; i < n; i++) {
        const bool last = i == n - 1;
        const int x = MARGIN + i % cols * (cw + z.gap), y = CONTENT_Y + i / cols * (ch + z.gap), tw = last ? MARGIN + w - x : cw;
        const int id = HIT_OPTION + i, side = big && cols < 3 ? 20 : 10, tx = x + side + icon + (big ? 16 : 10), room = x + tw - 8 - tx;
        const bool on = ui->pressedId == id || (ui->focusId == id && !ui->barFocus);
        char text[48];
        sk_more_status(ui, g, more[i], text, sizeof text);
        pd_chip_face(c, x, y, tw, ch, on);
        const struct pd_art* art = ui_tab_art(more[i]);
        if (art) ui_icon_smooth(c, art, NULL, 0, x + side, y + (ch - icon) / 2, icon);
        const bool two = *text && ch >= 40;
        sk_text(c, tx, two ? y + ch / 2 - 19 : y + ch / 2 - 9, 18, room, ui_tab_label(more[i]), pd_chip_text(on), pd_chip_shadow(on), z.title);
        if (two) sk_text(c, tx, y + ch / 2 + 2, 16, room, text, on ? pd_chip_text(on) : PD_MUTED, on ? pd_chip_shadow(on) : PD_MUTED_SHADOW, 8);
        ui_add_hit(ui, x, y, tw, ch, id);
    }
    return true;
}
