#include "../core/pd_settings.h"
#include "../core/pd_ui_internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t pixels[512 * 384];
static struct pd_settings settings;
static struct pd_ui ui;
static struct pd_canvas canvas;
static struct pd_game game;
static struct pd_snapshot snap;
static struct pd_host_info host;

static void shot(const char* name) {
    if (!getenv("PD_SHOT_DIR")) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%dx%d-%s.ppm", getenv("PD_SHOT_DIR"), canvas.w, canvas.h, name);
    FILE* f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6\n%d %d\n255\n", canvas.w, canvas.h);
    for (int i = 0; i < canvas.w * canvas.h; i++) {
        fputc(pixels[i] >> 16 & 255, f);
        fputc(pixels[i] >> 8 & 255, f);
        fputc(pixels[i] & 255, f);
    }
    fclose(f);
}

static void draw(void) {
    pd_look_apply(&game, &settings);
    pd_ui_draw(&ui, &canvas, &game, &snap, &host);
}

static const struct pd_hit* hit(int id) {
    for (int i = 0; i < ui.hitCount; i++)
        if (ui.hits[i].id == id) return &ui.hits[i];
    return NULL;
}

static void tap(int id) {
    const struct pd_hit* h = hit(id);
    assert(h);
    const int x = h->x + h->w / 2, y = h->y + h->h / 2;
    pd_ui_touch(&ui, x, y, true);
    pd_ui_touch(&ui, x, y, false);
    draw();
}

static void press(int dx, int dy, bool a) {
    if (!pd_ui_settings_rail_control(&ui, dx, dy, a)) pd_ui_settings_control(&ui, dy, a);
    draw();
}

static void start(int w, int h) {
    memset(&host, 0, sizeof host);
    host.batteryPct = -1;
    host.hasCoreRows = host.hasFontType = host.hasFlightArea = host.flightSupported = true;
    host.wildSupported = host.fieldSupported = host.hideScreenMode = host.frontendOwnsPlayback = true;
    host.hasExpand = host.expandGame = host.hasStatusBar = host.hasHud = host.hasPerf = host.hasSpeedChip = true;
    host.hasDisplayFilter = host.hasButtonRows = host.hasQuickMenu = host.dayNightSupported = true;
    host.followerSupported = true;
    host.playerLooks = 255;
    static const char* const ZOOMS[] = { "1x", "1.25x", "1.5x", "2x" };
    host.zoomLabels = ZOOMS;
    host.zoomCount = 4;
    host.hasZoomScenes = true;
    pd_settings_defaults(&settings);
    settings.aspect = PD_ASPECT_EXPAND;
    pd_ui_init(&ui, &settings);
    ui.shoulderTabs = true;
    ui.tab = PD_TAB_SETTINGS;
    pd_canvas_init(&canvas, w, h, pixels);
    draw();
}

static int tiles(void) {
    int n = 0;
    for (int i = 0; i < 10; i++) n += hit(HIT_SETTINGS_GROUP + i) != NULL;
    return n;
}

static void inside(void) {
    for (int i = 0; i < ui.hitCount; i++) {
        const struct pd_hit* h = &ui.hits[i];
        assert(h->x >= 0 && h->y >= 0 && h->w > 0 && h->h > 0);
        assert(h->x + h->w <= canvas.w && h->y + h->h <= canvas.h);
    }
}

