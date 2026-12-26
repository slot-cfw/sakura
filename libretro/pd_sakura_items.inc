enum bag_kind { BAG_NOTHING, BAG_BALL, BAG_ESCAPE, BAG_STAT, BAG_MEDICINE, BAG_PP };
enum { BAG_IDLE, BAG_OPENING, BAG_WATCHING, BAG_LEAVING };
enum { BAG_ITEMS = 1024, BAG_TIMEOUT = 240, FLUTE_FIRST = 39, FLUTE_LAST = 41 };

enum bag_route { ROUTE_NONE, ROUTE_SELECT, ROUTE_PARTY, ROUTE_FLUTE, ROUTE_ASH };
enum { BLACK_FLUTE = 42, WHITE_FLUTE = 43, SACRED_ASH = 45, ESCAPE_ROPE = 85, SELECT_TRIES = 15, ROPE_CHECK_FRAMES = 15 };

static uint8_t bagKinds[BAG_ITEMS], bagRoutes[BAG_ITEMS];
static uint32_t bagPartyCbs[BAG_ITEMS], bagMailParty, bagRopeCheck, bagFluteCalls[2], bagFluteFlags[2];
static bool bagRopeOk;
static struct pd_config bagPartyCfg;
static bool bagFieldOk, bagBattleOk;
static uint32_t bagFreeWindows, bagReshow;
static const struct pd_config *bagTmCfg;
static int bagAsk, bagSelect, bagTakeSlot;
static struct pd_party_targets bagTargets;
static struct {
  int stage, item, slot, move, frames, backs, battler;
  uint32_t personality;
} bagJob;
static struct {
  int stage, item;
  uint32_t callback;
  const struct pd_config *cfg;
} bagTm;

static bool gb_battle_busy(void);
static void gb_battle_drop(void);
static bool bag_busy(void) { return bagJob.stage != BAG_IDLE || gb_battle_busy(); }

static uint32_t rom_word(const uint8_t *rom, size_t len, uint32_t at) {
  const uint32_t o = at - 0x08000000u;
  if (at < 0x08000000u || len < 4 || o > len - 4) return 0;
  return (uint32_t)rom[o] | (uint32_t)rom[o + 1] << 8 | (uint32_t)rom[o + 2] << 16 | (uint32_t)rom[o + 3] << 24;
}

static uint32_t rom_half(const uint8_t *rom, size_t len, uint32_t at) { return rom_word(rom, len, at) & 0xFFFF; }

static uint32_t rom_call(const uint8_t *rom, size_t len, uint32_t at) {
  const uint32_t a = rom_half(rom, len, at), b = rom_half(rom, len, at + 2);
  if ((a & 0xF800) != 0xF000 || (b & 0xF800) != 0xF800) return 0;
  int32_t off = (int32_t)((a & 0x7FF) << 12 | (b & 0x7FF) << 1);
  if (off & 0x400000) off -= 0x800000;
  return at + 4 + (uint32_t)off;
}

static bool bag_reshow_find(const uint8_t *rom, size_t len) {
  uint32_t calls[3];
  int n = 0;
  bagFreeWindows = bagReshow = 0;
  for (uint32_t at = ballFns.openBag + 0x1C; at < ballFns.openBag + 0x28 && n < 3; at += 4) {
    if (!(calls[n] = rom_call(rom, len, at))) break;
    n++;
  }
  if (n < 2) return false;
  const uint32_t next = calls[0] + 4, load = rom_half(rom, len, next + 2);
  if (rom_half(rom, len, calls[0]) != 0x4770 || rom_half(rom, len, next) != 0xB500 || (load & 0xF800) != 0x4800) return false;
  if (rom_word(rom, len, ((next + 6) & ~3u) + (load & 0xFF) * 4) != ballFns.paletteFade) return false;
  bagFreeWindows = n == 3 ? calls[1] : 0;
  bagReshow = next;
  return true;
}

