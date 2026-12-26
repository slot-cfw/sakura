static struct {
    int x, w, y, h, count, ids[8];
} skSide;

static bool sk_area_here(const struct pd_game* g, const struct pd_host_info* host) {
    const struct pd_area_tables* t = area_tables(g, host);
    return t && areaHere.ok && areaHere.t == t && areaHere.rom == pd_rom_id(g);
}

static int sk_map_side_width(void) { return sk_size().strip > 30 ? 74 : 60; }

static void sk_map_view(struct pd_ui* ui, struct pd_canvas* c, int cropW, int cropH, int foot, bool fill) {
    const struct sk_size z = sk_size();
    const int w = c->w - 2 * MARGIN, avail = c->h - CONTENT_Y - foot, most = w - sk_map_side_width() - z.gap;
    int mw = most, mh = mw * cropH / cropW;
    if (mh > avail) {
        mh = avail;
        mw = mh * cropW / cropH;
    }
    const int fw = fill ? most : mw, fh = fill ? avail : mh;
    view.x = MARGIN + (fw - mw) / 2 + 1;
    view.y = CONTENT_Y + (fh - mh) / 2 + 1;
    view.w = mw > 3 ? mw - 2 : 1;
    view.h = mh > 3 ? mh - 2 : 1;
    skSide.x = MARGIN + fw + z.gap;
    skSide.w = MARGIN + w - skSide.x;
    skSide.y = CONTENT_Y;
    skSide.h = fh;
    ui->mapSide = true;
    pd_fill(c, MARGIN, CONTENT_Y, fw, fh, 0x202828);
}

static void sk_map_side(struct pd_ui* ui, struct pd_canvas* c, const char* const* labels, const int* ids, int n) {
    const int gap = sk_size().gap;
    skSide.count = n;
    for (int i = 0; i < n; i++) {
        skSide.ids[i] = ids[i];
        const int top = i * (skSide.h + gap) / n, bottom = (i + 1) * (skSide.h + gap) / n - gap;
        const char* const text = pd_tr(labels[i]);
        const char* const cut = strchr(text, ' ');
        const int h = bottom - top, y = skSide.y + top;
        const bool two = cut && h >= 30 && pd_text_sized_width(text, 8, 8) > skSide.w - 8;
        sk_chip(ui, c, skSide.x, y, skSide.w, h, two ? "" : text, false, false, ids[i]);
        if (!two) continue;
        char first[32];
        snprintf(first, sizeof first, "%.*s", (int) (cut - text), text);
        const bool on = ui->pressedId == ids[i];
        sk_text_mid(c, skSide.x + 4, y + h / 2 - 15, skSide.w - 8, 15, first, pd_chip_text(on), pd_chip_shadow(on), 8);
        sk_text_mid(c, skSide.x + 4, y + h / 2, skSide.w - 8, 15, cut + 1, pd_chip_text(on), pd_chip_shadow(on), 8);
    }
}

static void sk_map_name(struct pd_canvas* c, const char* name, const char* more, int cursorX, int cursorY, int foot) {
    const struct sk_size z = sk_size();
    const int top = CONTENT_Y + skSide.h + z.gap, left = c->h - top - foot;
    char text[96];
    snprintf(text, sizeof text, "%s%s%s", name ? name : "", more && *more ? "  " : "", more ? more : "");
    if (left >= 24) {
        const int w = c->w - 2 * MARGIN;
        pd_list_box(c, MARGIN, top, w, left);
        sk_text(c, MARGIN + 12, top, left, w - 24, text, PD_LABEL, PD_LABEL_SHADOW, z.num);
        return;
    }
    if (!*text) return;
    int w = pd_text_sized_width(text, z.num, 8) + 28;
    if (w > view.w - 16) w = view.w - 16;
    int x = view.x + view.w - 8 - w;
    const int y = view.y + view.h - 8 - z.line;
    if (cursorX >= x - 8 && cursorY >= y - 8) x = view.x + 8;
    pd_list_box(c, x, y, w, z.line);
    sk_text(c, x + 14, y, z.line, w - 28, text, PD_LABEL, PD_LABEL_SHADOW, z.num);
}

static void sk_area_floors(struct pd_ui* ui, struct pd_canvas* c, const struct pd_area* a, int shown, int here) {
    const struct sk_size z = sk_size();
    const char* labels[PD_AREA_MAX_FLOORS];
    int ids[PD_AREA_MAX_FLOORS];
    const int most = (c->w - 2 * MARGIN + z.gap) / (40 + z.gap), n = a->count < most ? a->count : most;
    int first = shown - n / 2;
    if (first > a->count - n) first = a->count - n;
    if (first < 0) first = 0;
    for (int i = 0; i < n; i++) {
        labels[i] = a->floors[first + i].label;
        ids[i] = HIT_MAP_FLOOR + first + i;
    }
    sk_strip(ui, c, MARGIN, c->h - z.strip, c->w - 2 * MARGIN, labels, ids, n, shown - first, -1);
    for (int i = ui->hitCount - n; i < ui->hitCount; i++)
        if (i >= 0 && ui->hits[i].id == HIT_MAP_FLOOR + here) pd_fill(c, ui->hits[i].x + 5, ui->hits[i].y + 5, 4, 4, PD_VALUE);
}

int pd_ui_map_side(int* ids, int cap) {
    int n = 0;
    while (n < skSide.count && n < cap) ids[n] = skSide.ids[n], n++;
    return n;
}

bool pd_ui_map_tile(int tx, int ty, int* x, int* y, int* w, int* h) {
    if (crop.r <= crop.l || crop.b <= crop.t) return false;
    *x = sx(tx * 8);
    *y = sy(ty * 8);
    *w = sx(tx * 8 + 8) - *x;
    *h = sy(ty * 8 + 8) - *y;
    return true;
}

bool ui_map_step(struct pd_ui* ui) {
    static const int IDS[] = { HIT_MAP_AREA, HIT_MAP_REGION };
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < ui->hitCount; i++)
            if (ui->hits[i].id == IDS[k]) return ui_map_act(ui, IDS[k]);
    return false;
}