static void test_tiles(int w, int h, int tileMin, int rowMin, int bar) {
    start(w, h);
    assert(tiles() == 8 && !hit(HIT_SETTING + SETTING_FLY_STYLE));
    inside();
    for (int i = 0; i < 10; i++) {
        const struct pd_hit* t = hit(HIT_SETTINGS_GROUP + i);
        if (t) assert(t->h >= tileMin && t->w >= w / 2 - 12);
    }
    assert(hit(HIT_TAB + PD_TAB_SETTINGS)->h == bar);
    shot("tiles");
    press(1, 0, false);
    press(0, 0, true);
    const struct pd_hit* row = hit(HIT_SETTING + SETTING_FLY_STYLE);
    assert(row && row->h >= rowMin && !tiles());
    assert(ui.settingsNavId == HIT_SETTING + SETTING_FLY_STYLE);
    inside();
    shot("gameplay");
    const bool classic = settings.flyClassic;
    press(0, 0, true);
    assert(settings.flyClassic != classic);
    for (int i = 0; i < 20; i++) press(0, 1, false);
    assert(ui.settingsNavId == HIT_SETTING + SETTING_RUN_INDOORS && hit(ui.settingsNavId));
    assert(pd_ui_back(&ui));
    draw();
    assert(tiles() == 8);
    press(0, 0, true);
    assert(hit(HIT_SETTING + SETTING_FLY_STYLE));
    tap(HIT_SETTING + SETTING_PAGE_BACK);
    assert(tiles() == 8 && !pd_ui_back(&ui));
}

static void test_every_page(int w, int h) {
    start(w, h);
    for (int i = 0; i < 10; i++) {
        if (!hit(HIT_SETTINGS_GROUP + i)) continue;
        tap(HIT_SETTINGS_GROUP + i);
        assert(ui.settingsNavCount > 0);
        char name[24];
        snprintf(name, sizeof name, "page-%d", i);
        shot(name);
        for (int n = 0; n < ui.settingsNavCount; n++) {
            assert(ui.settingsNavId == ui.settingsNav[n].id && hit(ui.settingsNavId));
            inside();
            press(0, 1, false);
        }
        assert(pd_ui_back(&ui));
        draw();
    }
}

static bool offered(int page, int id) {
    ui.settingsPage = page + 1;
    ui.settingsScroll = 0;
    draw();
    for (int i = 0; i < ui.settingsNavCount; i++)
        if (ui.settingsNav[i].id == HIT_SETTING + id) return true;
    return false;
}

static void test_moved_rows(void) {
    start(341, 256);
    tap(HIT_SETTINGS_GROUP + 4);
    assert(hit(HIT_SETTING + SETTING_HUD) && hit(HIT_SETTING + SETTING_STATUS_BAR));
    assert(hit(HIT_SETTING + SETTING_PERF) && hit(HIT_SETTING + SETTING_SPEED_CHIP));
    pd_ui_back(&ui);
    draw();
    tap(HIT_SETTINGS_GROUP + 6);
    assert(hit(HIT_SETTING + SETTING_TAB_BAR) && !offered(6, SETTING_COMPANION_BTN));
    tap(HIT_SETTING + SETTING_EXTRA_TOOLS);
    assert(settings.noExtraTools && ui.action == PD_ACTION_SETTINGS_CHANGED);
    tap(HIT_SETTING + SETTING_EXTRA_TOOLS);
    assert(!settings.noExtraTools);
    ui.action = PD_ACTION_NONE;
    assert(offered(7, SETTING_COMPANION_BTN) && offered(7, SETTING_QUICK_BTN));
}

static void test_drag(void) {
    start(341, 256);
    tap(HIT_SETTINGS_GROUP + 3);
    const struct pd_settings before = settings;
    const struct pd_hit* h = hit(ui.settingsNav[2].id);
    const int x = h->x + 20, y = h->y + 5;
    pd_ui_touch(&ui, x, y, true);
    for (int i = 0; i < 60; i += 5) pd_ui_touch(&ui, x, y - i, true);
    pd_ui_touch(&ui, x, y - 60, false);
    draw();
    assert(ui.settingsScroll > 0 && ui.overlay == PD_OVERLAY_NONE);
    assert(!memcmp(&before, &settings, sizeof before));
}

static void test_odd_and_emptied(void) {
    start(341, 256);
    host.dayNightSupported = host.flightSupported = host.followerSupported = false;
    host.playerLooks = 0;
    draw();
    assert(tiles() == 7);
    assert(hit(HIT_SETTINGS_GROUP + 8)->w > 300);
    for (int i = 0; i < 6; i++) press(0, 1, false);
    press(0, 0, true);
    assert(hit(HIT_SETTING + SETTING_LANGUAGE));
    pd_ui_back(&ui);
    start(341, 256);
    tap(HIT_SETTINGS_GROUP + 0);
    host.dayNightSupported = host.flightSupported = host.followerSupported = false;
    host.playerLooks = 0;
    draw();
    assert(tiles() == 7);
}