static void bag_kinds_find(const uint8_t *rom, size_t len) {
  enum { MASTER_BALL = 1, POTION = 13, ETHER = 34, X_ATTACK = 75, POKE_DOLL = 80 };
  static const uint8_t MODEL[5] = {MASTER_BALL, POKE_DOLL, X_ATTACK, POTION, ETHER};
  const int name = game.cfg->itemNameLen ? game.cfg->itemNameLen : 14, size = name + 30;
  uint32_t use[5];
  memset(bagKinds, 0, sizeof bagKinds);
  for (int i = 0; i < 5; i++) {
    use[i] = rom_word(rom, len, game.cfg->gItems + (uint32_t)(MODEL[i] * size + name + 22));
    if (use[i] < 0x08000000u || use[i] - 0x08000000u >= len) return;
    for (int j = 0; j < i; j++)
      if (use[i] == use[j]) return;
  }
  const int count = game.cfg->partyFns->itemCount < BAG_ITEMS ? game.cfg->partyFns->itemCount : BAG_ITEMS;
  for (int id = 1; id < count; id++) {
    const uint32_t at = game.cfg->gItems + (uint32_t)(id * size + name), fn = rom_word(rom, len, at + 22);
    for (int i = 0; fn && (rom_half(rom, len, at + 18) & 0xFF) && i < 5; i++)
      if (fn == use[i]) bagKinds[id] = (uint8_t)(BAG_BALL + i);
  }
}

static uint32_t rom_literal(const uint8_t *rom, size_t len, uint32_t at, int reg) {
  const uint32_t h = rom_half(rom, len, at);
  return (h & 0xFF00) == (0x4800u | (uint32_t)reg << 8) ? rom_word(rom, len, ((at + 4) & ~3u) + (h & 0xFF) * 4) : 0;
}

static uint32_t bag_field_fn(const uint8_t *rom, size_t len, int item) {
  const int name = game.cfg->itemNameLen ? game.cfg->itemNameLen : 14;
  return rom_word(rom, len, game.cfg->gItems + (uint32_t)(item * (name + 30) + name + 14)) & ~1u;
}

static uint32_t bag_party_cb(const uint8_t *rom, size_t len, uint32_t fn) {
  if (rom_half(rom, len, fn) != 0xB500 || rom_half(rom, len, fn + 10) != 0x6011 || !rom_call(rom, len, fn + 12)) return 0;
  if (rom_literal(rom, len, fn + 6, 2) != game.cfg->tmItemUseCb) return 0;
  const uint32_t cb = rom_literal(rom, len, fn + 8, 1);
  return (cb & 1) && cb - 0x08000000u < len ? cb & ~1u : 0;
}

static bool bag_flutes_find(const uint8_t *rom, size_t len, uint32_t fn) {
  uint32_t calls[2][2], flags[2][2];
  int n = 0;
  for (uint32_t at = fn; at < fn + 0x80 && n < 2; at += 2) {
    const uint32_t a = rom_literal(rom, len, at, 0), b = rom_literal(rom, len, at + 6, 0);
    if (!a || !b || a >= 0x1000 || b >= 0x1000) continue;
    calls[n][0] = rom_call(rom, len, at + 2);
    calls[n][1] = rom_call(rom, len, at + 8);
    if (!calls[n][0] || !calls[n][1]) continue;
    flags[n][0] = a;
    flags[n][1] = b;
    n++;
    at += 10;
  }
  if (n != 2 || calls[0][0] != calls[1][0] || calls[0][1] != calls[1][1] || calls[0][0] == calls[0][1]) return false;
  if (flags[0][0] != flags[1][1] || flags[0][1] != flags[1][0] || flags[0][0] == flags[0][1]) return false;
  memcpy(bagFluteCalls, calls[0], sizeof bagFluteCalls);
  memcpy(bagFluteFlags, flags[0], sizeof bagFluteFlags);
  return true;
}

static uint32_t bag_mail_find(const uint8_t *rom, size_t len) {
  enum { REACH = 0x8000 };
  const uint32_t mid = game.cfg->tmShowParty & ~1u;
  for (uint32_t at = mid - REACH; at < mid + REACH; at += 2) {
    if (rom_half(rom, len, at + 4) != 0x8800 || rom_half(rom, len, at + 6) != 0x8188) continue;
    if (rom_literal(rom, len, at, 1) != game.cfg->tmPartyMenu || rom_literal(rom, len, at + 2, 0) != game.cfg->tmItemId) continue;
    for (uint32_t fn = at; fn > at - 0x60; fn -= 2)
      if ((rom_half(rom, len, fn) & 0xFF00) == 0xB500) return fn;
  }
  return 0;
}

