enum { GBB_LIMIT = 1500, GBB_STEP = 6, GBB_AGAIN = 40, GBB_GONE = 16, GBB_RUSH = 12, GBB_RUSH_US = 6000, GBB_STUCK = 90, GBB_BITTER_BERRY = 0x53 };
enum { GBB_CURSOR = 0xED, GBB_ARROW = 0xEE };
enum gbb_screen { GBB_OTHER, GBB_ACTION, GBB_FIGHT, GBB_LIST, GBB_USE, GBB_PARTY, GBB_MOVES };

struct gbb_map {
  uint32_t menu2D, lastPocket, partyCursor, itemsCursor, itemsScroll, ballsCursor, ballsScroll, scroll, substatus3, battleType, tower;
};
static const struct gbb_map GBB_CRYSTAL = {0xCFA1, 0x1D0D6, 0x1D0D8, 0x1D0D9, 0x1D0DF, 0x1D0DB, 0x1D0E1, 0x1D0E4, 0xC66A, 0x1D230, 0xCFC0};
static const struct gbb_map GBB_GOLD = {0xCED8, 0xCFC8, 0xCFC9, 0xCFCA, 0xCFCF, 0xCFCC, 0xCFD1, 0xCFD4, 0xCB48, 0x1D119, 0};

static struct {
  bool on, opened, picked, out, refused, mon, ball, left;
  int item, slot, move, had, wait, frames, gone, stuck;
  uint8_t names[12];
} gbb;

static void gb_battle_drop(void) { memset(&gbb, 0, sizeof gbb); }
static bool gb_battle_busy(void) { return gbb.on; }

static const struct gbb_map *gbb_map(void) { return gi.map == &GI_CRYSTAL ? &GBB_CRYSTAL : &GBB_GOLD; }

static bool gbb_ball(int item) {
  return gi.one ? item >= 1 && item <= 4 : gi_pocket(gi.gb->numBalls, 12, item) > 0;
}
static bool gbb_confused(void) { return gi.two && (gi8(gbb_map()->substatus3) & 0x80); }
static bool gbb_clears_confusion(int item) { return gi.two && gi_kind(item) == GI_STATUS && gi_cures(item) == 0xFF; }

static bool gbb_open(void) {
  if (gi.one) return !gi8(gi.one->curOpponent + 1) && !gi8(gi.one->repelSteps + 0x50);
  const struct gbb_map *m = gbb_map();
  const int type = gi8(m->battleType);
  return gi.gb->menu2D == m->menu2D && !gi8(gi.map->link) && type != 3 && type != 6 && !(m->tower && gi8(m->tower));
}

static bool gbb_mon_item(int item) {
  const enum gi_kind k = gi_kind(item);
  return k >= GI_HP && k <= GI_ELIXIR;
}

static bool gbb_can_use(int item) {
  if (item <= 0 || item > 0xFE || !gbb_open()) return false;
  if (gbb_mon_item(item)) return true;
  if (gbb_ball(item) || item == (gi.one ? 0x33 : 0x25)) return !snap.isTrainer;
  if (gi.one) return GI_IN(item, 0x2E, 0x37, 0x3A, 0x41, 0x42, 0x43, 0x44, 0x49);
  const int active = gi8(gbb_map()->substatus3 + 1);
  if ((item == 0x21 && (active & 1)) || (item == 0x29 && (active & 2)) || (item == 0x2C && (active & 4))) return false;
  return GI_IN(item, 0x21, 0x29, 0x2C, 0x31, 0x33, 0x34, 0x35) || (item == GBB_BITTER_BERRY && gbb_confused());
}

static bool gb_bag_can_use(int item) { return snap.inBattle ? gbb_can_use(item) : gi_can_use(item); }
static bool gb_bag_can_give(int item) { return !snap.inBattle && gi_can_give(item); }

static bool gb_bag_can_take(int item) { return item > 0 && !snap.inBattle && !gi_mail(item); }
static bool gb_bag_takes(void) { return gi.two != NULL; }

static int gbb_tile(int row, int col) {
  return row >= 0 && row < 18 && col >= 0 && col < 20 ? gi8(gi.gb->tileMap + (uint32_t)(row * 20 + col)) : 0;
}