static void test_overlays(int w, int h) {
    static const int OPEN[] = { PD_OVERLAY_PICK_THEME, PD_OVERLAY_PICK_LANGUAGE, PD_OVERLAY_TAB_BAR, PD_OVERLAY_HUD,
                                PD_OVERLAY_CONFIRM_RESET, PD_OVERLAY_PICK_SIDE_BARS };
    start(w, h);
    for (size_t i = 0; i < sizeof OPEN / sizeof *OPEN; i++) {
        ui.overlay = OPEN[i];
        draw();
        inside();
        for (int k = 0; k < ui.hitCount; k++)
            if (ui.hits[k].id >= HIT_OPTION && ui.hits[k].id < HIT_OPTION + 40) assert(ui.hits[k].h >= 26);
        char name[24];
        snprintf(name, sizeof name, "overlay-%d", (int) i);
        shot(name);
    }
    ui.overlay = PD_OVERLAY_NONE;
}

static void test_languages(void) {
    for (int l = 0; l < PD_LANGS; l++) {
        start(341, 256);
        settings.language = l;
        draw();
        assert(tiles() == 8);
        char name[24];
        snprintf(name, sizeof name, "lang-%d", l);
        shot(name);
    }
    settings.language = PD_LANG_AUTO;
}

static void test_dark(int w, int h) {
    start(w, h);
    settings.darkMode = true;
    draw();
    shot("dark-tiles");
    tap(HIT_SETTINGS_GROUP + 0);
    shot("dark-page");
    settings.darkMode = false;
}

static void test_text(void) {
    pd_canvas_init(&canvas, 341, 256, pixels);
    assert(pd_text_sized_width("COMPANION", 1, 1) == pd_text_width_pixel("COMPANION"));
    assert(pd_text_sized_width("COMPANION", 11, 8) > pd_text_width_pixel("COMPANION"));
    assert(pd_text_sized(&canvas, 0, 0, "APP", 0, PD_NO_SHADOW, 11, 8) == pd_text_sized_width("APP", 11, 8));
}

static int nav_top(int id) {
    for (int i = 0; i < ui.settingsNavCount; i++)
        if (ui.settingsNav[i].id == HIT_SETTING + id) return ui.settingsNav[i].top;
    return -1;
}

static void test_fixed_rows_hidden(void) {
    start(480, 320);
    assert(offered(3, SETTING_ASPECT) && offered(3, SETTING_ZOOM));
    host.aspectHeld = true;
    assert(!offered(3, SETTING_ASPECT) && offered(3, SETTING_ZOOM));
    shot("aspect-held");
    host.zoomHeld = true;
    assert(!offered(3, SETTING_ASPECT) && !offered(3, SETTING_ZOOM));
    host.aspectHeld = host.zoomHeld = false;
    assert(offered(3, SETTING_ASPECT) && offered(3, SETTING_ZOOM));

    start(480, 320);
    host.followerReady = false;
    assert(!offered(0, SETTING_FOLLOWER));
    host.followerReady = true;
    assert(offered(0, SETTING_FOLLOWER));
    host.followerReady = host.expandGame = host.flightSupported = host.dayNightSupported = false;
    host.playerLooks = 0;
    ui.settingsPage = 0;
    draw();
    assert(!hit(HIT_SETTINGS_GROUP + 0));
    assert(!offered(3, SETTING_ASPECT));

    start(480, 320);
    settings.myThemeInGame = true;
    assert(offered(5, SETTING_THEME) && offered(5, SETTING_IN_GAME));
    const int below = nav_top(SETTING_IN_GAME);
    settings.myThemeInGame = false;
    assert(!offered(5, SETTING_THEME) && offered(5, SETTING_IN_GAME));
    assert(nav_top(SETTING_IN_GAME) < below);
}

