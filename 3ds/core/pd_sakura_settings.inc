enum { SK_MAKEOVER, SK_SPEED, SK_GAMEPLAY, SK_SCREEN, SK_OVERLAYS, SK_LOOK, SK_COMPANION, SK_CONTROLS, SK_APP, SK_COUNT };
static const char* const SK_NAMES[SK_COUNT] = {
    "MAKEOVER", "FF / SPEED", "GAMEPLAY", "SCREEN", "OVERLAYS", "LOOK", "COMPANION", "CONTROLS", "APP" };

enum { SK_COLUMNS = 2, SK_GAP = 4 };

static struct {
    bool on, drawing, measuring;
    int pickCount, pickCurrent;
    int group, open, rowH, num, y, x, w;
    int rows[SK_COUNT];
} sk;

static int sk_row_height(int w) { return w >= 400 ? 44 : w >= 320 ? 36 : 26; }

static int sk_group_of(int row, int group) {
    switch (row) {
    case SETTING_HUD:
    case SETTING_STATUS_BAR:
    case SETTING_PERF:
    case SETTING_SPEED_CHIP: return SK_OVERLAYS;
    case SETTING_COMPANION_BTN: return SK_CONTROLS;
    default: return group;
    }
}

static const char* sk_name(int group) {
    if (group == SK_OVERLAYS) {
        const char* one = pd_tr("OVERLAY");
        return strcmp(one, "OVERLAY") ? one : SK_NAMES[group];
    }
    return pd_tr(SK_NAMES[group]);
}

static void sk_row(struct pd_ui* ui, struct pd_canvas* c, int row, const char* label, const char* value) {
    if (pendingGroup) {
        for (int i = 0; i < SK_COUNT; i++)
            if (!strcmp(pendingGroup, SK_NAMES[i])) sk.group = i;
        pendingGroup = NULL;
    }
    const int group = sk_group_of(row, sk.group);
    if (!sk.drawing) {
        sk.rows[group]++;
        return;
    }
    if (group != sk.open) return;
    const int id = HIT_SETTING + row, y = sk.y;
    sk.y += sk.rowH;
    if (row >= 0) settings_nav_row(ui, id, y + ui->settingsScroll - listTop);
    if (y >= listBottom || y + sk.rowH <= listTop) return;
    const bool on = row >= 0 && (ui->pressedId == id || (ui->shoulderTabs && !ui->barFocus && ui->overlay == PD_OVERLAY_NONE && ui->settingsNavId == id));
    const struct pd_key* key = pd_style ? &pd_style->tabOpen : NULL;
    if (on) pd_fill(c, sk.x, y, sk.w, sk.rowH, key ? key->low : PD_ROW_SELECTED);
    else pd_fill(c, sk.x, y + sk.rowH - 1, sk.w, 1, PD_DIVIDER);
    const uint32_t ink = row < 0 ? PD_MUTED : on && key ? key->text : PD_LABEL;
    const uint32_t inkShadow = row < 0 ? PD_MUTED_SHADOW : on && key ? key->shadow : PD_LABEL_SHADOW;
    const uint32_t valueInk = row < 0 || (on && key) ? ink : PD_VALUE;
    const uint32_t valueShadow = row < 0 || (on && key) ? inkShadow : PD_VALUE_SHADOW;
    label = pd_tr(row == SETTING_COMPANION_BTN ? "MENU BUTTON" : label);
    value = value ? pd_tr(value) : "";
    const int x = sk.x + 8, room = sk.w - 16, gap = *value ? 8 : 0;
    int num = sk.num;
    if (pd_text_sized_width(label, num, 8) + pd_text_sized_width(value, num, 8) + gap > room) num = 8;
    int labelW = pd_text_sized_width(label, num, 8), valueW = pd_text_sized_width(value, num, 8);
    if (labelW > room * 2 / 3 && labelW + valueW + gap > room) labelW = room * 2 / 3;
    if (valueW > room - labelW - gap) valueW = room - labelW - gap;
    sk_text(c, x, y, sk.rowH, labelW, label, ink, inkShadow, num);
    if (*value) sk_text(c, x + room - valueW, y, sk.rowH, valueW, value, valueInk, valueShadow, num);
    if (row < 0) return;
    const int top = y < listTop ? listTop : y, bottom = y + sk.rowH > listBottom ? listBottom : y + sk.rowH;
    ui_add_scroll_hit(ui, sk.x, top, sk.w, bottom - top, id);
}

static void sk_rows(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_host_info* host) {
    int unused = -10000;
    sk.group = SK_GAMEPLAY;
    pendingGroup = NULL;
    if (host->gameOptionCount > 0) {
        const int at = host->gameOptionCurrent;
        const char* name = at >= 0 && at < host->gameOptionCount ? host->gameOptions[at] : "NONE";
        if (!strncmp(name, "Pokémon ", strlen("Pokémon "))) name += strlen("Pokémon ");
        sk_row(ui, c, SETTING_PLAYS_AS, "PLAYS AS", name);
    }
    compact_rows(ui, c, 0, &unused, 0, host, g);
}

