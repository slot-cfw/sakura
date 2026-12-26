#include "../core/pd_area_map.h"
#include "../core/pd_battle_numbers.h"
#include "../core/pd_game.h"
#include "../core/pd_binput.h"
#include "../core/pd_boxes.h"
#include "../core/pd_dex.h"
#include "../core/pd_guide.h"
#include "../core/pd_settings.h"
#include "../core/pd_spoilers.h"
#include "../core/pd_tables.h"
#include "../core/pd_ui_internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t pixels[512 * 384];
static uint8_t rom[33554432];
static struct pd_settings settings;
static struct pd_ui ui;
static struct pd_canvas canvas;
static struct pd_game game;
static struct pd_snapshot snap;
static struct pd_host_info host;
static struct pd_boxes boxes;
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

static bool pick(int dx, int dy, bool a) {
    const bool kept = pd_ui_item_control(&ui, dx, dy, a);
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

static int species(const char* name) { return pd_dex_species(&game, national(name)); }

static int move(const char* name) {
    char buf[40];
    for (int i = 1; i < 355; i++)
        if (!strcasecmp(pd_move_name(&game, i, buf, sizeof buf), name)) return i;
    assert(!"move");
    return 0;
}

static struct pd_mon mon(const char* name, const char* nickname, int level, int hp, int maxHp) {
    static const char* const MOVES[] = { "TACKLE", "FRENZY PLANT", "WATER GUN", "HYPER BEAM" };
    struct pd_mon m;
    memset(&m, 0, sizeof m);
    m.species = species(name);
    snprintf(m.nickname, sizeof m.nickname, "%s", nickname);
    m.level = level;
    m.hp = hp;
    m.maxHp = maxHp;
    m.gender = level % 2 ? PD_GENDER_MALE : PD_GENDER_FEMALE;
    m.hasExperience = true;
    m.experience = (uint32_t) (level * level * level + level * level);
    for (int i = 0; i < 4; i++) {
        m.moves[i] = move(MOVES[i]);
        m.pp[i] = 35 - i * 8;
    }
    m.stats.valid = m.stats.hasIvs = m.stats.hasEvs = m.stats.hasNature = m.stats.hasHiddenPower = true;
    m.stats.nature = 3;
    m.stats.hiddenPowerPower = 64;
    m.stats.hiddenPowerType = 10;
    for (int i = 0; i < 6; i++) {
        m.stats.values[i] = i ? 40 + i * 17 : maxHp;
        m.stats.ivs[i] = 31 - i * 3;
        m.stats.evs[i] = i * 50;
    }
    return m;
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
    snap.party[0] = mon("SWAMPERT", "MUDKIP", 45, 142, 158);
    snap.party[1] = mon("GARDEVOIR", "GARDEVOIR", 100, 30, 288);
    snap.party[1].shiny = true;
    snap.party[1].status = 8;
    snap.party[2] = mon("WAILORD", "WWWWWWWWWW", 100, 714, 714);
    snap.party[2].heldItem = item("ORAN BERRY");
    snap.party[3] = mon("SKITTY", "SKITTY", 7, 0, 23);
    snap.party[4] = mon("TROPIUS", "TROPIUS", 28, 40, 91);
    snap.party[5] = mon("TREECKO", "EGG", 5, 20, 20);
    snap.party[5].egg = true;
    snap.party[5].species = PD_SPECIES_EGG;
    snap.partyCount = 6;
    memset(&boxes, 0, sizeof boxes);
    boxes.ok = true;
    boxes.boxCount = 14;
    for (int i = 0; i < 14; i++) snprintf(boxes.names[i], sizeof boxes.names[i], i == 4 ? "ROCKS5" : i == 5 ? "BOX9" : i == 6 ? "Box7" : "BOX%d", i + 1);
    static const char* const BOXED[] = { "POOCHYENA", "WAILORD", "DIGLETT", "RAYQUAZA", "WURMPLE", "MAGNEMITE", "LUDICOLO", "CATERPIE", "STEELIX", "MARILL" };
    for (int i = 0; i < 10; i++) {
        const int at = i < 7 ? i : i * 3;
        boxes.has[at] = true;
        boxes.mons[at] = mon(BOXED[i], BOXED[i], 12 + i * 5, 50, 50);
        boxes.count[0]++;
    }
    boxes.mons[3].shiny = true;
    ui.boxes = &boxes;
    ui.boxSummary = ui.boxSlot = -1;
    ui.boxMoves = true;
    snap.mapGroup = 0;
    snap.mapNum = 1;
    snap.mapsec = 8;
    snap.x = snap.y = 10;
    snap.posOk = true;
    pd_canvas_init(&canvas, w, h, pixels);
    draw();
}

static void test_bag(int w, int h, bool dark) {
    start(w, h, PD_TAB_BAG, dark);
    assert(ui.bagGrid && ui.bagRowCount == 11 && ui.bagTabCount == 6 && ui.bagPocket == 1 && !hit(HIT_BAG_TAB));
    assert(hit(HIT_BAG_ROW)->h >= (h >= 300 ? 40 : 32) && hit(HIT_BAG_TAB + 1)->h >= (h >= 300 ? 38 : 30));
    shot("bag");
    assert(!hit(HIT_BAG_USE) && !hit(HIT_BAG_GIVE));
    assert(ui.bagItemShown == item("POTION"));
    assert(bag(1, 0, false, false) && ui.bagCursor == 1 && bag(1, 0, false, false) && ui.bagCursor == 1);
    assert(bag(0, 1, false, false) && ui.bagCursor == 3 && bag(-1, 0, false, false) && ui.bagCursor == 2);
    while (bag(0, 1, false, false)) {
        const struct pd_hit* row = hit(HIT_BAG_ROW + ui.bagCursor);
        assert(row && row->h >= (h >= 300 ? 40 : 32));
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
    assert(hit(HIT_DEX_ROW + national("GROVYLE"))->h >= (h >= 300 ? 40 : 32));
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

static bool page(int dx, int dy, bool a) {
    const bool kept = pd_ui_mon_control(&ui, dx, dy, a);
    draw();
    return kept;
}

static bool place(int dx, int dy, bool a, bool select) {
    const bool kept = pd_ui_place_control(&ui, dx, dy, a, select);
    draw();
    return kept;
}

static bool box(int dx, int dy, bool a, bool select) {
    const bool kept = pd_ui_boxes_control(&ui, dx, dy, a, select);
    draw();
    return kept;
}

static void drag(int from, int to, const char* name) {
    const struct pd_hit a = *hit(from), b = *hit(to);
    const int x0 = a.x + a.w / 2, y0 = a.y + a.h / 2, x1 = b.x + b.w / 2, y1 = b.y + b.h / 2;
    for (int i = 0; i <= 8; i++) {
        pd_ui_touch(&ui, x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8, true);
        draw();
    }
    if (name) {
        assert(ui.partyDragX == x1 - x0 && ui.partyDragY == y1 - y0 && hit(from)->x == a.x && hit(from)->y == a.y);
        shot(name);
    }
    pd_ui_touch(&ui, 0, 0, false);
    draw();
    if (name) shot("dropping");
    for (int i = 0; i < 6; i++) draw();
    assert(!ui.partySettle);
}

static void test_party(int w, int h, bool dark) {
    start(w, h, PD_TAB_PARTY, dark);
    host.canSwitchParty = true;
    draw();
    for (int i = 0; i < 6; i++) assert(hit(HIT_SLOT + i) && hit(HIT_SLOT + i)->h >= 60);
    shot("party");
    tap(HIT_SLOT);
    assert(ui.monPage && ui.summarySlot == 0 && hit(HIT_SUMMARY_MOVE)->h >= 28);
    shot("mon-moves");
    assert(page(0, 1, false) && ui.summaryMoveRow == 1 && page(0, 0, true) && ui.summaryMove == 1);
    shot("mon-move");
    assert(page(0, 1, false) && ui.summaryMove == 2);
    assert(pd_ui_back(&ui) && ui.summaryMove < 0 && ui.summarySlot == 0);
    draw();
    assert(page(1, 0, false) && ui.summaryStats);
    shot("mon-stats");
    assert(page(1, 0, false) && ui.summaryLearn);
    shot("mon-learn");
    while (page(0, 1, false)) {}
    assert(ui.summaryLearnRow > 5 && ui.monScroll > 0);
    shot("mon-learn-end");
    assert(page(1, 0, false) && ui.summaryInfo);
    shot("mon-info");
    assert(page(0, 1, false) && ui.summarySlot == 1 && ui.summaryInfo);
    assert(page(1, 0, false) && ui.pageStrip == 1);
    shot("mon-action");
    assert(page(1, 0, false) && ui.pageStrip == 1 && !hit(HIT_SUMMARY_SWITCH));
    tap(HIT_SUMMARY_PAGE + 1);
    assert(ui.summaryStats && !ui.pageStrip);
    assert(pd_ui_top_tab(&ui, 1) && ui.summarySlot == 2 && ui.summaryStats);
    draw();
    assert(pd_ui_top_tab(&ui, -1) && ui.summarySlot == 1 && ui.summaryStats);
    draw();
    tap(HIT_SUMMARY_MON + 2);
    assert(ui.summarySlot == 2);
    shot("mon-long");
    tap(HIT_SUMMARY_MON + 1);
    tap(HIT_SUMMARY_MON);
    tap(HIT_SUMMARY_MON + 5);
    assert(ui.summarySlot == 5);
    shot("mon-egg");
    assert(page(0, -1, false) && ui.summarySlot == 4);
    tap(HIT_SUMMARY_PC);
    assert(ui.boxPlacing && ui.overlay == PD_OVERLAY_NONE && ui.action == PD_ACTION_NONE && hit(HIT_BOX_SLOT));
    const int empty = ui.boxPlaceAt;
    assert(empty == 7);
    shot("place");
    assert(place(1, 0, false, false) && ui.boxPlaceAt == 8 && !ui.boxShown);
    while (ui.boxPlaceAt < 24) assert(place(0, 1, false, false));
    shot("place-slot");
    assert(!place(0, 1, false, false) && ui.boxPlaceAt == 26 && ui.boxPlacing);
    ui.barFocus = true;
    draw();
    shot("place-bar");
    ui.barFocus = false;
    assert(place(0, 0, true, false) && ui.action == PD_ACTION_BOX_DEPOSIT && ui.boxTargetSlot == 26);
    ui.action = PD_ACTION_NONE;
    while (ui.boxPlaceAt >= 6) assert(place(0, -1, false, false));
    assert(place(0, 0, true, false) && ui.action == PD_ACTION_BOX_SWAP && ui.boxSlot == ui.boxPlaceAt && ui.boxPartySlot == 4);
    ui.action = PD_ACTION_NONE;
    shot("place-swap");
    assert(place(0, -1, false, false) && ui.pageStrip == 2 && place(0, 1, false, false) && !ui.pageStrip);
    tap(HIT_BOX_SLOT + 20);
    assert(ui.boxPlaceAt == 20 && ui.action == PD_ACTION_NONE && ui.boxPlacing);
    assert(place(0, -1, false, false) && ui.boxPlaceAt == 14 && place(0, -1, false, false) && place(0, -1, false, false) && place(0, -1, false, false));
    assert(place(1, 0, false, false) && ui.pageStrip == 3 && place(0, 0, true, false) && ui.boxShown == 1 && place(0, 1, false, false));
    boxes.shown = 1;
    memset(boxes.has, 1, sizeof boxes.has);
    boxes.count[1] = PD_BOX_SLOTS;
    for (int i = 0; i < PD_BOX_SLOTS; i++) boxes.mons[i] = mon("MARILL", "MARILL", 9, 9, 9);
    draw();
    assert(hit(HIT_SUMMARY_PC) && place(0, 0, true, false) && ui.action == PD_ACTION_BOX_SWAP);
    ui.action = PD_ACTION_NONE;
    shot("place-full");
    assert(pd_ui_back(&ui) && ui.summarySlot == 4);
    draw();
    assert(ui.monPage && !ui.boxPlacing);
    tap(HIT_SUMMARY_PC);
    assert(ui.boxPlacing && ui.boxShown == 2);
    boxes.shown = 2;
    memset(boxes.has, 0, sizeof boxes.has);
    draw();
    assert(place(0, 0, false, true) && ui.overlay == PD_OVERLAY_PICK_BOX && hit(HIT_BOX_PICK)->h >= 28 && ui.startId == HIT_BOX_PICK + 2);
    shot("box-pick");
    tap(HIT_NO);
    assert(ui.overlay == PD_OVERLAY_NONE && ui.boxPlacing && ui.boxShown == 2);
    ui.boxShown = 13;
    assert(place(0, 0, false, true) && hit(HIT_BOX_PICK + 13) && !hit(HIT_BOX_PICK) && ui.placesScroll > 0);
    assert(hit(HIT_BOX_PICK + 13)->w > w * 9 / 10 && hit(HIT_BOX_PICK + 13)->h >= 28);
    shot("box-pick-end");
    const struct pd_hit* row = hit(HIT_BOX_PICK + 12);
    const int rowY = row->y + row->h / 2, was = ui.placesScroll;
    pd_ui_touch(&ui, 60, rowY - 60, true);
    pd_ui_touch(&ui, 60, rowY - 30, true);
    pd_ui_touch(&ui, 60, rowY, true);
    pd_ui_touch(&ui, 60, rowY, false);
    draw();
    assert(ui.placesScroll < was && ui.overlay == PD_OVERLAY_PICK_BOX && ui.boxShown == 13);
    ui.focusId = HIT_BOX_PICK + 7;
    draw();
    tap(HIT_BOX_PICK + 7);
    ui.focusId = -1;
    assert(ui.boxPlacing && ui.boxShown == 7);
    boxes.shown = 7;
    draw();
    assert(pd_ui_top_tab(&ui, -1) && ui.boxShown == 6 && pd_ui_top_tab(&ui, 1));
    draw();
    assert(place(0, 0, true, false) && ui.action == PD_ACTION_BOX_DEPOSIT && ui.boxTarget == 7 && ui.boxTargetSlot == 0 && ui.boxPartySlot == 4 && ui.boxPlacing);
    snprintf(ui.boxMessage, sizeof ui.boxMessage, "Not now.");
    draw();
    assert(ui.monPage && page(0, 0, true) && !*ui.boxMessage && ui.boxPlacing);
    ui.action = PD_ACTION_NONE;
    ui.summarySlot = -1;
    assert(place(0, 0, true, false) && ui.action == PD_ACTION_NONE && !ui.boxDepositing && hit(HIT_SLOT));
    assert(ui.summarySlot < 0);
    ui.focusId = HIT_SLOT + 1;
    ui.action = PD_ACTION_NONE;
    assert(ui.partyCards && pd_ui_party_hold(&ui, 1) && ui.partyHeld == 2);
    draw();
    shot("held");
    ui.focusId = HIT_SLOT + 4;
    draw();
    shot("held-moved");
    assert(pd_ui_back(&ui) && !ui.partyHeld && ui.action == PD_ACTION_NONE);
    draw();
    assert(pd_ui_party_hold(&ui, 1) && pd_ui_party_hold(&ui, 1) && !ui.partyHeld && !ui.partyMoving && ui.action == PD_ACTION_NONE && ui.summarySlot < 0);
    assert(pd_ui_party_hold(&ui, 1));
    draw();
    assert(pd_ui_party_hold(&ui, 4) && ui.action == PD_ACTION_PARTY_SWAP && ui.switchFrom == 1 && ui.switchTo == 4 && ui.partyMoving);
    ui.action = PD_ACTION_NONE;
    draw();
    tap(HIT_SLOT + 3);
    assert(ui.summarySlot < 0 && ui.action == PD_ACTION_NONE && pd_ui_party_hold(&ui, 2) && !ui.partyHeld);
    ui.partyMoving = false;
    draw();
    assert(pd_ui_party_hold(&ui, 0) && ui.partyHeld == 1);
    draw();
    tap(HIT_SLOT + 5);
    assert(ui.action == PD_ACTION_PARTY_SWAP && ui.switchFrom == 0 && ui.switchTo == 5);
    ui.partyMoving = false;
    ui.action = PD_ACTION_NONE;
    draw();
    assert(pd_ui_party_hold(&ui, 0));
    ui.tab = PD_TAB_BAG;
    draw();
    assert(!ui.partyHeld);
    ui.tab = PD_TAB_PARTY;
    snap.inBattle = true;
    draw();
    assert(!pd_ui_party_hold(&ui, 0) && !ui.partyHeld);
    snap.inBattle = false;
    ui.focusId = -1;
    draw();
    drag(HIT_SLOT + 1, HIT_SLOT + 4, "dragged");
    assert(ui.action == PD_ACTION_PARTY_SWAP && ui.switchFrom == 1 && ui.switchTo == 4 && ui.partyMoving && ui.summarySlot < 0);
    ui.action = PD_ACTION_NONE;
    drag(HIT_SLOT, HIT_SLOT + 1, NULL);
    assert(ui.action == PD_ACTION_NONE && ui.summarySlot < 0);
    ui.partyMoving = false;
    drag(HIT_SLOT + 2, HIT_TAB + PD_TAB_BAG, NULL);
    assert(ui.action == PD_ACTION_NONE && !ui.partyHeld && ui.tab == PD_TAB_PARTY && ui.summarySlot < 0);
    const struct pd_hit* card = hit(HIT_SLOT + 2);
    const int cx = card->x + 30, cy = card->y + 20;
    pd_ui_touch(&ui, cx, cy, true);
    pd_ui_touch(&ui, cx + 40, cy + 10, true);
    draw();
    assert(ui.partyHeld == 3);
    pd_ui_touch(&ui, cx + 40, cy + 10, false);
    draw();
    assert(ui.action == PD_ACTION_NONE && !ui.partyHeld && ui.summarySlot < 0);
    pd_ui_touch(&ui, cx, cy, true);
    pd_ui_touch(&ui, cx + 6, cy + 5, true);
    draw();
    assert(!ui.partyDragging);
    pd_ui_touch(&ui, cx + 6, cy + 5, false);
    draw();
    assert(ui.summarySlot == 2 && pd_ui_back(&ui));
    draw();
    for (int i = 0; i < 30; i++) {
        pd_ui_touch(&ui, cx, cy, true);
        draw();
    }
    assert(ui.partyDragging && ui.partyHeld == 3 && !ui.partyDragX && !ui.partyDragY);
    shot("lifted");
    const int far[][2] = {{0, 0}, {w - 1, 0}, {0, h - 1}, {w - 1, h - 1}};
    for (int i = 0; i < 4; i++) {
        pd_ui_touch(&ui, far[i][0], far[i][1], true);
        draw();
    }
    shot("off-edge");
    pd_ui_touch(&ui, 0, 0, false);
    draw();
    assert(ui.action == PD_ACTION_NONE && !ui.partyHeld && ui.summarySlot < 0 && ui.partySettle);
    for (int i = 0; i < 6; i++) draw();
    snap.inBattle = true;
    draw();
    drag(HIT_SLOT, HIT_SLOT + 1, NULL);
    assert(ui.action == PD_ACTION_NONE && ui.summarySlot < 0 && !ui.partyHeld);
    snap.inBattle = false;
    draw();
    snprintf(ui.boxMessage, sizeof ui.boxMessage, "It was stored.");
    draw();
    assert(hit(HIT_SCRIM) > hit(HIT_SLOT + 5) && hit(HIT_BOX_MESSAGE) > hit(HIT_SCRIM));
    pd_ui_touch(&ui, 40, 40, true);
    pd_ui_touch(&ui, 40, 40, false);
    draw();
    assert(ui.summarySlot < 0 && *ui.boxMessage);
    tap(HIT_BOX_MESSAGE);
    assert(!*ui.boxMessage && !hit(HIT_SCRIM));
    snap.partyCount = 2;
    draw();
    shot("party-two");
}

static void test_boxes(int w, int h, bool dark) {
    start(w, h, PD_TAB_BOXES, dark);
    assert(ui.boxGrid && ui.boxCursor == 0 && hit(HIT_BOX_PREV)->w >= 44);
    shot("boxes");
    assert(box(1, 0, false, false) && ui.boxCursor == 1 && box(1, 0, false, false));
    shot("boxes-small");
    assert(box(1, 0, false, false) && ui.boxCursor == 3);
    shot("boxes-shiny");
    assert(box(0, 0, true, false) && ui.boxSummary == 3 && ui.monPage);
    shot("box-mon");
    assert(pd_ui_top_tab(&ui, -1) && ui.boxSummary == 2);
    draw();
    assert(pd_ui_top_tab(&ui, 1) && ui.boxSummary == 3);
    draw();
    assert(pd_ui_top_tab(&ui, 1) && ui.boxSummary == 4);
    draw();
    assert(page(0, 0, true) && ui.summaryMove == 0);
    assert(pd_ui_back(&ui) && ui.boxSummary == 4 && ui.summaryMove < 0 && pd_ui_back(&ui));
    draw();
    assert(ui.boxGrid && ui.boxCursor == 4);
    assert(box(0, -1, false, false) && ui.pageStrip == 2 && box(1, 0, false, false) && box(0, 0, true, false) && ui.boxShown == 1);
    shot("boxes-strip");
    boxes.shown = 0;
    ui.boxShown = 0;
    draw();
    tap(HIT_BOX_SLOT + 1);
    assert(ui.boxCursor == 1 && ui.boxSummary < 0);
    ui.barFocus = true;
    draw();
    shot("boxes-bar");
    ui.barFocus = false;
    while (ui.boxCursor < 24) assert(box(0, 1, false, false));
    assert(!box(0, 1, false, false));
    assert(box(-1, 0, false, false) && ui.boxCursor == 24 && box(0, 1, false, false) && ui.pageStrip == 4);
    shot("boxes-withdraw");
    assert(box(0, 0, true, false) && ui.boxSwapPick);
    shot("boxes-swap");
    tap(HIT_SLOT + 1);
    assert(ui.action == PD_ACTION_BOX_SWAP && ui.boxPartySlot == 1);
    ui.action = PD_ACTION_NONE;
    snprintf(ui.boxMessage, sizeof ui.boxMessage, "The box moved on.");
    draw();
    assert(box(0, 0, true, false) && !*ui.boxMessage);
    snap.partyCount = 3;
    draw();
    tap(HIT_SUMMARY_PC);
    assert(ui.action == PD_ACTION_BOX_WITHDRAW && ui.boxSlot == ui.boxCursor);
}

static void test_map(int w, int h, bool dark) {
    start(w, h, PD_TAB_MAP, dark);
    ui.areaPickShow = 0;
    settings.mapOpensOn = 2;
    host.flyReady = host.flightReady = host.areaMapSupported = true;
    host.romCrc = 0x1F1C08FB;
    draw();
    assert(ui.mapSide && hit(HIT_MAP_AREA) && hit(HIT_MAP) && hit(HIT_MAP_PLACES) && hit(HIT_MAP_ME) && hit(HIT_MAP_FLY) && hit(HIT_MAP_TAKE_OFF));
    shot("map");
    int x, y, tw, th;
    assert(pd_ui_map_tile(5, 5, &x, &y, &tw, &th));
    ui.touchX0 = x + tw / 2;
    ui.touchY0 = y + th / 2;
    ui_map_act(&ui, HIT_MAP);
    assert(ui.mapSelTx == 5 && ui.mapSelTy == 5);
    draw();
    shot("map-picked");
    int picked = 0, own = 0;
    for (int ty = 2; ty < 17; ty++)
        for (int tx = 1; tx < 29; tx++) {
            assert(pd_ui_map_tile(tx, ty, &x, &y, &tw, &th));
            ui.touchX0 = x + tw / 2;
            ui.touchY0 = y + th / 2;
            ui_map_act(&ui, HIT_MAP);
            draw();
            assert(!pd_ui_map_area_shown() && hit(HIT_MAP_AREA));
            const int sel = ui.mapSel;
            tap(HIT_MAP_AREA);
            draw();
            assert(pd_ui_map_area_shown());
            if (ui.areaPlace >= 0) picked++;
            else own++;
            tap(HIT_MAP_REGION);
            draw();
            assert(!pd_ui_map_area_shown() && ui.mapSel == sel && hit(HIT_MAP_AREA));
        }
    assert(picked && own);
    ui.areaPickShow = -1;
    tap(HIT_MAP_ME);
    assert(ui.mapSel < 0);
    settings.mapOpensOn = 1;
    draw();
    assert(pd_ui_map_area_shown() && hit(HIT_MAP_REGION));
    shot("area");
    tap(HIT_MAP_ZOOM);
    shot("area-zoom");
    assert(pd_ui_top_tab(&ui, 1));
    draw();
    assert(!pd_ui_map_area_shown());
    static struct pd_area cave;
    const struct pd_area_tables* tables = pd_area_tables_for(&game, host.romCrc);
    cave.count = 0;
    for (int i = 0; i < 120 && cave.count < 4; i++) {
        snap.mapGroup = 24;
        snap.mapNum = i;
        if (!pd_area_find(&game, tables, 24, i, &cave) || !pd_area_worth(&cave)) cave.count = 0;
    }
    assert(cave.count >= 4);
    ui.areaPickShow = -1;
    ui.areaPlace = -1;
    draw();
    const int here = pd_area_index(&cave, 24, snap.mapNum);
    assert(pd_ui_map_area_shown() && hit(HIT_MAP_FLOOR + here));
    shot("cave");
    tap(HIT_MAP_FLOOR + (here ? here - 1 : 1));
    shot("cave-floor");
    ui.overlay = PD_OVERLAY_PLACES;
    draw();
    shot("places");
}

static bool guide(int dx, int dy, bool a) {
    const bool kept = pd_ui_guide_wide_control(&ui, dx, dy, a, false);
    draw();
    return kept;
}

static void open_guide(int w, int h, bool dark) {
    start(w, h, PD_TAB_GUIDE, dark);
    snap.mapGroup = 0;
    snap.mapNum = 21;
    snap.mapsec = 21;
    snap.flagsOk = true;
    draw();
}

static void test_guide(int w, int h, bool dark) {
    open_guide(w, h, dark);
    assert(ui.overlay == PD_OVERLAY_GUIDE_NOTICE && ui.guideNoticeConfirm && hit(HIT_NOTICE_OK)->h >= 30);
    shot("guide-notice");
    ui.moreOpened = true;
    assert(pd_ui_back(&ui) && ui.overlay == PD_OVERLAY_MORE);
    ui.overlay = PD_OVERLAY_NONE;
    ui.tab = PD_TAB_GUIDE;
    draw();
    tap(HIT_NOTICE_OK);
    assert(ui.guideWide && ui.overlay == PD_OVERLAY_NONE && ui.guidePageCount == 5 && hit(HIT_GUIDE_ROW + ui.guideRowFocus)->h >= 30);
    const int first = ui.guideRowFocus;
    ui.wildPinOffered = true;
    draw();
    shot("guide-here");
    assert(hit(HIT_GUIDE_PIN + first)->w >= 40);
    tap(HIT_GUIDE_PIN + first);
    assert(ui.action == PD_ACTION_WILD_PIN && ui.guideRowFocus == first);
    ui.action = PD_ACTION_NONE;
    assert(guide(0, -1, false) && ui.pageStrip == 6 && guide(0, 0, true) && settings.wildUncaught && guide(0, 0, true) && !settings.wildUncaught);
    assert(pd_ui_guide_wide_control(&ui, 0, 0, false, true) && settings.wildUncaught && pd_ui_guide_wide_control(&ui, 0, 0, false, true));
    draw();
    assert(guide(0, -1, false) && ui.pageStrip == 1 && guide(0, 1, false) && ui.pageStrip == 6 && guide(0, 1, false) && !ui.pageStrip);
    int count = 0;
    while (guide(0, 1, false)) {
        const struct pd_hit* row = hit(HIT_GUIDE_ROW + ui.guideRowFocus);
        assert(row && ++count < 200);
    }
    assert(count > 5);
    for (int i = 0; i < count; i++) assert(guide(0, -1, false) && !ui.pageStrip);
    assert(ui.guideRowFocus == first);

    assert(pd_ui_top_tab(&ui, 1));
    draw();
    for (int i = 0; i < 6; i++) draw();
    assert(ui.guidePage == 1 && ui.guideSettled && !ui.guideBoss);
    const int boss = ui.guideRowFocus;
    shot("guide-boss");
    assert(guide(0, 0, true) && ui.guideShown[0] == 1 && guide(0, 0, true) && ui.guideShown[0] == 2);
    assert(guide(1, 0, false) && ui.guideRowFocus == boss + 1 && guide(0, 0, true) && ui.guideShown[1] == 1 && ui.guideShown[0] == 2);
    shot("guide-boss-shown");
    tap(HIT_GUIDE_ROW + boss);
    assert(!ui.guideShown[0] && ui.guideRowFocus == boss);
    const struct pd_hit list = *hit(HIT_GUIDE_LIST);
    const int x = list.x + 20, y = list.y + list.h - 30;
    for (int i = 0; i <= 8; i++) {
        pd_ui_touch(&ui, x, y - i * 8, true);
        draw();
    }
    shot("guide-boss-swipe");
    pd_ui_touch(&ui, x, y - 64, false);
    for (int i = 0; i < 12; i++) draw();
    assert(ui.guideBoss == 1 && ui.guideSettled && !ui.guideShown[0]);
    pd_ui_touch(&ui, x, y, true);
    pd_ui_touch(&ui, x, y - 12, true);
    draw();
    pd_ui_touch(&ui, x, y - 12, false);
    for (int i = 0; i < 12; i++) draw();
    assert(ui.guideBoss == 1 && ui.guideSettled);
    const struct pd_guide* gd = pd_guide_for(&game);
    for (int i = 0; i < gd->bossCount && i < 7; i++) snap.flags[gd->bosses[i].doneFlag >> 3] |= 1 << (gd->bosses[i].doneFlag & 7);
    pd_ui_guide_reset(&ui);
    draw();
    assert(gd->bossCount > 9 && !pd_boss_done(&gd->bosses[7], &snap) && pd_boss_done(&gd->bosses[6], &snap));
    int bosses = 1, most = 0;
    for (;;) {
        const int was = ui.guideBoss;
        int cards = 0;
        for (int i = 0; i < 6; i++) cards += hit(HIT_GUIDE_ROW + ui.guideRowFocus + i) != NULL;
        if (cards > most) {
            most = cards;
            assert(guide(0, 0, true) && guide(0, 0, true));
            char name[24];
            snprintf(name, sizeof name, "guide-boss-%d", cards);
            shot(name);
        }
        if (!guide(0, 1, false)) break;
        for (int i = 0; i < 12; i++) draw();
        if (ui.guideBoss != was) bosses++;
        assert(ui.guideSettled && bosses < 60);
    }
    assert(bosses > 2 && most > 4);
    for (int i = 0; i < 200 && !ui.pageStrip; i++) guide(0, -1, false);
    assert(ui.pageStrip == 2 && !ui.guideBoss && guide(1, 0, false) && ui.guidePage == 2 && ui.pageStrip == 3);
    shot("guide-tips");
    assert(guide(0, 1, false) && !ui.pageStrip);
    for (int i = 0; i < 2; i++) assert(pd_ui_top_tab(&ui, 1));
    draw();
    assert(ui.guidePage == 4 && guide(0, 1, false));
    assert(guide(0, 0, true) && ui.guideOpen == ui.guideRowFocus && ui.guideLevel == 1 && guide(0, 0, true) && ui.guideLevel == 2);
    shot("guide-stuck");
    assert(pd_ui_back(&ui) && ui.guideOpen < 0);
    ui.guidePage = 3;
    pd_ui_guide_reset(&ui);
    draw();
    shot("guide-where");
}

static void test_more(int w, int h, bool dark) {
    start(w, h, PD_TAB_PARTY, dark);
    host.nuzlockeSupported = host.nuzlockeOn = host.huntSupported = true;
    snap.mapsec = 21;
    ui.overlay = PD_OVERLAY_MORE;
    ui.focusId = HIT_OPTION;
    draw();
    assert(ui.moreTiles && hit(HIT_OPTION)->h >= 60 && !hit(HIT_MORE_TAB_BAR));
    shot("more");
    const int count = pd_ui_tab_menu_count(&ui);
    for (int i = 0; i < count; i++) assert(hit(HIT_OPTION + i));
    settings.tabBar = 1 << PD_TAB_PARTY;
    draw();
    assert(pd_ui_tab_menu_count(&ui) > count);
    for (int i = 0; i < pd_ui_tab_menu_count(&ui); i++) assert(hit(HIT_OPTION + i)->h >= 34);
    shot("more-all");
    tap(HIT_OPTION + 1);
    assert(ui.overlay != PD_OVERLAY_MORE && ui.moreOpened);
    static const enum pd_tab EXTRA[] = { PD_TAB_GUIDE, PD_TAB_NUZLOCKE, PD_TAB_HUNT, PD_TAB_CARD };
    settings.tabBar = 1 << PD_TAB_PARTY | 1 << PD_TAB_DEX | 1 << PD_TAB_MAP | 1 << PD_TAB_BAG | 1 << PD_TAB_BOXES;
    ui.tab = PD_TAB_PARTY;
    ui.overlay = PD_OVERLAY_NONE;
    draw();
    assert(hit(HIT_MORE));
    for (int i = 0; i < 4; i++) assert(ui_tab_available(&ui, &game, EXTRA[i]) == (EXTRA[i] != PD_TAB_CARD));
    ui.action = PD_ACTION_NONE;
    ui.tab = PD_TAB_SETTINGS;
    ui_press(&ui, HIT_SETTING + SETTING_EXTRA_TOOLS);
    assert(settings.noExtraTools && ui.action == PD_ACTION_SETTINGS_CHANGED);
    ui.tab = PD_TAB_PARTY;
    draw();
    for (int i = 0; i < 4; i++) assert(!ui_tab_available(&ui, &game, EXTRA[i]) && !hit(HIT_TAB + EXTRA[i]));
    assert(!hit(HIT_MORE) && hit(HIT_TAB + PD_TAB_BOXES));
    shot("no-extras");
    settings.tabBar = 1 << PD_TAB_GUIDE | 1 << PD_TAB_PARTY;
    draw();
    assert(hit(HIT_TAB + PD_TAB_PARTY) && !hit(HIT_TAB + PD_TAB_GUIDE));
    settings.noExtraTools = false;
    draw();
    assert(hit(HIT_TAB + PD_TAB_GUIDE));
}

static bool top(int dir) {
    const bool moved = pd_ui_top_tab(&ui, dir);
    draw();
    return moved;
}

static struct {
    bool busy, canSwitch;
    int action, move, slot, back;
} pressed;

static bool input_can(void* ctx) { (void) ctx; return pressed.canSwitch; }
static bool input_busy(void* ctx) { (void) ctx; return pressed.busy; }
static void input_action(void* ctx, enum pd_battle_action action) { (void) ctx; pressed.action = action; }
static void input_move(void* ctx, int index) { (void) ctx; pressed.move = index; }
static void input_switch(void* ctx, uint32_t personality, int slot) { (void) ctx; (void) personality; pressed.slot = slot; }
static void input_back(void* ctx) { (void) ctx; pressed.back++; }

static bool fight(int dx, int dy, bool a) {
    const bool kept = pd_ui_battle_control(&ui, dx, dy, a);
    draw();
    return kept;
}

static struct pd_battle_mon battler(const char* name, int level, int hp, int maxHp, const char* const moves[4]) {
    struct pd_battle_mon b;
    memset(&b, 0, sizeof b);
    b.species = species(name);
    b.level = level;
    b.hp = hp;
    b.maxHp = maxHp;
    pd_species_type_pair(&game, b.species, &b.type1, &b.type2);
    for (int i = 0; i < 4; i++) {
        b.moves[i] = moves[i] ? move(moves[i]) : 0;
        b.pp[i] = moves[i] ? 10 + i * 5 : 0;
    }
    for (int i = 0; i < 5; i++) b.stats[i] = 12 + level;
    b.hasFacts = true;
    return b;
}

static void party_mon(int slot, const char* name, int level, int hp, int maxHp, const char* const moves[4]) {
    const struct pd_battle_mon b = battler(name, level, hp, maxHp, moves);
    struct pd_mon* m = &snap.party[slot];
    *m = mon(name, name, level, hp, maxHp);
    m->personality = 100 + slot;
    for (int i = 0; i < 4; i++) m->moves[i] = b.moves[i], m->pp[i] = b.pp[i];
    m->stats.valid = true;
    for (int i = 0; i < 6; i++) m->stats.values[i] = i ? 12 + level : maxHp;
}

static const struct pd_binput_driver DRIVER = { NULL, input_can, input_busy, input_action, input_move, input_switch, input_back };

static void open_battle(int w, int h, bool dark) {
    static struct pd_binput input;
    static const char* const WHISMUR[4] = { "POUND", "UPROAR", "ASTONISH", "HOWL" };
    static const char* const MAKUHITA[4] = { "TACKLE", "FOCUS ENERGY", "LEER", NULL };
    static const char* const DUSTOX[4] = { "CONFUSION", "GUST", NULL, NULL };
    static const char* const MARILL[4] = { "WATER GUN", "TACKLE", NULL, NULL };
    static const char* const GROVYLE[4] = { "ABSORB", "POUND", NULL, NULL };
    static const char* const PIKACHU[4] = { "GROWL", NULL, NULL, NULL };
    start(w, h, PD_TAB_PARTY, dark);
    settings.battleView = 0;
    ui.overlay = PD_OVERLAY_NONE;
    party_mon(0, "GROVYLE", 16, 47, 47, GROVYLE);
    party_mon(1, "WHISMUR", 12, 39, 39, WHISMUR);
    party_mon(2, "DUSTOX", 15, 20, 45, DUSTOX);
    party_mon(3, "MARILL", 13, 41, 41, MARILL);
    party_mon(4, "PIKACHU", 14, 0, 35, PIKACHU);
    party_mon(5, "PIKACHU", 14, 35, 35, PIKACHU);
    snap.battlers[PD_POS_PLAYER_LEFT] = battler("WHISMUR", 12, 39, 39, WHISMUR);
    snap.battlers[PD_POS_OPPONENT_LEFT] = battler("MAKUHITA", 8, 30, 30, MAKUHITA);
    snap.inBattle = true;
    snap.battleState = PD_BATTLE_ACTION;
    snap.foeActive = snap.foeNext = -1;
    memset(&input, 0, sizeof input);
    input.driver = &DRIVER;
    memset(&pressed, 0, sizeof pressed);
    pressed.action = pressed.move = pressed.slot = -1;
    pressed.canSwitch = true;
    ui.battleInput = &input;
    ui.lastBallItem = item("POKé BALL");
    ui.lastBallCount = 6;
    pd_ui_update(&ui, &snap);
    draw();
}

static void test_battle(int w, int h, bool dark) {
    open_battle(w, h, dark);
    assert(ui.tab == PD_TAB_BATTLE && ui.battleWide && ui.battleTab == 0);
    assert(hit(HIT_BATTLE_TAB) && hit(HIT_BATTLE_TAB + 1) && hit(HIT_BATTLE_TAB + 2));
    assert(hit(HIT_BATTLE_BAG) && hit(HIT_BATTLE_BALL) && hit(HIT_BATTLE_RUN) && !hit(HIT_BATTLE_CANCEL) && !hit(HIT_BATTLE_POKEMON));
    shot("battle-fight");
    assert(ui.battleCursor < 2);
    fight(0, 0, true);
    assert(pressed.move == ui.battleCursor);
    ui.battleCursor = 0;
    draw();
    assert(fight(1, 0, false) && ui.battleCursor == 1 && fight(1, 0, false) && ui.battleCursor == 1);
    assert(fight(0, 1, false) && ui.battleCursor == 3 && fight(0, 1, false) && ui.battleCursor == 6);
    assert(fight(0, 0, true) && pressed.action == PD_ACT_RUN && ui.ranAway);
    ui.ranAway = false;
    assert(fight(-1, 0, false) && ui.battleCursor == 5 && fight(0, 0, true) && ui.action == PD_ACTION_LAST_BALL);
    ui.action = PD_ACTION_NONE;
    assert(fight(-1, 0, false) && fight(0, 0, true) && pressed.action == PD_ACT_BAG);
    assert(!fight(0, 1, false) && fight(0, -1, false) && ui.battleCursor == 2);
    assert(fight(0, -1, false) && fight(0, -1, false) && ui.pageStrip == 1);
    assert(fight(1, 0, false) && ui.battleTab == 1 && ui.pageStrip == 2 && fight(0, 1, false) && !ui.pageStrip);
    assert(!hit(HIT_BATTLE_BAG));
    shot("battle-foe");
    see("MAKUHITA", true);
    draw();
    shot("battle-foe-caught");
    assert(!fight(0, 1, false));
    assert(top(1) && ui.battleTab == 2 && !ui.pageStrip);
    shot("battle-switch");
    assert(ui.battlePick == 1 && !hit(HIT_SLOT + 1) && !hit(HIT_SLOT + 4) && hit(HIT_SLOT) && hit(HIT_SLOT + 2));
    pressed.slot = -1;
    assert(fight(0, -1, false) && !ui.battlePick && fight(0, 0, true) && pressed.slot == -1);
    assert(fight(0, 1, false) && fight(0, 0, true) && pressed.slot == 2);
    for (int i = 0; i < 4; i++) assert(fight(0, 1, false));
    assert(ui.battlePick == 5 && !fight(0, 1, false));
    pressed.slot = -1;
    fight(0, 0, true);
    assert(pressed.slot == -1);
    assert(top(1) && ui.battleTab == 0 && top(-1) && ui.battleTab == 2);
    pressed.canSwitch = false;
    draw();
    ui.battlePick = 1;
    pressed.action = -1;
    fight(0, 0, true);
    assert(pressed.action == PD_ACT_POKEMON);
    pressed.canSwitch = true;
    tap(HIT_BATTLE_TAB);
    assert(ui.battleTab == 0);

    pressed.busy = true;
    draw();
    assert(!hit(HIT_BATTLE_MOVE) && !hit(HIT_BATTLE_BAG));
    pressed.move = -1;
    ui.battleCursor = 0;
    fight(0, 0, true);
    assert(pressed.move == -1);
    shot("battle-busy");
    pressed.busy = false;
    snap.battleState = PD_BATTLE_BAG_OPEN;
    ui.lastBallItem = 0;
    draw();
    assert(hit(HIT_BATTLE_CANCEL) && !hit(HIT_BATTLE_MOVE) && !hit(HIT_BATTLE_RUN));
    tap(HIT_BATTLE_CANCEL);
    assert(pressed.back == 1);
    shot("battle-back");
    snap.battleState = PD_BATTLE_MOVE;
    snap.battlers[PD_POS_PLAYER_LEFT].pp[0] = 0;
    snap.battlers[PD_POS_PLAYER_LEFT].moves[3] = 0;
    snap.battlers[PD_POS_PLAYER_LEFT].status = 8;
    snap.battlers[PD_POS_OPPONENT_LEFT].hp = 4;
    draw();
    assert(hit(HIT_BATTLE_CANCEL) && !hit(HIT_BATTLE_MOVE) && hit(HIT_BATTLE_MOVE + 1) && !hit(HIT_BATTLE_MOVE + 3));
    shot("battle-moves");
    snap.battleState = PD_BATTLE_PARTY_OPEN;
    snap.battlers[PD_POS_PLAYER_LEFT].hp = snap.party[1].hp = 0;
    draw();
    assert(ui.battleTab == 2 && !ui.battlePick && hit(HIT_SLOT) && !hit(HIT_SLOT + 1));
    shot("battle-send-in");
    snap.battleState = PD_BATTLE_ACTION;
    draw();
    assert(ui.battleTab == 0);

    open_battle(w, h, dark);
    snap.isTrainer = true;
    ui.lastBallItem = 0;
    static const char* const TEAM[] = { "MAGNEMITE", "MAKUHITA", "STEELIX", "WAILORD", "RAYQUAZA", "SKITTY" };
    snap.foeCount = 6;
    for (int i = 0; i < 6; i++) snap.foes[i] = mon(TEAM[i], TEAM[i], 20 + i, i ? 40 : 0, 40);
    snap.foeActive = 1;
    snap.foeNext = -1;
    ui.undoTurns = 2;
    pd_spoil.choice = PD_SPOIL_HIDE;
    pd_ui_update(&ui, &snap);
    ui.foeSeen |= 1;
    draw();
    assert(!hit(HIT_BATTLE_BALL) && !hit(HIT_BATTLE_RUN) && hit(HIT_BATTLE_BAG) && hit(HIT_BATTLE_UNDO));
    ui.undoTurns = 0;
    ui.battleCursor = 1;
    draw();
    shot("battle-trainer-bag");
    while (ui.battleCursor < PD_NUM_MOVES) assert(fight(0, 1, false));
    pressed.action = -1;
    assert(fight(1, 0, false) && fight(0, 0, true) && pressed.action == PD_ACT_BAG && fight(0, -1, false) && ui.battleCursor < PD_NUM_MOVES);
    ui.undoTurns = 2;
    draw();
    shot("battle-trainer");
    assert(top(1) && ui.battleTab == 1 && ui.foeShown == 1);
    shot("battle-trainer-foe");
    assert(fight(-1, 0, false) && ui.foeShown == 0);
    shot("battle-trainer-fainted");
    assert(fight(1, 0, false) && ui.foeShown == 1);
    ui.foeSeen = 63;
    draw();
    assert(fight(1, 0, false) && ui.foeShown == 2);
    shot("battle-trainer-steel");
    assert(fight(0, -1, false) && ui.pageStrip == 2 && fight(-1, 0, false) && ui.battleTab == 0);
    snap.foeNext = 3;
    ui.battleTab = 2;
    draw();
    shot("battle-next");
    tap(HIT_BATTLE_TAB);
    ui.battleBag = true;
    draw();
    assert(!hit(HIT_BATTLE_BAG) && !hit(HIT_BATTLE_RUN));
    shot("battle-trainer-nobag");
    ui.battleBag = false;
    draw();

    pd_spoil.choice = PD_SPOIL_SHOW;
    settings.hideHints = true;
    draw();
    shot("battle-switch-plain");
    tap(HIT_BATTLE_TAB + 1);
    shot("battle-foe-plain");
    tap(HIT_BATTLE_TAB);
    shot("battle-fight-plain");
    settings.noBattleInfo = true;
    draw();
    assert(!hit(HIT_BATTLE_TAB + 1) && top(1) && ui.battleTab == 2 && top(1) && ui.battleTab == 0);
    settings.noBattleInfo = settings.hideHints = false;
    settings.battleCoach = true;
    host.battleCoachSupported = true;
    draw();
    shot("battle-coach");
    settings.battleCoach = false;
    ui.barFocus = true;
    ui.battleTab = 2;
    assert(pd_ui_battle_open(&ui) && !ui.barFocus && ui.battleTab == 0);
    settings.battleView = 1;
    assert(pd_ui_battle_open(&ui) && ui.battleTab == 1);
    settings.battleView = 0;
    ui.battleInput = NULL;
    ui.battleTab = 0;
    draw();
    assert(!hit(HIT_BATTLE_MOVE) && !hit(HIT_BATTLE_BAG));
    shot("battle-read-only");
    snap.inBattle = false;
    pd_ui_update(&ui, &snap);
    assert(ui.tab == PD_TAB_PARTY && !pd_ui_battle_open(&ui));
}

static void test_doubles(int w, int h, bool dark) {
    static const char* const NUMEL[4] = { "GROWL", "TACKLE", "EMBER", "MAGNITUDE" };
    static const char* const WHISMUR[4] = { "POUND", "HEADBUTT", "ASTONISH", "HOWL" };
    static const char* const MAKUHITA[4] = { "TACKLE", "FOCUS ENERGY", "LEER", NULL };
    static const char* const DUSTOX[4] = { "CONFUSION", "GUST", NULL, NULL };
    open_battle(w, h, dark);
    snap.isDouble = snap.isTrainer = true;
    ui.lastBallItem = 0;
    snap.battlers[2] = battler("DUSTOX", 15, 20, 45, DUSTOX);
    snap.battlers[1] = battler("MAKUHITA", 14, 38, 45, MAKUHITA);
    snap.battlers[3] = battler("NUMEL", 15, 41, 41, NUMEL);
    snap.battlers[0] = battler("WHISMUR", 12, 39, 39, WHISMUR);
    snap.foeCount = 4;
    static const char* const TEAM[] = { "MAKUHITA", "NUMEL", "MAGNEMITE", "WAILORD" };
    for (int i = 0; i < 4; i++) snap.foes[i] = mon(TEAM[i], TEAM[i], 14 + i, 40, 40);
    snap.foes[0].maxHp = 45;
    snap.foes[1].maxHp = 41;
    snap.foeActive = 0;
    pd_ui_update(&ui, &snap);
    ui.foeSeen = 3;
    ui.pageTab = -1;
    draw();
    assert(ui.battleWide && !hit(HIT_BATTLE_BALL) && !hit(HIT_BATTLE_AIM) && !hit(HIT_BATTLE_CANCEL) && hit(HIT_BATTLE_BAG) && !hit(HIT_BATTLE_RUN));
    shot("double-fight");
    const int best = ui.battleCursor;
    assert(best < 2 && fight(0, 0, true) && pressed.move == best && ui.battleStay && !ui.battleFinal);
    snap.battleState = PD_BATTLE_TARGET;
    draw();
    assert(ui.battleAiming && ui.battleAim == 0 && hit(HIT_BATTLE_AIM) && hit(HIT_BATTLE_AIM + 1) && !hit(HIT_BATTLE_MOVE) && hit(HIT_BATTLE_CANCEL));
    shot("double-aim");
    assert(fight(1, 0, false) && ui.battleAim == 1 && fight(1, 0, false) && ui.battleAim == 1 && fight(-1, 0, false) && !ui.battleAim);
    assert(fight(0, 1, false) && ui.battleAim == 2 && !fight(0, 1, false) && fight(0, -1, false) && !ui.battleAim);
    pressed.back = 0;
    assert(pd_ui_back(&ui) && pressed.back == 1 && ui.battleStay && !ui.battleFinal);
    draw();
    snap.battlers[3].hp = 0;
    draw();
    assert(fight(-1, 0, false) && ui.battleAim == 1 && !hit(HIT_BATTLE_AIM) && hit(HIT_BATTLE_AIM + 1));
    snap.battlers[3].hp = 41;
    snap.battleState = PD_BATTLE_ACTION;
    snap.asksRight = true;
    draw();
    assert(!ui.battleAiming && ui.battleAsked == 2 && hit(HIT_BATTLE_CANCEL) && hit(HIT_BATTLE_MOVE + 1) && !hit(HIT_BATTLE_MOVE + 2));
    shot("double-right");
    pressed.move = -1;
    tap(HIT_BATTLE_MOVE);
    assert(pressed.move == 0 && ui.battleStay && ui.battleFinal);
    tap(HIT_BATTLE_BAG);
    assert(pressed.action == PD_ACT_BAG && !ui.battleStay);
    ui.battleBag = true;
    draw();
    assert(!hit(HIT_BATTLE_BAG) && hit(HIT_BATTLE_CANCEL));
    shot("double-right-nobag");
    ui.battleSpent = true;
    draw();
    assert(!hit(HIT_BATTLE_BAG) && !hit(HIT_BATTLE_CANCEL));
    shot("double-spent");
    snap.battleState = PD_BATTLE_BAG_OPEN;
    draw();
    assert(hit(HIT_BATTLE_CANCEL));
    ui.battleItem = true;
    draw();
    assert(!hit(HIT_BATTLE_CANCEL));
    ui.battleItem = false;
    snap.battleState = PD_BATTLE_ACTION;
    ui.tab = PD_TAB_BAG;
    draw();
    pd_ui_battle_item(&ui, &snap);
    assert(ui.tab == PD_TAB_BATTLE && ui.battleFinal && !ui.battleStay);
    snap.asksRight = false;
    pd_ui_battle_item(&ui, &snap);
    assert(!ui.battleFinal && ui.battleStay);
    snap.asksRight = true;
    ui.battleStay = ui.battleSpent = ui.battleBag = false;
    draw();
    snap.battleState = PD_BATTLE_BUSY;
    snap.asksRight = false;
    draw();
    assert(ui.battleAsked == 2);
    snap.battleState = PD_BATTLE_ACTION;
    snap.asksRight = snap.isMulti = true;
    draw();
    assert(!hit(HIT_BATTLE_CANCEL));
    tap(HIT_BATTLE_TAB + 2);
    assert(hit(HIT_SLOT) && !hit(HIT_SLOT + 3) && !hit(HIT_SLOT + 5));
    snap.isMulti = false;
    ui.battleInput->taken = snap.party[3].personality = 77;
    draw();
    assert(!hit(HIT_SLOT + 3) && hit(HIT_SLOT));
    shot("double-taken");
    tap(HIT_BATTLE_TAB);
    tap(HIT_BATTLE_TAB + 2);
    assert(ui.battlePick == 3);
    ui.battleInput->taken = 0;
    snap.asksRight = false;
    draw();
    assert(ui.battleTab == 0 && hit(HIT_BATTLE_TAB + 1));
    tap(HIT_BATTLE_TAB + 1);
    shot("double-foe");
    assert(fight(1, 0, false) && ui.foeShown == 1 && (ui.foeSeen & 3) == 3);
    shot("double-foe2");
    snap.foeCount = 0;
    snap.isTrainer = false;
    snap.foeActive = -1;
    pd_ui_update(&ui, &snap);
    draw();
    assert(hit(HIT_FOE_SLOT) && hit(HIT_FOE_SLOT + 1) && fight(-1, 0, false) && !ui.foeShown && fight(1, 0, false) && ui.foeShown == 1);
    tap(HIT_BATTLE_TAB);
    assert(hit(HIT_BATTLE_RUN));
    tap(HIT_BATTLE_TAB + 1);
    shot("double-wild");
    snap.battlers[1] = battler("MAGNEMITE", 17, 136, 136, MAKUHITA);
    assert(fight(-1, 0, false));
    draw();
    shot("double-magnemite");
    tap(HIT_BATTLE_TAB + 2);
    assert(!hit(HIT_SLOT + 1) && !hit(HIT_SLOT + 2));
    tap(HIT_SLOT + 3);
    assert(pressed.slot == 3 && ui.battleStay && !ui.battleFinal);
    shot("double-switch");
}

static struct pd_bn_mon gb_mon(int species, int level, int type, int stat) {
    struct pd_bn_mon m = { .species = species, .level = level, .hp = 100, .maxHp = 100, .type1 = type, .type2 = type, .hasStats = true };
    for (int i = 0; i < 5; i++) m.stats[i] = stat;
    return m;
}

static void test_gb_damage(void) {
    struct pd_game crystal, red, prism;
    struct pd_bn_range r;
    assert(pd_game_gb_named(&crystal, "f4cd194bdee0d04ca4eac29e09b8e4e9d818c133") && pd_game_gb_named(&red, "ea9bcae617fdf159b045185467ae58b2e4a48b9a") && pd_game_gb_named(&prism, "752076692ae3387cf426ce5f51a98c6b60e8df6a"));
    struct pd_bn_mon ground = gb_mon(232, 50, 4, 100), normal = gb_mon(20, 50, 0, 100), flying = gb_mon(21, 50, 2, 100);
    assert(pd_bn_damage(&crystal, &ground, &normal, 89, &r) && r.minPct == 58 && r.maxPct == 69);
    assert(pd_bn_damage(&red, &ground, &normal, 89, &r) && r.minPct == 58 && r.maxPct == 69);
    assert(pd_bn_damage(&crystal, &ground, &flying, 89, &r) && !r.maxPct);
    ground.boosts = 1u << 4;
    assert(pd_bn_damage(&crystal, &ground, &normal, 89, &r) && r.minPct == 64 && r.maxPct == 76);
    assert(pd_bn_damage(&crystal, &normal, &ground, 69, &r) && r.minPct == 50 && r.maxPct == 50);
    assert(!pd_bn_damage(&prism, &ground, &normal, 89, &r));
}

static void sk_ask_again(struct pd_hit a, struct pd_hit b) {
    ui.action = PD_ACTION_NONE;
    pd_ui_touch(&ui, a.x + 5, a.y + 5, true);
    pd_ui_touch(&ui, b.x + 5, b.y + 5, true);
    draw();
    pd_ui_touch(&ui, b.x + 5, b.y + 5, false);
    assert(ui.boxAsking);
    draw();
}

static void test_words(void) {
    start(480, 320, PD_TAB_PARTY, true);
    assert(!strcmp(pd_tr("The bag is full."), "No room in your bag."));
    assert(!strcmp(pd_tr("Some want something done first."), "Some won't show up until later."));
    assert(!strcmp(pd_tr("WITHDRAW"), "WITHDRAW") && !*pd_tr("has loaded a save."));
    pd_tr_force(PD_LANG_FR);
    assert(!strcmp(pd_tr("Changing box saves your game."), "Changer de boîte sauvegarde la partie."));
    assert(strcmp(pd_tr("You can't use that now."), "This isn't the time to use that."));
    pd_tr_force(-1);
    pd_tr_apply(PD_LANG_EN, 0);
}

static uint8_t ewram[0x40000], iwram[0x8000];

static uint8_t* ram(uint32_t at) { return at >> 24 == 2 ? ewram + (at & 0x3FFFF) : iwram + (at & 0x7FFF); }

static bool read_ram(void* ctx, uint32_t at, void* out, size_t len) {
    (void) ctx;
    if (at >> 24 != 2 && at >> 24 != 3) return false;
    memcpy(out, ram(at), len);
    return true;
}

static void put16(uint32_t at, int v) { ram(at)[0] = v & 255, ram(at)[1] = v >> 8 & 255; }

static void put_party(uint32_t at, int id, int species, int hp) {
    memset(ram(at), 0, 100);
    put16(at, id * 24);
    put16(at + 4, id * 24);
    put16(at + 28, species);
    put16(at + 32, species);
    ram(at)[19] = 2;
    ram(at)[84] = 10;
    put16(at + 86, hp);
    put16(at + 88, 40);
}

static void put_fighter(int b, int id, int species, int hp) {
    const uint32_t at = game.cfg->battleMons + (uint32_t) b * 88;
    put16(at, species);
    put16(at + 40, hp);
    ram(at)[42] = 10;
    put16(at + 44, 40);
    put16(at + 0x48, id * 24);
}

static bool loaded(void) {
    static struct pd_snapshot s;
    pd_snapshot_read(&s, &game, read_ram, NULL);
    assert(s.inBattle);
    return pd_battle_loaded(&s, game.cfg, read_ram, NULL);
}

static void test_battle_loaded(void) {
    const struct pd_config* cfg = game.cfg;
    memset(ewram, 0, sizeof ewram);
    memset(iwram, 0, sizeof iwram);
    *ram(cfg->gMain + 0x439) = 2;
    *ram(cfg->playerPartyCount) = 1;
    *ram(cfg->battlersCount) = 2;
    *ram(cfg->battlerPositions + 1) = 1;
    put_party(cfg->playerParty, 5, 278, 30);
    put_party(cfg->enemyParty, 9, 41, 20);
    put_fighter(0, 5, 278, 30);
    put_fighter(1, 7, 74, 12);
    assert(!loaded());
    put_fighter(1, 9, 41, 0);
    assert(!loaded());
    put_fighter(1, 9, 41, 20);
    assert(loaded());
    put_fighter(0, 5, 278, 11);
    assert(!loaded());
    const uint32_t ask = cfg->handleInputChooseAction | 1;
    for (int i = 0; i < 4; i++) ram(cfg->battlerControllerFuncs)[i] = ask >> (8 * i) & 255;
    assert(loaded());
}

static void test_empty(int w, int h) {
    start(w, h, PD_TAB_BOXES, true);
    const struct pd_boxes* const had = ui.boxes;
    ui.boxes = NULL;
    draw();
    shot("empty");
    assert(!hit(HIT_BOX_NAME));
    ui.boxes = had;
}

static void test_box_order(void) {
    start(480, 320, PD_TAB_BOXES, true);
    const struct pd_boxes was = boxes;
    boxes.list = true;
    boxes.slots = 20;
    boxes.saves = true;
    boxes.current = boxes.shown = 0;
    memset(boxes.has, 0, sizeof boxes.has);
    for (int i = 0; i < 6; i++) boxes.has[i] = true, boxes.mons[i] = was.mons[0];
    boxes.count[0] = 6;
    ui.boxMoves = true;
    draw();
    for (int other = 0; other < 2; other++) {
        boxes.current = other;
        const struct pd_hit a = *hit(HIT_BOX_SLOT), b = *hit(HIT_BOX_SLOT + 12);
        pd_ui_touch(&ui, a.x + 5, a.y + 5, true);
        pd_ui_touch(&ui, b.x + 5, b.y + 5, true);
        draw();
        shot("boxes-order");
        pd_ui_touch(&ui, b.x + 5, b.y + 5, false);
        assert(ui.boxSlot == 0 && ui.boxTargetSlot == 5);
        if (!other) assert(ui.action == PD_ACTION_BOX_ORDER);
        else {
            assert(ui.action == PD_ACTION_NONE && ui.overlay == PD_OVERLAY_NONE && ui.boxAsking);
            draw();
            shot("confirm");
            assert(hit(HIT_YES)->h >= 34 && hit(HIT_NO)->h >= 34);
            tap(HIT_NO);
            assert(ui.action == PD_ACTION_NONE && !ui.boxAsking);
            sk_ask_again(a, b);
            assert(pd_ui_back(&ui) && !ui.boxAsking && ui.action == PD_ACTION_NONE);
            sk_ask_again(a, b);
            tap(HIT_BOX_SLOT + 3);
            assert(!ui.boxAsking && ui.action == PD_ACTION_NONE);
            sk_ask_again(a, b);
            assert(box(-1, 0, false, false) && ui.boxAskNo && box(1, 0, false, false) && !ui.boxAskNo);
            assert(box(0, 0, true, false));
            assert(ui.action == PD_ACTION_BOX_ORDER);
        }
        ui.action = PD_ACTION_NONE;
        draw();
    }
    boxes = was;
}

static void test_close(void) {
    start(480, 320, PD_TAB_PARTY, true);
    assert(!hit(HIT_CLOSE_MENU));
    host.closeChip = true;
    draw();
    tap(HIT_CLOSE_MENU);
    assert(ui.action == PD_ACTION_CLOSE_MENU);
    ui.action = PD_ACTION_NONE;
    host.closeChip = false;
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
        ui.dexOpen = 0;
        ui.tab = PD_TAB_PARTY;
        host.canSwitchParty = true;
        draw();
        snprintf(name, sizeof name, "lang%d-party", lang);
        shot(name);
        tap(HIT_SLOT + 1);
        snprintf(name, sizeof name, "lang%d-mon", lang);
        shot(name);
        tap(HIT_SUMMARY_PAGE + 1);
        snprintf(name, sizeof name, "lang%d-stats", lang);
        shot(name);
        ui.tab = PD_TAB_BOXES;
        draw();
        snprintf(name, sizeof name, "lang%d-boxes", lang);
        shot(name);
        ui.tab = PD_TAB_MAP;
        host.flyReady = host.flightReady = true;
        settings.mapOpensOn = 2;
        draw();
        snprintf(name, sizeof name, "lang%d-map", lang);
        shot(name);
        open_battle(w, h, true);
        settings.language = lang;
        for (int i = 0; i < 3; i++) {
            ui.battleTab = i;
            draw();
            snprintf(name, sizeof name, "lang%d-battle%d", lang, i);
            shot(name);
        }
    }
}

static bool on_mon(int id) { return id >= 13 && id <= 38; }
static bool holds(int id) { return id != item("MACH BIKE") && !strstr(pd_item_name(&game, id), "MAIL"); }

static void test_items(int w, int h, bool dark) {
    start(w, h, PD_TAB_BAG, dark);
    assert(!ui.bagActs && bag(0, 0, true, false) && !ui.bagAct);
    host.itemCanUse = on_mon;
    host.itemCanGive = holds;
    draw();
    assert(!ui.bagGrid);
    host.bagActs = true;
    draw();
    assert(ui.bagGrid && ui.bagActs == 3 && hit(HIT_BAG_USE) && hit(HIT_BAG_GIVE));
    assert(bag(0, 0, true, false) && ui.bagAct == 1);
    shot("item-use");
    assert(bag(1, 0, false, false) && ui.bagAct == 2 && bag(1, 0, false, false) && ui.bagAct == 2 && bag(-1, 0, false, false) && ui.bagAct == 1);
    assert(pd_ui_back(&ui) && !ui.bagAct && bag(0, 0, true, false) && bag(0, -1, false, false) && !ui.bagAct && !ui.pageStrip);
    assert(bag(0, 0, true, false) && !bag(0, 1, false, false) && !ui.bagAct);
    assert(bag(0, 0, true, false) && ui.bagAct == 1);
    snap.bag[PD_POCKET_ITEMS].items[0].id = item("SUPER POTION");
    draw();
    assert(!ui.bagAct && ui.bagItemShown == item("SUPER POTION"));
    snap.bag[PD_POCKET_ITEMS].items[0].id = item("POTION");
    draw();
    pd_ui_take_action(&ui);
    assert(bag(0, 0, true, false) && bag(0, 0, true, false) && pd_ui_take_action(&ui) == PD_ACTION_ITEM_PICK && ui.itemId == item("POTION") && !ui.itemGive);
    memset(ui.itemSlots, 0, sizeof ui.itemSlots);
    ui.itemSlots[1].ok = ui.itemSlots[4].ok = true;
    ui.itemPicking = true;
    ui.itemCursor = ui.itemMoveSlot = -1;
    draw();
    assert(ui.itemPage && ui.itemCursor == 1 && hit(HIT_ITEM_SLOT + 1) && !hit(HIT_ITEM_SLOT) && hit(HIT_ITEM_CANCEL));
    shot("item-pick");
    assert(pick(0, 1, false) && ui.itemCursor == 3 && pick(0, 0, true) && ui.itemPicking && pick(0, 1, false) && ui.itemCursor == 5);
    shot("item-pick-no");
    assert(pick(-1, 0, false) && ui.itemCursor == 4 && pick(0, 0, true) && !ui.itemPicking);
    assert(pd_ui_take_action(&ui) == PD_ACTION_ITEM_APPLY && ui.itemSlot == 4);
    ui.itemPicking = ui.itemSlots[3].ok = true;
    ui.itemCursor = -1;
    draw();
    assert(ui.itemCursor == 3);
    ui.itemCursor = -1;
    ui.itemGive = true;
    draw();
    assert(ui.itemCursor == 1);
    ui.itemGive = ui.itemSlots[3].ok = false;
    ui.itemPicking = true;
    ui.itemCursor = 1;
    draw();
    assert(pick(0, -1, false) && ui.itemCursor == PD_PARTY_SIZE);
    shot("item-pick-back");
    assert(pick(0, 0, true) && !ui.itemPicking);
    memset(ui.itemSlots, 0, sizeof ui.itemSlots);
    ui.itemPicking = true;
    ui.itemCursor = -1;
    draw();
    assert(ui.itemCursor == PD_PARTY_SIZE && !hit(HIT_ITEM_SLOT) && hit(HIT_ITEM_CANCEL));
    shot("item-none");
    assert(pick(0, 0, true) && !ui.itemPicking);
    ui.itemSlots[1].ok = ui.itemSlots[4].ok = true;
    ui.itemId = item("ETHER");
    ui.itemPicking = true;
    ui.itemCursor = -1;
    ui.itemSlots[1].moves[1] = ui.itemSlots[1].moves[3] = true;
    draw();
    assert(pick(0, 0, true) && ui.itemMoveSlot == 1 && ui.itemCursor == 1 && !hit(HIT_ITEM_MOVE) && hit(HIT_ITEM_MOVE + 3));
    shot("item-move");
    assert(pick(0, 1, false) && ui.itemCursor == 3 && pick(0, 1, false) && ui.itemCursor == 3);
    assert(pd_ui_back(&ui) && ui.itemPicking && ui.itemMoveSlot < 0 && ui.itemCursor == 1);
    draw();
    assert(pick(0, 0, true) && pick(0, 1, false) && pick(0, 0, true) && !ui.itemPicking);
    assert(pd_ui_take_action(&ui) == PD_ACTION_ITEM_APPLY && ui.itemSlot == 1 && ui.itemMove == 3);
    ui.itemPicking = true;
    ui.tab = PD_TAB_DEX;
    draw();
    assert(!ui.itemPicking);
    ui.tab = PD_TAB_BAG;
    ui.bagPocket = 5;
    draw();
    ui.bagCursor = 0;
    draw();
    assert(!hit(HIT_BAG_USE));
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
    static const int SIZES[2][2] = { { 341, 256 }, { 480, 320 } };
    const char* only = getenv("PD_ONLY");
    for (int i = 0; i < 2; i++) {
        const int w = SIZES[i][0], h = SIZES[i][1];
        if (only && atoi(only) != w) continue;
        for (int small = 1; small >= 0; small--) {
            pd_font_size_set(small);
            for (int dark = 1; dark >= 0; dark--) {
                test_bag(w, h, dark);
                test_dex(w, h, dark);
                test_party(w, h, dark);
                test_boxes(w, h, dark);
                test_map(w, h, dark);
                test_guide(w, h, dark);
                test_more(w, h, dark);
                test_battle(w, h, dark);
                test_doubles(w, h, dark);
                test_items(w, h, dark);
            }
        }
        test_languages(w, h);
    }
    test_gb_damage();
    test_battle_loaded();
    test_words();
    test_empty(480, 320);
    test_empty(341, 256);
    test_box_order();
    test_close();
    test_top_tabs();
    test_upstream_kept();
    puts("sakura screens ok");
    return 0;
}