static void test_buttons(int w, int h) {
    const int menu = HIT_SETTING + SETTING_COMPANION_BTN, quick = HIT_SETTING + SETTING_QUICK_BTN;
    start(w, h);
    settings.quickBtn = PD_BTN_R2;
    assert(offered(7, SETTING_COMPANION_BTN));
    shot("controls");
    for (int i = 0; i < 20; i++) {
        tap(quick);
        assert(settings.companionBtn == PD_BTN_X && settings.quickBtn != PD_BTN_X);
    }
    bool seen[PD_BUTTONS] = { false };
    for (int i = 0; i < 5; i++) {
        tap(menu);
        seen[settings.companionBtn] = true;
        assert(settings.companionBtn != settings.quickBtn);
    }
    assert(seen[PD_BTN_X] && seen[PD_BTN_Y] && seen[PD_BTN_L2] && seen[PD_BTN_R2] && seen[PD_BTN_L3]);

    host.hasButtonRows = false;
    assert(!offered(7, SETTING_COMPANION_BTN) && !offered(7, SETTING_QUICK_BTN) && !offered(7, SETTING_HUD_BTN));
    assert(offered(7, SETTING_QUICK_MENU));
    host.hasButtonRows = true;
    assert(offered(7, SETTING_COMPANION_BTN));

    host.fewButtons = true;
    settings.companionBtn = PD_BTN_Y;
    settings.quickBtn = PD_BTN_L3;
    settings.hudBtn = PD_BTN_NONE;
    draw();
    tap(menu);
    assert(settings.companionBtn == PD_BTN_X && settings.quickBtn == PD_BTN_L3);
    static const int ROWS[] = { SETTING_QUICK_BTN, SETTING_HUD_BTN, SETTING_COMPANION_BTN };
    for (int i = 0; i < 60; i++) {
        const int was = settings.companionBtn, row = ROWS[(i * 7 + i / 4) % 3];
        tap(HIT_SETTING + row);
        assert(settings.companionBtn == PD_BTN_X || settings.companionBtn == PD_BTN_Y);
        assert((settings.companionBtn != was) == (row == SETTING_COMPANION_BTN));
        assert(settings.quickBtn != settings.companionBtn && settings.hudBtn != settings.companionBtn);
        assert(settings.quickBtn != settings.hudBtn);
        assert(settings.quickBtn != PD_BTN_L2 && settings.quickBtn != PD_BTN_R2);
    }
    settings.companionBtn = PD_BTN_L2;
    settings.quickBtn = PD_BTN_X;
    settings.hudBtn = PD_BTN_R2;
    assert(pd_settings_fit_buttons(&settings) && !pd_settings_fit_buttons(&settings));
    assert(settings.companionBtn == PD_BTN_X && settings.quickBtn == PD_BTN_L3 && settings.hudBtn == PD_BTN_NONE);
}

static void step(int dx) {
    ui.action = PD_ACTION_NONE;
    const int row = ui.settingsNavId, page = ui.settingsPage;
    assert(pd_ui_settings_adjust(&ui, dx));
    draw();
    assert(ui.overlay == PD_OVERLAY_NONE && ui.settingsPage == page && ui.settingsNavId == row);
}

static void select_row(int page, int id) {
    assert(offered(page, id));
    ui.settingsNavId = HIT_SETTING + id;
    draw();
}