static bool bag_mail(int item) {
  const struct pd_party_fns *p = game.cfg->partyFns;
  for (int i = 0; bagMailParty && i < p->mailCount; i++)
    if (p->mail[i] == item) return true;
  return false;
}

static void bag_routes_find(const uint8_t *rom, size_t len) {
  enum { NUGGET = 110, RARE_CANDY = 68, SUN_STONE = 93 };
  static const uint16_t SELECTS[] = {259, 260, 261, 262, 268, 350, 360, 361, 362, 363, 364, 365, 366, 372, ESCAPE_ROPE};
  static const uint8_t PARTY[] = {RARE_CANDY, SUN_STONE};
  const uint32_t never = bag_field_fn(rom, len, NUGGET);
  const int count = game.cfg->partyFns->itemCount < BAG_ITEMS ? game.cfg->partyFns->itemCount : BAG_ITEMS;
  memset(bagRoutes, 0, sizeof bagRoutes);
  memset(bagPartyCbs, 0, sizeof bagPartyCbs);
  bagRopeCheck = 0;
  bagMailParty = bagTmCfg ? bag_mail_find(rom, len) : 0;
  bagRopeOk = false;
  if (!never) return;
  for (size_t i = 0; bike_supported(game.cfg) && i < sizeof SELECTS / sizeof *SELECTS; i++) {
    const uint32_t fn = SELECTS[i] < count ? bag_field_fn(rom, len, SELECTS[i]) : 0;
    if (fn < 0x08000000u || fn - 0x08000000u >= len || fn == never) continue;
    for (int id = 1; id < count; id++)
      if (bag_field_fn(rom, len, id) == fn) bagRoutes[id] = ROUTE_SELECT;
  }
  const uint32_t rope = bag_field_fn(rom, len, ESCAPE_ROPE);
  if (bagRoutes[ESCAPE_ROPE] == ROUTE_SELECT && rom_half(rom, len, rope) == 0xB510) bagRopeCheck = rom_call(rom, len, rope + 6);
  if (!bagRopeCheck) bagRoutes[ESCAPE_ROPE] = ROUTE_NONE;
  for (size_t i = 0; bagTmCfg && i < sizeof PARTY; i++) {
    const uint32_t fn = bag_field_fn(rom, len, PARTY[i]), cb = bag_party_cb(rom, len, fn);
    for (int id = 1; cb && id < count; id++)
      if (bag_field_fn(rom, len, id) == fn) {
        bagRoutes[id] = ROUTE_PARTY;
        bagPartyCbs[id] = cb;
      }
  }
  const uint32_t flute = bag_field_fn(rom, len, WHITE_FLUTE);
  if (flute == bag_field_fn(rom, len, BLACK_FLUTE) && bag_flutes_find(rom, len, flute))
    bagRoutes[BLACK_FLUTE] = bagRoutes[WHITE_FLUTE] = ROUTE_FLUTE;
  if (bag_field_fn(rom, len, SACRED_ASH) != never) bagRoutes[SACRED_ASH] = ROUTE_ASH;
}

static bool bag_battle_open(void) {
  uint8_t raw[4];
  if (!bagBattleOk || !pd_lr_read_memory(core, game.cfg->battleTypeFlags, raw, 4)) return false;
  const uint32_t type = (uint32_t)raw[0] | (uint32_t)raw[1] << 8 | (uint32_t)raw[2] << 16 | (uint32_t)raw[3] << 24;
  uint32_t closed = 1u << 1 | 1u << 8 | 1u << 11;
  if (!strncmp(game.code, "BPE", 3)) closed |= 0x3F0000u | 1u << 25;
  if (!strncmp(game.code, "BPR", 3) || !strncmp(game.code, "BPG", 3)) closed |= 1u << 4 | 1u << 9;
  return !(type & closed);
}

static bool bag_flute(int item) { return item >= FLUTE_FIRST && item <= FLUTE_LAST; }

static bool bag_show_targets(void) {
  bool any = false;
  memset(ui.itemSlots, 0, sizeof ui.itemSlots);
  for (int i = 0; i < bagTargets.count; i++) {
    ui.itemSlots[i].ok = bagTargets.slots[i].verdict == PD_SLOT_OK;
    ui.itemSlots[i].heldItem = bagTargets.slots[i].heldItem;
    memcpy(ui.itemSlots[i].moves, bagTargets.slots[i].moves, sizeof ui.itemSlots[i].moves);
    any |= ui.itemSlots[i].ok;
  }
  return any;
}

