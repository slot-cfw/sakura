#include "../core/pd_dex.h"
#include "../core/pd_settings.h"
#include "../core/pd_spoilers.h"
#include "../core/pd_tables.h"
#include "../core/pd_ui_internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t pixels[512 * 384];
static uint8_t rom[33554432];
static struct pd_settings settings;
static struct pd_ui ui;
static struct pd_canvas canvas;
static struct pd_game game;
static struct pd_snapshot snap;
static struct pd_host_info host;
static const char* tag = "light";

static void shot(const char* name) {
    if (!getenv("PD_SHOT_DIR")) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%dx%d-%s-%s.ppm", getenv("PD_SHOT_DIR"), canvas.w, canvas.h, tag, name);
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
    for (int i = 0; i < ui.hitCount; i++) {
        const struct pd_hit* h = &ui.hits[i];
        assert(h->w > 0 && h->h > 0 && h->x >= 0 && h->y >= 0 && h->x + h->w <= canvas.w && h->y + h->h <= canvas.h);
    }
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

static bool bag(int dx, int dy, bool a, bool select) {
    const bool kept = pd_ui_bag_grid_control(&ui, dx, dy, a, select);
    draw();
    return kept;
}

static bool dex(int dx, int dy, bool a, bool select) {
    const bool kept = pd_ui_dex_split_control(&ui, dx, dy, a, select);
    draw();
    return kept;
}

static int item(const char* name) {
    for (int i = 1; i < 400; i++)
        if (!strcmp(pd_item_name(&game, i), name)) return i;
    assert(!"item");
    return 0;
}

static void give(int pocket, const char* name, int quantity) {
    struct pd_pocket_items* p = &snap.bag[pocket];
    p->items[p->count].id = item(name);
    p->items[p->count++].quantity = quantity;
}

static int national(const char* name) {
    char buf[40];
    for (int i = 1; i <= 386; i++)
        if (!strcmp(pd_species_name(&game, pd_dex_species(&game, i), buf, sizeof buf), name)) return i;
    assert(!"mon");
    return 0;
}

static void see(const char* name, bool caught) {
    const int n = national(name) - 1;
    snap.dexSeen[n / 8] |= 1 << n % 8;
    if (caught) snap.dexCaught[n / 8] |= 1 << n % 8;
}

static void start(int w, int h, enum pd_tab tab, bool dark) {
    tag = dark ? "dark" : "light";
    memset(&host, 0, sizeof host);
    host.batteryPct = -1;
    host.hasCoreRows = true;
    pd_settings_defaults(&settings);
    settings.darkMode = dark;
    pd_ui_init(&ui, &settings);
    ui.shoulderTabs = ui.handheldDex = ui.handheldParty = true;
    ui.tab = tab;
    memset(&snap, 0, sizeof snap);
    snap.valid = snap.bagOk = snap.dexOk = true;
    snap.dexCount = 386;
    static const char* const ITEMS[] = { "POTION", "ORANGE MAIL", "ESCAPE ROPE", "ETHER", "X SPECIAL", "REPEL", "PARLYZ HEAL", "SILK SCARF", "SUPER POTION", "ANTIDOTE", "NUGGET" };
    for (int i = 0; i < 11; i++) give(PD_POCKET_ITEMS, ITEMS[i], i * 9 + 1);
    give(PD_POCKET_BALLS, "POKé BALL", 6);
    give(PD_POCKET_BALLS, "PREMIER BALL", 1);
    give(PD_POCKET_BERRIES, "ORAN BERRY", 12);
    give(PD_POCKET_TMHM, "TM01", 1);
    give(PD_POCKET_KEY, "MACH BIKE", 1);
    static const char* const SEEN[] = { "TREECKO", "GROVYLE", "POOCHYENA", "ZIGZAGOON", "WURMPLE", "SILCOON", "BEAUTIFLY", "LOTAD", "TAILLOW", "WINGULL", "MARILL" };
    for (int i = 0; i < 11; i++) see(SEEN[i], i % 5 == 1);
    pd_canvas_init(&canvas, w, h, pixels);
    draw();
}

static void test_bag(int w, int h, bool dark) {
    start(w, h, PD_TAB_BAG, dark);
    assert(ui.bagGrid && ui.bagRowCount == 11 && ui.bagTabCount == 6 && ui.bagPocket == 1 && !hit(HIT_BAG_TAB));
    assert(hit(HIT_BAG_ROW)->h >= (h >= 300 ? 44 : 36) && hit(HIT_BAG_TAB + 1)->h >= (h >= 300 ? 38 : 30));
    shot("bag");
    assert(!hit(HIT_BAG_USE) && !hit(HIT_BAG_GIVE));
    assert(ui.bagItemShown == item("POTION"));
    assert(bag(1, 0, false, false) && ui.bagCursor == 1 && bag(1, 0, false, false) && ui.bagCursor == 1);
    assert(bag(0, 1, false, false) && ui.bagCursor == 3 && bag(-1, 0, false, false) && ui.bagCursor == 2);
    while (bag(0, 1, false, false)) {
        const struct pd_hit* row = hit(HIT_BAG_ROW + ui.bagCursor);
        assert(row && row->h >= (h >= 300 ? 44 : 36));
    }
    assert(ui.bagCursor == 10);
    ui.barFocus = true;
    draw();
    shot("bag-bar");
    ui.barFocus = false;
    while (ui.bagCursor > 1) assert(bag(0, -1, false, false));
    assert(bag(0, -1, false, false) && ui.pageStrip == 2 && bag(-1, 0, false, false) && ui.pageStrip == 2);
    assert(bag(1, 0, false, false) && ui.bagPocket == 2 && ui.bagRowCount == 2 && ui.bagCursor == 0);
    shot("bag-strip");
    tap(HIT_BAG_ROW);
    assert(!ui.pageStrip);
    assert(bag(0, -1, false, false) && ui.pageStrip == 3);
    assert(bag(0, 1, false, false) && !ui.pageStrip && ui.bagItemShown == item("POKé BALL"));
    assert(bag(0, 0, false, true) && ui.bagSort == 1);
    tap(HIT_BAG_TAB + 1);
    assert(ui.bagPocket == 1 && ui.bagItemShown == item("ANTIDOTE"));
    tap(HIT_BAG_ROW + 3);
    assert(ui.bagCursor == 3 && ui.bagSelected < 0);
    tap(HIT_BAG_SORT);
    assert(ui.bagSort == 2 && ui.bagCursor == 0 && ui.bagItemShown == item("NUGGET"));
    assert(!pd_ui_back(&ui));
    const struct pd_hit* list = hit(HIT_BAG_LIST);
    const int mid = list->y + list->h / 2;
    pd_ui_touch(&ui, 60, mid, true);
    pd_ui_touch(&ui, 60, mid - 30, true);
    pd_ui_touch(&ui, 60, mid - 60, true);
    pd_ui_touch(&ui, 60, mid - 60, false);
    draw();
    assert(ui.bagScroll > 0 && ui.bagCursor == 0);
    assert(bag(1, 0, false, false) && ui.bagScroll == 0);
    tap(HIT_BAG_TAB + 5);
    assert(ui.bagItemShown == item("MACH BIKE"));
    snap.bag[PD_POCKET_KEY].count = 0;
    draw();
    assert(ui.bagPocket == 1 && ui.bagRowCount == 11);
    memset(snap.bag, 0, sizeof snap.bag);
    draw();
    assert(ui.bagRowCount == 0 && !bag(0, 1, false, false));
    shot("bag-empty");
}

static void test_dex(int w, int h, bool dark) {
    pd_spoil.choice = PD_SPOIL_SHOW;
    start(w, h, PD_TAB_DEX, dark);
    assert(ui.dexSplit && ui.dexCursor == national("TREECKO"));
    assert(hit(HIT_DEX_ROW + national("GROVYLE"))->h >= (h >= 300 ? 44 : 36));
    assert(dex(0, 1, false, false) && ui.dexCursor == national("GROVYLE"));
    assert(dex(0, 1, false, false) && dex(0, 1, false, false) && ui.dexCursor == national("ZIGZAGOON"));
    shot("dex");
    assert(!hit(HIT_DEX_ROW + national("TORCHIC")));
    assert(dex(1, 0, false, false) && ui.dexCursor == national("GROVYLE"));
    shot("dex-caught");
    assert(dex(1, 0, false, false) && ui.dexCursor == national("SCEPTILE"));
    shot("dex-missing");
    assert(dex(0, 0, true, false) && ui.dexOpen == national("SCEPTILE"));
    assert(pd_ui_back(&ui));
    draw();
    assert(ui.dexCursor == national("SCEPTILE") && !ui.dexOpen);
    assert(dex(1, 0, false, false) && dex(1, 0, false, false) && ui.pageStrip == 5 && ui.dexCursor == national("SCEPTILE"));
    assert(dex(-1, 0, false, false) && dex(0, 1, false, false) && !ui.pageStrip && ui.dexCursor == national("SCEPTILE"));
    assert(dex(0, 0, false, true));
    shot("dex-national");
    assert(ui.dexCursor == national("SCEPTILE") && hit(HIT_DEX_ROW + ui.dexCursor) && hit(HIT_DEX_ROW + ui.dexCursor)->w < 300 && ui.dexScroll > 0);
    assert(dex(0, 0, false, true));
    while (dex(0, 1, false, false)) assert(hit(HIT_DEX_ROW + ui.dexCursor));
    while (!ui.pageStrip) assert(dex(0, -1, false, false));
    assert(dex(1, 0, false, false) && ui.pageStrip == 5);
    shot("dex-strip");
    assert(dex(0, 0, true, false));
    assert(dex(0, 0, true, false) && dex(-1, 0, false, false) && dex(-1, 0, false, false));
    assert(dex(-1, 0, false, false) && dex(-1, 0, false, false) && ui.pageStrip == 1 && dex(0, 1, false, false));
    tap(HIT_DEX_ROW + national("GROVYLE"));
    assert(ui.dexOpen == national("GROVYLE"));
    shot("entry");
    for (int i = 1, lines = 0; i <= 386; i++) {
        static struct pd_dex_entry e;
        if (!pd_dex_entry(&game, i, &e)) continue;
        struct pd_canvas none = canvas;
        pd_clip(&none, 0, 0, 0, 0);
        lines = pd_text_wrap(&none, 0, 0, w >= 480 ? 293 : 202, 16, 9, e.description, 0, 0);
        assert(lines <= 6);
        if (lines == 6 && i < 60) {
            ui.dexOpen = i;
            draw();
            shot("entry-long");
        }
    }
    ui.dexOpen = national("GROVYLE");
    draw();
    assert(dex(0, 1, false, false) && ui.dexOpen == national("POOCHYENA"));
    assert(dex(0, -1, false, false) && ui.dexOpen == national("GROVYLE"));
    assert(dex(1, 0, false, false) && ui.dexPage == PD_DEX_MOVES);
    shot("entry-moves");
    assert(ui.dexDetailRow == 0 && dex(0, 0, true, false) && ui.dexDetailRow == ui.dexLevelCount);
    shot("entry-machines");
    while (dex(0, 1, false, false)) assert(hit(HIT_DEX_DETAIL + ui.dexDetailRow));
    assert(ui.dexDetailRow == ui.dexLevelCount + ui.dexMachineCount - 1);
    assert(dex(1, 0, false, false) && ui.dexPage == PD_DEX_EVOLVE && ui.dexPageScroll == 0 && ui.dexDetailRow == 0);
    shot("entry-evolve");
    assert(dex(0, 1, false, false) && dex(0, 0, true, false) && ui.dexOpen == national("SCEPTILE"));
    assert(ui.dexPage == PD_DEX_INFO);
    assert(pd_ui_back(&ui));
    draw();
    assert(!ui.dexOpen && hit(HIT_DEX_ROW + ui.dexCursor));
    tap(HIT_DEX_ROW + national("POOCHYENA"));
    tap(HIT_DEX_PAGE + PD_DEX_AREA);
    assert(ui.dexPage == PD_DEX_AREA && ui.dexSpotCount > 0);
    shot("entry-area");
    pd_spoil.choice = PD_SPOIL_HIDE;
    tap(HIT_BACK);
    tap(HIT_DEX_FILTER + 3);
    shot("dex-hidden");
    assert(dex(0, 0, true, false) && hit(HIT_SPOIL_REVEAL));
    shot("entry-hidden");
    assert(dex(0, 0, true, false) && !hit(HIT_SPOIL_REVEAL));
    assert(pd_ui_back(&ui));
    memset(snap.dexSeen, 0, sizeof snap.dexSeen);
    memset(snap.dexCaught, 0, sizeof snap.dexCaught);
    draw();
    tap(HIT_DEX_FILTER + 1);
    assert(!dex(0, 1, false, false));
    pd_spoil.choice = PD_SPOIL_SHOW;
}

static bool top(int dir) {
    const bool moved = pd_ui_top_tab(&ui, dir);
    draw();
    return moved;
}

static void test_top_tabs(void) {
    start(480, 320, PD_TAB_BAG, false);
    assert(top(1) && ui.bagPocket == 2 && top(-1) && ui.bagPocket == 1 && !ui.pageStrip);
    ui.barFocus = true;
    assert(top(-1) && ui.pageStrip == 7 && !ui.barFocus && ui.bagPocket == 1);
    const struct pd_hit* sort = hit(HIT_BAG_SORT);
    assert(pixels[sort->y * canvas.w + sort->x + sort->w / 2] == 0xFF7331);
    shot("bag-sort");
    assert(bag(0, 0, true, false) && ui.bagSort == 1 && ui.pageStrip == 7);
    assert(top(-1) && ui.bagPocket == 5 && !ui.pageStrip && top(1) && top(1) && ui.bagPocket == 1 && !ui.pageStrip);
    ui.tab = PD_TAB_DEX;
    draw();
    const int first = ui.dexFilter;
    assert(top(1) && ui.dexFilter != first && top(1) && top(1) && top(1) && ui.pageStrip == 5);
    const struct pd_hit* region = hit(HIT_DEX_TOGGLE);
    assert(pixels[region->y * canvas.w + region->x + region->w / 2] == 0xFF7331);
    shot("dex-region");
    const int which = ui.dexNational;
    assert(dex(0, 0, true, false) && ui.dexNational != which && dex(0, 0, true, false));
    assert(top(1) && ui.dexFilter == first && !ui.pageStrip && top(-1) && ui.pageStrip == 5 && top(1));
    tap(HIT_DEX_ROW + national("GROVYLE"));
    assert(top(1) && ui.dexPage == PD_DEX_MOVES && top(-1) && top(-1) && ui.dexPage == PD_DEX_AREA && top(1) && ui.dexPage == PD_DEX_INFO);
    ui.tab = PD_TAB_SETTINGS;
    draw();
    assert(!top(1));
    ui.settingsPage = 4;
    draw();
    assert(top(1) && ui.settingsPage && ui.settingsPage != 4);
    for (int i = 0; i < 9; i++) assert(top(1) && ui.settingsPage);
    ui.overlay = PD_OVERLAY_MORE;
    draw();
    assert(!top(1));
    ui.overlay = PD_OVERLAY_NONE;
    settings.guideNotice = ~0;
    ui.tab = PD_TAB_GUIDE;
    draw();
    const int page = ui.guidePage;
    assert(ui.guidePageCount > 1 && top(1) && ui.guidePage != page && top(-1) && ui.guidePage == page);
    ui.tab = PD_TAB_PARTY;
    draw();
    assert(!top(1));
}

static void test_languages(int w, int h) {
    for (int lang = 0; lang < PD_LANGS; lang++) {
        start(w, h, PD_TAB_BAG, false);
        settings.language = lang;
        draw();
        char name[32];
        snprintf(name, sizeof name, "lang%d-bag", lang);
        shot(name);
        ui.tab = PD_TAB_DEX;
        draw();
        snprintf(name, sizeof name, "lang%d-dex", lang);
        shot(name);
        tap(HIT_DEX_ROW + national("GROVYLE"));
        snprintf(name, sizeof name, "lang%d-entry", lang);
        shot(name);
    }
}

static void test_upstream_kept(void) {
    start(480, 320, PD_TAB_BAG, false);
    host.fullSettings = true;
    draw();
    assert(!ui.bagGrid);
    ui.tab = PD_TAB_DEX;
    draw();
    assert(!ui.dexSplit);
    host.fullSettings = false;
    canvas.h = canvas.cy1 = 200;
    draw();
    assert(!ui.dexSplit);
}

int main(int argc, char** argv) {
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) {
        puts("SKIPPED: give an Emerald ROM (EMERALD=...)");
        return 0;
    }
    const size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    game.rom = rom;
    pd_game_detect(&game, rom, n);
    game.rom = rom;
    game.romSize = n;
    pd_game_identify(&game);
    assert(game.cfg);
    pd_style_enable(true);
    for (int small = 1; small >= 0; small--) {
        pd_font_size_set(small);
        for (int dark = 1; dark >= 0; dark--) {
            test_bag(341, 256, dark);
            test_bag(480, 320, dark);
            test_dex(341, 256, dark);
            test_dex(480, 320, dark);
        }
    }
    test_languages(341, 256);
    test_languages(480, 320);
    test_top_tabs();
    test_upstream_kept();
    puts("sakura screens ok");
    return 0;
}