static int sk_visible(int out[SK_COUNT]) {
    int n = 0;
    for (int i = 0; i < SK_COUNT; i++)
        if (sk.rows[i]) out[n++] = i;
    return n;
}

static int sk_selected(const struct pd_ui* ui, const int* groups, int n) {
    for (int i = 0; i < n; i++)
        if (groups[i] == ui->settingsRail) return i;
    return 0;
}

static void sk_tiles(struct pd_ui* ui, struct pd_canvas* c) {
    int groups[SK_COUNT];
    const int n = sk_visible(groups), selected = sk_selected(ui, groups, n), lines = (n + SK_COLUMNS - 1) / SK_COLUMNS;
    if (!n) return;
    const int w = c->w - 2 * MARGIN, h = c->h - CONTENT_Y - 2;
    const int tileW = (w - SK_GAP) / SK_COLUMNS, tileH = (h - SK_GAP * (lines - 1)) / lines;
    ui->settingsRail = groups[selected];
    for (int i = 0; i < n; i++) {
        const int col = i % SK_COLUMNS, id = HIT_SETTINGS_GROUP + groups[i];
        const int x = MARGIN + col * (tileW + SK_GAP), y = CONTENT_Y + i / SK_COLUMNS * (tileH + SK_GAP);
        const int width = col || i == n - 1 ? MARGIN + w - x : tileW;
        const bool on = ui->pressedId == id || (ui->shoulderTabs && !ui->barFocus && i == selected);
        const char* name = sk_name(groups[i]);
        int num = 11;
        if (pd_text_sized_width(name, num, 8) > width - 12) num = 8;
        int textW = pd_text_sized_width(name, num, 8);
        if (textW > width - 12) textW = width - 12;
        pd_chip_face(c, x, y, width, tileH, on);
        sk_text(c, x + (width - textW) / 2, y, tileH, textW, name, pd_chip_text(on), pd_chip_shadow(on), num);
        ui_add_hit(ui, x, y, width, tileH, id);
    }
}

static void sk_page(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_host_info* host) {
    const int x = MARGIN, w = c->w - 2 * MARGIN, barH = sk_row_height(c->w), back = HIT_SETTING + SETTING_PAGE_BACK;
    const bool pressed = ui->pressedId == back;
    sk.num = c->w >= 400 ? 9 : 8;
    pd_chip_face(c, x, CONTENT_Y, w, barH, pressed);
    pd_triangle(c, x + 9, CONTENT_Y + barH / 2 - 6, 6, PD_LEFT, pd_chip_text(pressed));
    sk_text(c, x + 24, CONTENT_Y, barH, w - 32, sk_name(sk.open), pd_chip_text(pressed), pd_chip_shadow(pressed), sk.num);
    ui_add_hit(ui, x, CONTENT_Y, w, barH, back);

    const int boxY = CONTENT_Y + barH + 2, boxH = c->h - boxY - 2, frame = pd_list_box(c, x, boxY, w, boxH);
    listTop = boxY + frame;
    listBottom = boxY + boxH - frame;
    const int view = listBottom - listTop, count = sk.rows[sk.open];
    sk.rowH = barH;
    if (count * barH > view && view / count >= barH * 9 / 10) sk.rowH = view / count;
    const int total = count * sk.rowH;
    const bool bar = total > view;
    sk.x = x + frame;
    sk.w = w - 2 * frame - (bar ? SCROLL_BAR_W + 4 : 0);
    ui->settingsNavHeight = view;
    ui->settingsScroll = ui_clamp_scroll(ui->settingsScroll, total, view);
    ui_add_scroll_hit(ui, x, listTop, w, view, HIT_SETTINGS_LIST);
    pd_clip(c, x + frame, listTop, w - 2 * frame, view);
    sk.y = listTop - ui->settingsScroll;
    sk.drawing = true;
    sk_rows(ui, c, g, host);
    sk.drawing = false;
    pd_unclip(c);
    if (bar)
        ui_scroll_rail(ui, c, x + w - frame - SCROLL_BAR_W - 2, listTop + 2, SCROLL_BAR_W, view - 4, ui->settingsScroll, total, view);
}