#ifdef PD_ARMGBA
static void gi_setup(const uint8_t *rom, size_t len) { (void)rom; (void)len; }
static bool gi_on(void) { return false; }
static void gb_battle_drop(void) {}
static bool gb_battle_busy(void) { return false; }
static bool gb_bag_can_use(int item) { return !item; }
static bool gb_bag_can_give(int item) { return !item; }
static bool gb_bag_can_take(int item) { return !item; }
static bool gb_bag_takes(void) { return false; }
static void gb_bag_tick(void) {}
static void gp_setup(const uint8_t *rom, size_t len) { (void)rom; (void)len; }
static bool gp_on(void) { return false; }
static int gp_current(void) { return 0; }
static void gp_boxes_read(struct pd_boxes *b, int box) { (void)box; b->ok = false; }
static const char *gp_order(int ask, int box, int slot, uint32_t key, int partySlot, uint32_t partyKey) {
  (void)ask; (void)box; (void)slot; (void)key; (void)partySlot; (void)partyKey;
  return NULL;
}
#else
#include "pd_sakura_gb_field.inc"
#include "pd_sakura_gb_battle.inc"
#include "pd_sakura_gb_boxes.inc"
#endif

static void boxes_read(struct pd_boxes *b, int box) {
  if (gp_on()) gp_boxes_read(b, box);
  else pd_boxes_read(b, &game, pd_lr_read_memory, core, box);
}

static bool bag_can_use(int item) {
  if (item <= 0 || item >= BAG_ITEMS) return false;
  if (snap.inBattle) {
    const int kind = bagKinds[item];
    if (!kind || !bag_battle_open()) return false;
    if (kind == BAG_ESCAPE) return !snap.isTrainer;
    return kind != BAG_BALL || (!snap.isTrainer && !snap.isDouble && ball_room());
  }
  for (int i = 0; i < 4; i++)
    if (game.cfg->repelItems[i] && game.cfg->repelItems[i] == item) return true;
  if (item == ESCAPE_ROPE && !bagRopeOk) return false;
  return bagRoutes[item] || pd_items_can_use(item) || (bagTmCfg && tm_teaches(bagTmCfg, item));
}

static bool bag_can_give(int item) { return !snap.inBattle && snap.partyCount > 0 && (pd_items_can_give(item) || bag_mail(item)); }

static bool bag_can_take(int item) { return item > 0 && pd_items_can_take() && !bag_mail(item); }

static void bag_drop(void) {
  gb_battle_drop();
  memset(&bagJob, 0, sizeof bagJob);
  bagJob.battler = -1;
  memset(&bagTm, 0, sizeof bagTm);
  bagAsk = bagSelect = 0;
}

static void bag_setup(const uint8_t *rom, size_t len) {
  bag_drop();
  ui.itemPicking = ui.battleSpent = false;
  bagFieldOk = itemsOk && pd_items_can_take();
  bagTmCfg = bagFieldOk && tm_supported(game.cfg, rom, len) ? game.cfg : NULL;
  memset(bagKinds, 0, sizeof bagKinds);
  memset(bagRoutes, 0, sizeof bagRoutes);
  if (bagFieldOk) {
    bag_kinds_find(rom, len);
    bag_routes_find(rom, len);
  }
  bagBattleOk = bagFieldOk && ballOk && bagKinds[13] && game.cfg->battleTypeFlags && game.cfg->battlerPartyIndexes && bag_reshow_find(rom, len);
  gi_setup(rom, len);
  if (gi_on()) {
    host.bagActs = true;
    host.itemCanUse = gb_bag_can_use;
    host.itemCanGive = gb_bag_can_give;
    host.itemCanTake = gb_bag_takes() ? gb_bag_can_take : NULL;
  }
  if (!bagFieldOk) return;
  host.bagActs = true;
  host.itemCanUse = bag_can_use;
  host.itemCanGive = bag_can_give;
  host.itemCanTake = bag_can_take;
}

static bool bag_dry_run(int item, int slot, int move) {
  static uint8_t ewram[0x40000], iwram[0x8000];
  if (!pd_lr_read_memory(core, 0x02000000u, ewram, sizeof ewram) || !pd_lr_read_memory(core, 0x03000000u, iwram, sizeof iwram)) return false;
  const bool helps = pd_items_effect(core, item, slot, move);
  pd_lr_write_memory(core, 0x02000000u, ewram, sizeof ewram);
  pd_lr_write_memory(core, 0x03000000u, iwram, sizeof iwram);
  return helps;
}