static enum gbb_screen gbb_look(int *at) {
  int cursor = 0;
  const enum pd_battle_state st = pd_gb_battle_menu(gi.gb, pd_lr_read_memory, core, &cursor);
  if (st == PD_BATTLE_ACTION) return GBB_ACTION;
  if (st == PD_BATTLE_MOVE) return GBB_FIGHT;
  if (gi.one) {
    const uint32_t m = gi.gb->topMenuItemY;
    const int top = gi8(m), x = gi8(m + 1), item = gi8(m + 2), max = gi8(m + 4);
    if (top == 4 && x == 5 && gi8(gi.one->whichPokemon + 2) == 3 && gbb_tile(top + 2 * item, x) == GBB_CURSOR) {
      *at = item + gi8(0xCC36);
      return GBB_LIST;
    }
    if (top == 1 && !x && max == gi8(gi.gb->partyCount) - 1 && gbb_tile(top + 2 * item, x) == GBB_CURSOR) {
      *at = item;
      return GBB_PARTY;
    }
    if (top == 7 && x == 5 && item && gbb_tile(top + item, x) == GBB_CURSOR) {
      *at = item - 1;
      return GBB_MOVES;
    }
    return GBB_OTHER;
  }
  const uint32_t m = gi.gb->menu2D;
  const int top = gi8(m), left = gi8(m + 1), rows = gi8(m + 2), cols = gi8(m + 3), step = gi8(m + 6) >> 4, y = gi8(gi.gb->menuCursor);
  if (cols != 1 || y < 1 || y > rows || gbb_tile(top + (y - 1) * step, left) != GBB_CURSOR) return GBB_OTHER;
  *at = y - 1;
  if (top == 2 && left == 7 && step == 2) {
    *at += gi8(gbb_map()->scroll);
    return GBB_LIST;
  }
  if (top == 8 && (left == 1 || left == 14) && rows == 2) return GBB_USE;
  if (top == 1 && !left && rows == gi8(gi.gb->partyCount) + 1) return GBB_PARTY;
  if (top == 9 && left == 5 && step == 1) return GBB_MOVES;
  return GBB_OTHER;
}

static void gbb_names(uint8_t out[12]) { pd_lr_read_memory(core, gi.gb->tileMap + (gi.one && !gbb.mon ? 86 : 6), out, 12); }

static int gbb_place(int item) {
  if (gi.one) return gi_bag_slot(item);
  const uint32_t at = gbb_ball(item) ? gi.gb->numBalls : gi.gb->numItems;
  const int n = gi8(at);
  for (int i = 0; i < n && i < 20; i++)
    if (gi8(at + 1 + 2 * (uint32_t)i) == item) return i;
  return -1;
}

static void gbb_seed(void) {
  const int at = gbb_place(gbb.item);
  if (gi.one) {
    const int row = at < 2 ? at : 2;
    gi_put(0xCC2C, row);
    gi_put(0xCC36, at - row);
    if (gbb.slot >= 0) gi_put(0xCC2B, gbb.slot);
    return;
  }
  const struct gbb_map *m = gbb_map();
  const bool ball = gbb_ball(gbb.item);
  const int row = at < 3 ? at : 3;
  gi_put(m->lastPocket, ball);
  gi_put(ball ? m->ballsCursor : m->itemsCursor, row + 1);
  gi_put(ball ? m->ballsScroll : m->itemsScroll, at - row);
  if (gbb.slot >= 0) gi_put(m->partyCursor, gbb.slot + 1);
}

static void gbb_press(int key) {
  if (pd_binput_tap(&gameInput, key)) gbb.wait = key == PD_KEY_A || key == PD_KEY_B ? GBB_AGAIN : GBB_STEP;
}
static bool gbb_steer(int at, int want) {
  if (at == want) return true;
  gbb_press(want > at ? PD_KEY_DOWN : PD_KEY_UP);
  return false;
}

static void gbb_end(bool played) {
  const bool refused = gbb.refused;
  gb_battle_drop();
  if (played) companion = false;
  else notice(pd_item_outcome_text(refused ? PD_ITEM_NO_EFFECT : PD_ITEM_NOT_NOW));
  snapshot();
}

static void gbb_text(void) {
  uint8_t names[12];
  gbb_names(names);
  gbb.left = true;
  if (gbb.ball || memcmp(names, gbb.names, sizeof names)) {
    if (++gbb.gone >= GBB_GONE) gbb_end(true);
    return;
  }
  gbb.gone = 0;
  gbb.stuck++;
  if (gbb.wait) return;
  if (gbb_tile(16, 18) == GBB_ARROW || gbb_tile(17, 18) == GBB_ARROW || gbb.stuck > GBB_STUCK) {
    gbb_press(PD_KEY_B);
    gbb.stuck = 0;
  }
}