static bool sk_settings(struct pd_ui* ui, struct pd_canvas* c, const struct pd_game* g, const struct pd_host_info* host) {
    sk.on = ui_sakura(host) && !ui->optionSource;
    ui->menuButtonKept = sk.on;
    ui->fewButtons = sk.on && host->fewButtons;
    if (!sk.on) return false;
    ui->viewExpand = host->hasExpand && host->expandGame;
    ui->zoomCount = host->zoomCount;
    ui->zoomLabels = host->zoomLabels;
    mutedUi = ui;
    paged = railed = filtering = false;
    pageOn = PG_HOME;
    gameKeys = NULL;
    groupCount = 0;
    memset(sk.rows, 0, sizeof sk.rows);
    sk.drawing = false;
    pd_clip(c, 0, 0, 0, 0);
    sk_rows(ui, c, g, host);
    pd_unclip(c);
    if (ui->settingsPage < 0 || ui->settingsPage > SK_COUNT || (ui->settingsPage && !sk.rows[ui->settingsPage - 1]))
        ui->settingsPage = 0;
    sk.open = ui->settingsPage - 1;
    if (sk.open < 0) sk_tiles(ui, c);
    else sk_page(ui, c, g, host);
    return true;
}

static void sk_open(struct pd_ui* ui, int group) {
    if (group < 0 || group >= SK_COUNT || !sk.rows[group]) return;
    ui->settingsRail = group;
    ui->settingsPage = group + 1;
    ui->settingsScroll = 0;
    ui->settingsNavId = -1;
}

bool ui_settings_step(struct pd_ui* ui, int dir) {
    if (!sk.on || !ui->settingsPage) return false;
    int at = ui->settingsPage - 1;
    do at = (at + SK_COUNT + dir) % SK_COUNT;
    while (!sk.rows[at]);
    sk_open(ui, at);
    return true;
}

bool ui_settings_adjustable(const struct pd_ui* ui) {
    if (!sk.on) return false;
    for (int i = 0; i < ui->settingsNavCount; i++)
        if (ui->settingsNav[i].id == ui->settingsNavId) return ui->settingsNavId != HIT_SETTING + SETTING_PAGE_BACK;
    return false;
}

int ui_pick_measure(struct pd_ui* ui, int* current) {
    static uint32_t pixel[1];
    struct pd_canvas c;
    pd_canvas_init(&c, 1, 1, pixel);
    const int hits = ui->hitCount, start = ui->startId;
    sk.pickCount = sk.pickCurrent = 0;
    const bool list = ui->overlay != PD_OVERLAY_TAB_BAR && ui->overlay != PD_OVERLAY_PICK_GAME &&
                      (ui->overlay < PD_OVERLAY_CONFIRM_SAVE || ui->overlay > PD_OVERLAY_CONFIRM_LEAVE) &&
                      ui->overlay != PD_OVERLAY_CONFIRM_BOX && ui->overlay != PD_OVERLAY_CONFIRM_RESET && ui->overlay != PD_OVERLAY_CONFIRM_RESTART;
    if (list) {
        sk.measuring = true;
        ui_overlay(ui, &c);
        sk.measuring = false;
    }
    ui->hitCount = hits;
    ui->startId = start;
    *current = sk.pickCurrent;
    return sk.pickCount;
}

static bool sk_back(struct pd_ui* ui) {
    ui->settingsRail = ui->settingsPage - 1;
    ui->settingsPage = 0;
    ui->settingsScroll = 0;
    ui->settingsNavId = -1;
    return true;
}

static bool sk_control(struct pd_ui* ui, int dx, int dy, bool accept) {
    if (ui->settingsPage) return false;
    int groups[SK_COUNT];
    const int n = sk_visible(groups);
    int at = sk_selected(ui, groups, n);
    if (!n) return true;
    if (dy < 0 && at >= SK_COLUMNS) at -= SK_COLUMNS;
    else if (dy > 0 && at / SK_COLUMNS < (n - 1) / SK_COLUMNS) at = at + SK_COLUMNS < n ? at + SK_COLUMNS : n - 1;
    if (dx < 0 && at % SK_COLUMNS) at--;
    else if (dx > 0 && at % SK_COLUMNS < SK_COLUMNS - 1 && at + 1 < n) at++;
    ui->settingsRail = groups[at];
    if (accept) sk_open(ui, groups[at]);
    return true;
}

void ui_settings_tapped(struct pd_ui* ui, int id) {
    if (!sk.on || ui->tab != PD_TAB_SETTINGS || ui->overlay != PD_OVERLAY_NONE) return;
    for (int i = 0; i < ui->settingsNavCount; i++)
        if (ui->settingsNav[i].id == id) ui->settingsNavId = id;
}

static int sk_option_height(const struct pd_ui* ui, const struct pd_canvas* c, int lines, int room) {
    if (!sk.on || ui->tab != PD_TAB_SETTINGS || lines <= 0) return ROW_H;
    const int tall = sk_row_height(c->w), fits = room / lines;
    return fits >= tall ? tall : fits > ROW_H ? fits : ROW_H;
}