static void bag_battle_targets(int item) {
  memset(&bagTargets, 0, sizeof bagTargets);
  bagTargets.count = snap.partyCount;
  for (int i = 0; i < snap.partyCount; i++) {
    struct pd_party_target *t = &bagTargets.slots[i];
    const struct pd_mon *m = &snap.party[i];
    t->personality = m->personality;
    t->verdict = PD_SLOT_NO_EFFECT;
    if (m->egg || (snap.isMulti && i >= PD_PARTY_SIZE / 2)) continue;
    if (pd_items_picks_move(item)) {
      for (int k = 0; k < PD_NUM_MOVES; k++) {
        t->moves[k] = m->moves[k] && bag_dry_run(item, i, k);
        if (t->moves[k]) t->verdict = PD_SLOT_OK;
      }
    } else if (bag_dry_run(item, i, 0)) {
      t->verdict = PD_SLOT_OK;
    }
  }
}

static bool bag_order_ready(void) {
  const enum pd_battle_state st = pd_binput_state(&gameInput);
  return battleInputOn && !bagJob.stage && !pd_binput_busy(&gameInput) &&
         (st == PD_BATTLE_ACTION || st == PD_BATTLE_MOVE || st == PD_BATTLE_TARGET);
}

static void bag_order(int item, int slot, int move) {
  if (!bag_order_ready() || !bag_can_use(item)) {
    notice(pd_item_outcome_text(PD_ITEM_NOT_NOW));
    return;
  }
  bagJob.stage = BAG_OPENING;
  bagJob.item = item;
  bagJob.slot = slot;
  bagJob.move = move;
  bagJob.personality = slot >= 0 ? bagTargets.slots[slot].personality : 0;
  bagJob.frames = bagJob.backs = 0;
  bagJob.battler = -1;
  ui.itemPicking = false;
  ui.itemMoveSlot = -1;
  pd_ui_battle_item(&ui, &snap);
}

static bool bag_fading(void) {
  uint8_t fade = 0;
  return !pd_lr_read_memory(core, ballFns.paletteFade + (uint32_t)ballFns.paletteActiveOff, &fade, 1) || (fade & ballFns.paletteActiveMask);
}

static int bag_out_slot(int battler) {
  uint8_t raw[2] = {0xFF, 0xFF};
  pd_lr_read_memory(core, game.cfg->battlerPartyIndexes + 2u * (uint32_t)battler, raw, 2);
  return raw[0] | raw[1] << 8;
}

static void bag_finish(bool reshow) {
  const int kind = bagKinds[bagJob.item], slot = kind == BAG_STAT ? bag_out_slot(bagJob.battler) : bagJob.slot;
  bool ok = true, used = game_call(game.cfg->fieldCheckBag, (uint32_t)bagJob.item, 1, 0, 0, &ok) == 1 && ok;
  const char *why = used ? NULL : pd_item_outcome_text(PD_ITEM_NONE_LEFT);
  if (used && kind >= BAG_STAT) {
    uint8_t raw[4];
    used = slot >= 0 && slot < PD_PARTY_SIZE && pd_lr_read_memory(core, game.cfg->playerParty + 100u * (uint32_t)slot, raw, 4);
    if (used && kind != BAG_STAT)
      used = ((uint32_t)raw[0] | (uint32_t)raw[1] << 8 | (uint32_t)raw[2] << 16 | (uint32_t)raw[3] << 24) == bagJob.personality;
    used = used && pd_items_effect(core, bagJob.item, slot, bagJob.move);
  }
  if (used && !bag_flute(bagJob.item)) game_call(game.cfg->fieldRemoveBag, (uint32_t)bagJob.item, 1, 0, 0, &ok);
  const int chosen = used ? bagJob.item : 0;
  const uint8_t id[2] = {(uint8_t)chosen, (uint8_t)(chosen >> 8)};
  const uint32_t next = ballFns.completeWhenChose | 1u;
  const uint8_t fn[4] = {(uint8_t)next, (uint8_t)(next >> 8), (uint8_t)(next >> 16), (uint8_t)(next >> 24)};
  pd_lr_write_memory(core, ballFns.itemIdVar, id, 2);
  pd_lr_write_memory(core, ballFns.controllerFuncs + 4u * (uint32_t)bagJob.battler, fn, 4);
  if (reshow) {
    if (bagFreeWindows) game_call(bagFreeWindows, 0, 0, 0, 0, &ok);
    game_call(bagReshow, 0, 0, 0, 0, &ok);
  } else {
    uint8_t fade = 0;
    pd_lr_read_memory(core, ballFns.paletteFade + (uint32_t)ballFns.paletteActiveOff, &fade, 1);
    fade &= (uint8_t)~ballFns.paletteActiveMask;
    pd_lr_write_memory(core, ballFns.paletteFade + (uint32_t)ballFns.paletteActiveOff, &fade, 1);
    game_call(ballFns.beginNormalPaletteFade, 0xFFFFFFFFu, 0, 0, 0, &ok);
  }
  if (why) notice(why);
  if (used && snap.isDouble && !snap.isMulti && bagJob.battler == 0) ui.battleSpent = true;
  bagJob.stage = BAG_LEAVING;
  bagJob.frames = 0;
}