static void gbb_tick(void) {
  if (!gbb.on) return;
  if (!snap.inBattle || !gi8(gi.gb->battleMode) || ++gbb.frames > GBB_LIMIT) {
    if (gbb.opened) companion = false;
    gb_battle_drop();
    snapshot();
    return;
  }
  if (gbb.wait) gbb.wait--;
  if (pd_binput_busy(&gameInput)) return;
  int at = 0;
  const enum gbb_screen on = gbb_look(&at);
  if (on != GBB_OTHER) gbb.gone = gbb.stuck = 0;
  if (on == (gbb.mon ? GBB_PARTY : gi.one ? GBB_LIST : GBB_USE)) gbb_names(gbb.names);
  if (gbb.picked && gbb.left && (on == GBB_LIST || on == GBB_USE)) gbb.out = gbb.refused = true;
  if (on == GBB_OTHER) {
    if (gbb.picked && !gbb.out) gbb_text();
    return;
  }
  if (on == GBB_ACTION) {
    if (!gbb.opened) {
      gbb_seed();
      pd_binput_action(&gameInput, PD_ACT_BAG);
      gbb.opened = true;
      gbb.wait = GBB_AGAIN;
    } else if (gbb.out || gbb.picked || !gbb.wait) gbb_end(gbb.picked && !gbb.out);
    return;
  }
  if (gbb.wait) return;
  if (on == GBB_FIGHT || gbb.out) {
    gbb_press(PD_KEY_B);
    return;
  }
  if (gi.two && on != GBB_LIST && gi8(gi.two->curItem) != gbb.item) {
    gbb.out = true;
    return;
  }
  const int place = on == GBB_LIST ? gbb_place(gbb.item) : on == GBB_PARTY ? gbb.slot : on == GBB_MOVES ? gbb.move : 0;
  if (place < 0) gbb.out = true;
  else if (gbb_steer(at, place)) {
    gbb_press(PD_KEY_A);
    gbb.picked = on == GBB_MOVES || (on == GBB_PARTY && gbb.move < 0) || (!gbb.mon && on == (gi.one ? GBB_LIST : GBB_USE));
  }
}

static int64_t gbb_now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void gbb_rush(void) {
  static int16_t sound[2 * 1024];
  const int64_t from = gbb_now();
  for (int i = 0; gbb.on && i < GBB_RUSH && gbb_now() - from < GBB_RUSH_US; i++) {
    bool alone = false;
    core->setKeys(core, pd_binput_tick(&gameInput, &alone));
    core->runFrame(core);
    while (gbSound.left && pk_gb_audio_read(&gbSound, sound, 1024) > 0) {}
    gbb_tick();
  }
}

static bool gbb_ready(void) {
  const enum pd_battle_state st = pd_binput_state(&gameInput);
  return battleInputOn && !gbb.on && !pd_binput_busy(&gameInput) && (st == PD_BATTLE_ACTION || st == PD_BATTLE_MOVE);
}

static void gbb_order(int item, int slot, int move) {
  gb_battle_drop();
  gbb.on = true;
  gbb.item = item;
  gbb.slot = slot;
  gbb.move = move;
  gbb.mon = slot >= 0;
  gbb.ball = gbb_ball(item);
  gbb.had = gi_quantity(item);
  ui.itemPicking = false;
  ui.itemMoveSlot = -1;
  pd_ui_battle_item(&ui, &snap);
}

static void gbb_ask(int ask, int item) {
  if (!gbb_ready() || !gbb_can_use(item)) {
    notice(pd_item_outcome_text(PD_ITEM_NOT_NOW));
    return;
  }
  if (!gi_quantity(item)) {
    notice(pd_item_outcome_text(PD_ITEM_NONE_LEFT));
    return;
  }
  if (ask == 1 && !gbb_mon_item(item)) {
    gbb_order(item, -1, -1);
    return;
  }
  if (ask == 1) {
    gi_targets(item, false, &bagTargets);
    const int out = gi8(gi.gb->outSlot);
    if (gbb_confused() && gbb_clears_confusion(item) && out < bagTargets.count) bagTargets.slots[out].verdict = PD_SLOT_OK;
    ui.itemForget = 0;
    bag_show_targets();
    ui.itemPicking = true;
    ui.itemCursor = ui.itemMoveSlot = -1;
    return;
  }
  const int slot = ui.itemSlot;
  if (slot < 0 || slot >= bagTargets.count || bagTargets.slots[slot].verdict != PD_SLOT_OK) return;
  const bool pick = gi_kind(item) == GI_ETHER;
  if (pick && (ui.itemMove < 0 || ui.itemMove > 3 || !bagTargets.slots[slot].moves[ui.itemMove])) return;
  gbb_order(item, slot, pick ? ui.itemMove : -1);
}

static void gb_bag_tick(void) {
  ui.battleBag = snap.inBattle && gbb_open();
  ui.battleItem = gbb.on;
  gbb_tick();
  gbb_rush();
  if (!companion && !webLive && !dualOn) {
    bagAsk = 0;
    ui.itemPicking = false;
  }
  if (!bagAsk) return;
  const int ask = bagAsk;
  bagAsk = 0;
  if (ask == 3) gi_take(bagTakeSlot);
  else if (snap.inBattle) gbb_ask(ask, ui.itemId);
  else if (ask == 1) gi_pick(ui.itemId, ui.itemGive);
  else gi_apply(ui.itemId, ui.itemGive, ui.itemSlot, ui.itemMove);
}