static void test_adjust(int w, int h) {
    start(w, h);
    assert(!pd_ui_settings_adjust(&ui, 1));

    select_row(0, SETTING_FLY_ON);
    settings.flightVehicle = 0;
    for (int i = 1; i < 4; i++) {
        step(1);
        assert(settings.flightVehicle == i && ui.action == PD_ACTION_SETTINGS_CHANGED);
    }
    step(1);
    assert(settings.flightVehicle == 0 && ui.action == PD_ACTION_SETTINGS_CHANGED);
    step(-1);
    assert(settings.flightVehicle == 3 && ui.action == PD_ACTION_SETTINGS_CHANGED);
    step(-1);
    assert(settings.flightVehicle == 2);

    select_row(3, SETTING_ZOOM);
    settings.zoom = 0;
    step(1);
    step(1);
    step(-1);
    assert(settings.zoom == 1);

    select_row(4, SETTING_HUD);
    const bool hud = settings.hud;
    step(1);
    assert(settings.hud != hud && ui.action == PD_ACTION_SETTINGS_CHANGED);
    step(-1);
    assert(settings.hud == hud);

    host.fewButtons = true;
    select_row(7, SETTING_COMPANION_BTN);
    step(1);
    assert(settings.companionBtn == PD_BTN_Y);
    step(-1);
    assert(settings.companionBtn == PD_BTN_X);
    host.fewButtons = false;
    draw();
    step(-1);
    step(-1);
    assert(settings.companionBtn == PD_BTN_R2);

    for (int page = 0; page < 9; page++) {
        ui.settingsPage = page + 1;
        ui.settingsNavId = -1;
        draw();
        for (int i = 0; ui.settingsPage == page + 1 && i < ui.settingsNavCount; i++) {
            const int id = ui.settingsNav[i].id;
            if (id == HIT_SETTING + SETTING_TAB_BAR || id == HIT_SETTING + SETTING_RESET) {
                const struct pd_settings before = settings;
                ui.settingsNavId = id;
                draw();
                step(1);
                assert(!memcmp(&before, &settings, sizeof before) && ui.action == PD_ACTION_NONE);
                continue;
            }
            const struct pd_settings before = settings;
            ui.settingsNavId = id;
            draw();
            step(1);
            if (!memcmp(&before, &settings, sizeof before)) step(-1);
            if (!memcmp(&before, &settings, sizeof before)) printf("row %d on page %d keeps A only\n", id - HIT_SETTING, page);
            for (int k = 0; k < 40; k++) {
                step(1);
                assert(ui.settingsPage == page + 1 && ui.overlay == PD_OVERLAY_NONE);
            }
            settings = before;
            draw();
        }
    }
}

static void test_bar_cursor(void) {
    start(480, 320);
    ui.settingsPage = 0;
    ui.barFocus = true;
    draw();
    const struct pd_hit* gear = hit(HIT_TAB + PD_TAB_SETTINGS);
    assert(gear && pixels[gear->y * canvas.w + gear->x + 3] == 0xFF7331);
    const uint32_t back = pixels[1 * canvas.w + 1];
    for (int y = 0; y < 3; y++) assert(pixels[y * canvas.w + 1] == back);
    assert(pixels[(canvas.h - 1) * canvas.w + 1] == back);
    tap(HIT_SETTINGS_GROUP + 3);
    assert(!ui.barFocus && ui.settingsPage == 4);
    ui.barFocus = true;
    draw();
    tap(HIT_TAB + PD_TAB_SETTINGS);
    assert(ui.barFocus);
}

int main(void) {
    pd_style_enable(true);
    for (int small = 0; small < 2; small++) {
        pd_font_size_set(small);
        test_text();
        test_tiles(341, 256, 48, 32, 28);
        test_tiles(480, 320, 60, 40, 40);
        test_every_page(341, 256);
        test_every_page(480, 320);
        test_every_page(240, 160);
        test_moved_rows();
        test_drag();
        test_odd_and_emptied();
        test_fixed_rows_hidden();
        test_buttons(341, 256);
        test_buttons(480, 320);
        test_adjust(341, 256);
        test_adjust(480, 320);
        test_bar_cursor();
        test_overlays(341, 256);
        test_overlays(480, 320);
        test_languages();
        test_dark(341, 256);
    }
    pd_settings_defaults(&settings);
    assert(settings.myThemeInGame);
    const char* path = "build/sakura-settings.ini";
    settings.myThemeInGame = false;
    assert(pd_settings_save(&settings, path));
    pd_settings_defaults(&settings);
    pd_settings_load(&settings, path);
    assert(!settings.myThemeInGame);
    remove(path);
    puts("sakura settings ok");
    return 0;
}