static void bag_battle_tick(void) {
  const enum pd_battle_state st = pd_binput_state(&gameInput);
  if (!snap.inBattle || (st == PD_BATTLE_ACTION && !bagJob.stage && gameInput.battler != 2)) ui.battleSpent = false;
  if (!bagJob.stage) return;
  if (st == PD_BATTLE_NONE || ++bagJob.frames > BAG_TIMEOUT) {
    bag_drop();
    snapshot();
    return;
  }
  if (bagJob.stage == BAG_OPENING) {
    if (pd_binput_busy(&gameInput)) return;
    if (st == PD_BATTLE_ACTION) {
      pd_binput_action(&gameInput, PD_ACT_BAG);
      bagJob.stage = BAG_WATCHING;
      bagJob.frames = 0;
    } else if ((st == PD_BATTLE_MOVE || st == PD_BATTLE_TARGET) && bagJob.frames > 12 * bagJob.backs && bagJob.backs < 6) {
      bagJob.backs++;
      pd_binput_back(&gameInput);
    }
    return;
  }
  if (bagJob.stage == BAG_LEAVING) {
    if (st == PD_BATTLE_BAG_OPEN) return;
    bag_drop();
    snapshot();
    return;
  }
  uint8_t raw[16];
  int battler = -1;
  if (!pd_lr_read_memory(core, ballFns.controllerFuncs, raw, sizeof raw)) return;
  for (int i = 0; i < 4 && battler < 0; i++) {
    const uint32_t w = (uint32_t)raw[4 * i] | (uint32_t)raw[4 * i + 1] << 8 | (uint32_t)raw[4 * i + 2] << 16 | (uint32_t)raw[4 * i + 3] << 24;
    if (w == (ballFns.openBag | 1u)) battler = i;
  }
  if (battler < 0) {
    if (st == PD_BATTLE_BAG_OPEN) bag_drop();
    return;
  }
  bagJob.battler = battler;
  const int kind = bagKinds[bagJob.item];
  bool reshow = false;
  for (int i = 0; kind == BAG_MEDICINE && i < 4; i += 2)
    reshow |= (!i || snap.isDouble) && bag_out_slot(i) == bagJob.slot;
  if ((reshow && bag_fading()) || !pk_call_safe(core)) return;
  bag_finish(reshow);
}

static void bag_open_party(const struct pd_config *cfg, int item, bool busy) {
  const uint32_t callback = tm_main_callback(core, cfg);
  const enum tm_result r = tm_start(core, cfg, item, busy || (fieldFlags & PK_FIELD_LOCKED));
  if (r != TM_STARTED) {
    notice(tm_reason(r));
    return;
  }
  bagTm.stage = 1;
  bagTm.item = item;
  bagTm.callback = callback;
  bagTm.cfg = cfg;
  companion = false;
}

static void bag_ash_targets(void) {
  memset(&bagTargets, 0, sizeof bagTargets);
  bagTargets.count = snap.partyCount;
  for (int i = 0; i < snap.partyCount; i++) {
    const struct pd_mon *m = &snap.party[i];
    bagTargets.slots[i].personality = m->personality;
    bagTargets.slots[i].verdict = !m->egg && !m->hp && bag_dry_run(SACRED_ASH, i, 0) ? PD_SLOT_OK : PD_SLOT_NO_EFFECT;
  }
}

static bool bag_field_ready(int item, bool busy) {
  bool ok = true;
  if (busy || (fieldFlags & PK_FIELD_LOCKED) || field_locked(core, game.cfg)) notice(pd_item_outcome_text(PD_ITEM_NOT_NOW));
  else if (game_call(game.cfg->fieldCheckBag, (uint32_t)item, 1, 0, 0, &ok) != 1 || !ok) notice(pd_item_outcome_text(PD_ITEM_NONE_LEFT));
  else return true;
  return false;
}

static void bag_field_route(int item, bool busy) {
  bool ok = true;
  switch (bagRoutes[item]) {
  case ROUTE_SELECT:
    if (job != JOB_NONE) {
      notice(pd_item_outcome_text(PD_ITEM_NOT_NOW));
      return;
    }
    if (!bag_field_ready(item, busy)) return;
    bagSelect = item;
    companion = false;
    return;
  case ROUTE_PARTY:
    bagPartyCfg = *bagTmCfg;
    bagPartyCfg.tmFirst = bagPartyCfg.tmLast = item;
    bagPartyCfg.tmItemUseCbTmhm = bagPartyCbs[item];
    bag_open_party(&bagPartyCfg, item, busy);
    return;
  case ROUTE_FLUTE:
    if (!bag_field_ready(item, busy)) return;
    game_call(bagFluteCalls[0], bagFluteFlags[item == BLACK_FLUTE], 0, 0, 0, &ok);
    game_call(bagFluteCalls[1], bagFluteFlags[item != BLACK_FLUTE], 0, 0, 0, &ok);
    notice(pd_tr(item == BLACK_FLUTE ? "Fewer wild Pokémon will appear." : "More wild Pokémon will appear."));
    return;
  case ROUTE_ASH:
    if (!bag_field_ready(item, busy)) return;
    bag_ash_targets();
    bag_show_targets();
    ui.itemPicking = true;
    ui.itemCursor = ui.itemMoveSlot = -1;
    return;
  }
}

static void bag_ash_apply(bool busy) {
  bool used = false, ok = true;
  ui.itemPicking = false;
  if (!bag_field_ready(SACRED_ASH, busy)) return;
  bag_ash_targets();
  for (int i = 0; i < bagTargets.count; i++)
    if (bagTargets.slots[i].verdict == PD_SLOT_OK) used |= pd_items_effect(core, SACRED_ASH, i, 0);
  if (used) game_call(game.cfg->fieldRemoveBag, SACRED_ASH, 1, 0, 0, &ok);
  snapshot();
}

static void bag_field_pick(bool busy) {
  const int item = ui.itemId;
  if (ui.itemGive && bag_mail(item)) {
    bagPartyCfg = *bagTmCfg;
    bagPartyCfg.tmFirst = bagPartyCfg.tmLast = item;
    bagPartyCfg.tmShowParty = bagMailParty;
    bag_open_party(&bagPartyCfg, item, busy);
    return;
  }
  if (!ui.itemGive && item > 0 && item < BAG_ITEMS && bagRoutes[item]) {
    bag_field_route(item, busy);
    return;
  }
  for (int i = 0; i < 4 && !ui.itemGive; i++) {
    if (!game.cfg->repelItems[i] || game.cfg->repelItems[i] != item) continue;
    int steps = 0;
    const enum item_result r = repel_use(core, game.cfg, romData, romLen, item, busy, snap.inBattle, &steps);
    char text[48];
    snprintf(text, sizeof text, pd_tr("Used! It lasts %d steps."), steps);
    notice(r == ITEM_USED ? text : item_reason(r));
    if (r == ITEM_USED) snapshot();
    return;
  }
  if (!ui.itemGive && bagTmCfg && tm_teaches(bagTmCfg, item)) {
    bag_open_party(bagTmCfg, item, busy);
    return;
  }
  pd_items_targets(core, game.cfg, item, ui.itemGive, busy, &bagTargets);
  if (bagTargets.result != PD_ITEM_USED) notice(pd_item_outcome_text(bagTargets.result));
  else {
    bag_show_targets();
    ui.itemPicking = true;
    ui.itemCursor = ui.itemMoveSlot = -1;
  }
}

static void bag_field_apply(bool busy) {
  const int item = ui.itemId, slot = ui.itemSlot;
  int swapped = 0;
  if (!ui.itemGive && item == SACRED_ASH && bagRoutes[SACRED_ASH]) {
    bag_ash_apply(busy);
    return;
  }
  if (slot < 0 || slot >= bagTargets.count) return;
  const uint32_t who = bagTargets.slots[slot].personality;
  const enum pd_item_outcome r = ui.itemGive ? pd_items_give(core, game.cfg, item, slot, who, busy, &swapped)
                                             : pd_items_use(core, game.cfg, item, slot, who, ui.itemMove, busy);
  if (r != PD_ITEM_USED && r != PD_ITEM_GIVEN && r != PD_ITEM_NO_EFFECT) notice(pd_item_outcome_text(r));
  snapshot();
  if (r == PD_ITEM_USED) {
    pd_items_targets(core, game.cfg, item, false, busy, &bagTargets);
    ui.itemPicking = bagTargets.result == PD_ITEM_USED && bag_show_targets();
    ui.itemCursor = slot;
  }
}

static void bag_field_take(bool busy) {
  int held = 0;
  if (bagTakeSlot < 0 || bagTakeSlot >= snap.partyCount) return;
  const enum pd_item_outcome r = pd_items_take(core, game.cfg, bagTakeSlot, snap.party[bagTakeSlot].personality, busy, &held);
  if (r != PD_ITEM_TAKEN) notice(pd_item_outcome_text(r));
  snapshot();
}

static void bag_tick(void) {
  if (gi_on()) {
    gb_bag_tick();
    return;
  }
  if (!bagFieldOk) return;
  ui.battleBag = bagBattleOk;
  ui.battleItem = bag_busy();
  if (bagSelect && job == JOB_NONE) {
    job = JOB_BIKE;
    jobItem = bagSelect;
    jobFrames = 0;
    jobTries = SELECT_TRIES;
  }
  bagSelect = 0;
  if (!companion && !webLive && !dualOn) {
    bagAsk = 0;
    ui.itemPicking = false;
  }
  static int ropeFrames;
  if (snap.inBattle || ui.tab != PD_TAB_BAG) ropeFrames = ROPE_CHECK_FRAMES;
  if (bagRopeCheck && !snap.inBattle && ui.tab == PD_TAB_BAG && (companion || webLive || dualOn) &&
      ++ropeFrames >= ROPE_CHECK_FRAMES && pk_call_safe(core)) {
    bool ok = true;
    bagRopeOk = (game_call(bagRopeCheck, 0, 0, 0, 0, &ok) & 0xFF) == 1 && ok;
    ropeFrames = 0;
  }
  if (bagAsk && pk_call_safe(core)) {
    const int ask = bagAsk, item = ui.itemId, kind = item > 0 && item < BAG_ITEMS ? bagKinds[item] : 0;
    const bool field = !(fieldFlags & PK_FIELD_BATTLE) && (!wideSupported || pk_wide_scene() == PK_WIDE_SCENE_FIELD);
    bagAsk = 0;
    if (ask == 3) bag_field_take(!field || snap.inBattle);
    else if (!snap.inBattle && ask == 1) bag_field_pick(!field);
    else if (!snap.inBattle) bag_field_apply(!field);
    else if (!bag_order_ready()) notice(pd_item_outcome_text(PD_ITEM_NOT_NOW));
    else if (ask == 2) bag_order(item, ui.itemSlot, ui.itemMove);
    else if (kind < BAG_STAT || (kind == BAG_STAT && (snap.isDouble || bag_dry_run(item, bag_out_slot(0), 0)))) bag_order(item, -1, 0);
    else {
      memset(&bagTargets, 0, sizeof bagTargets);
      if (kind != BAG_STAT) bag_battle_targets(item);
      bag_show_targets();
      ui.itemPicking = true;
      ui.itemCursor = ui.itemMoveSlot = -1;
    }
  }
  if (bagTm.stage && !companion && ++bagTm.stage > TM_FADE_FRAMES && pk_call_safe(core)) {
    const bool left = tm_main_callback(core, bagTm.cfg) != bagTm.callback;
    bagTm.stage = 0;
    if (!tm_finish(core, bagTm.cfg, bagTm.item, left) && !left) notice(tm_reason(TM_FAILED));
  }
}
