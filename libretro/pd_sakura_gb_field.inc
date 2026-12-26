#include "../3ds/core/pd_gb_items_gen.h"
#include "pk_gb_field.h"

enum { GI_PARTY = 6, GI_G1_MON = 44, GI_G2_MON = 48, GI_G1_BAG = 20, GI_TRIES = 6, GI_LONG_TRIES = 12, GI_WAIT_FRAMES = 48 };
enum { GI_G1_ROUTINE = 0xDF1A, GI_G2_RET = 0x0015, GI_G2_FARCALL = 0x0008, GI_ALL = 0xFF };
enum { GI_G1_CANDY = 0x28, GI_G1_PP_UP = 0x4F, GI_G1_BIKE = 0x06, GI_G1_ROPE = 0x1D, GI_G1_FULL_RESTORE = 0x10, GI_G1_REVIVE = 0x35 };
enum { GI_G2_CANDY = 0x20, GI_G2_PP_UP = 0x3E, GI_G2_BIKE = 0x07, GI_G2_ROPE = 0x13, GI_G2_FULL_RESTORE = 0x0E, GI_G2_REVIVE = 0x27 };
enum { GI_G2_HEAL_POWDER = 0x7B, GI_G2_REVIVAL_HERB = 0x7C, GI_G2_EGG = 0xFD, GI_G2_LAST_SPECIES = 0xFB, GI_G2_TMS = 57 };

enum gi_kind {
  GI_NOTHING, GI_HP, GI_STATUS, GI_RESTORE, GI_REVIVES, GI_ETHER, GI_ELIXIR, GI_PP_UP, GI_VITAMIN, GI_LEVEL, GI_TM,
  GI_REPEL, GI_BIKE, GI_ROD, GI_GAME, GI_FIELD, GI_ROPE,
};

struct gi_map {
  uint32_t queue, script, events, flags2, link, environment, digWarp;
};
static const struct gi_map GI_CRYSTAL = {0x1D45C, 0x1D438, 0x1D433, 0x1D84D, 0xC2DC, 0x1D19A, 0x1DCA9};
static const struct gi_map GI_GOLD = {0x1D183, 0x1D15F, 0x1D15A, 0x1D572, 0x1D042, 0x1D083, 0x1D9F2};

static struct {
  const struct pd_gb1_items *one;
  const struct pd_gb2_items *two;
  const struct gi_map *map;
  const struct pd_gb_config *gb;
  uint8_t party[GI_PARTY * GI_G2_MON], species[GI_PARTY + 1];
  int count, forgetMove;
  void *undo;
} gi;

struct gi_code {
  uint8_t bytes[192];
  int len;
};

static bool gi_on(void) { return gi.one || gi.two; }

static int gi8(uint32_t at) {
  uint8_t v = 0;
  return pd_lr_read_memory(core, at, &v, 1) ? v : 0;
}
static void gi_put(uint32_t at, int v) {
  const uint8_t b = (uint8_t)v;
  pk_gb_write(core, at, &b, 1);
}
static int gi_rom8(uint32_t off) { return off < romLen ? romData[off] : 0; }
static int gi_rom16(uint32_t off) { return gi_rom8(off) | gi_rom8(off + 1) << 8; }
static uint32_t gi_off(int bank, int addr) { return bank ? (uint32_t)(bank * 0x4000 + addr - 0x4000) : (uint32_t)addr; }

static int gi_hex(const char *s) {
  int v = 0;
  for (int i = 0; i < 2; i++) v = v << 4 | (s[i] <= '9' ? s[i] - '0' : s[i] - 'a' + 10);
  return v;
}

static bool gi_matches(const uint8_t *rom, size_t len, const struct pd_gb_item_code *code) {
  for (; code->hex; code++) {
    const size_t n = strlen(code->hex) / 2;
    if (code->at > len || n > len - code->at) return false;
    for (size_t i = 0; i < n; i++)
      if (code->hex[2 * i] != '?' && rom[code->at + i] != gi_hex(code->hex + 2 * i)) return false;
  }
  return true;
}

static void gi_setup(const uint8_t *rom, size_t len) {
  free(gi.undo);
  memset(&gi, 0, sizeof gi);
  const struct pd_gb_config *gb = game.cfg ? game.cfg->gb : NULL;
  if (!gb || PD_BE_IS_GBA() || gb->polished || game.blocked) return;
  for (int i = 0; gb->gen == 1 && !gi.one && i < pd_gb1_items_count; i++)
    if (pd_gb1_items[i].partyCount == gb->partyCount && pd_gb1_items[i].numBagItems == gb->numItems && gi_matches(rom, len, pd_gb1_items[i].code))
      gi.one = &pd_gb1_items[i];
  for (int i = 0; gb->gen == 2 && !gi.two && i < pd_gb2_items_count; i++)
    if (gi_matches(rom, len, pd_gb2_items[i].code)) gi.two = &pd_gb2_items[i];
  if (!gi_on()) return;
  gi.gb = gb;
  gi.map = gi.two && gi.two->queuedScript >= 0x10000 ? &GI_CRYSTAL : &GI_GOLD;
}

static bool gi_call(uint32_t fn, int a, int b, uint32_t hl) {
  const uint32_t at = gi.one ? gi.one->at : gi.two->at;
  return pk_gb_call_at(core, at, (uint16_t)fn, (uint8_t)a, (uint8_t)b, (uint16_t)hl, at > 0xFFFF ? 4 : 2);
}
static bool gi_settle(int tries) {
  while (tries-- > 0)
    if (gi_call(gi.one ? gi.one->ret : GI_G2_RET, 0, 0, 0)) return true;
  return false;
}

static bool gi_free(void) {
  if (gi8(gi.gb->battleMode)) return false;
  if (gi.one) {
    const struct pd_gb1_items *t = gi.one;
    return !(gi8(t->curMapTileset) & 0x80) && gi8(t->curMapTileset + 1) && gi8(t->curMapTileset + 2) && !gi8(t->fontLoaded + 1) &&
           !(gi8(t->fontLoaded) & 1) && !gi8(0xCD6B) && !(gi8(t->statusFlags5) & 0xA0) && !(gi8(t->statusFlags6) & 0x1C);
  }
  return gi8(gi.map->events - 1) == 2 && !gi8(gi.map->events) && !gi8(gi.map->script) && !gi8(gi.map->queue) &&
         !(gi8(gi.map->flags2) & 4) && !gi8(gi.map->link);
}

static bool gi_begin(void) {
  gi.undo = malloc(core->stateSize(core));
  if (!gi.undo || !core->saveState(core, gi.undo)) {
    free(gi.undo);
    gi.undo = NULL;
    return false;
  }
  core->setKeys(core, 0);
  for (int i = 0; i < GI_WAIT_FRAMES && !gi_free(); i++) core->runFrame(core);
  return gi_free() && gi_settle(1);
}
static void gi_end(bool keep) {
  if (gi.undo && !keep) core->loadState(core, gi.undo);
  free(gi.undo);
  gi.undo = NULL;
}

static bool gi_in(int item, const uint8_t *list, int n) {
  for (int i = 0; i < n; i++)
    if (list[i] == item) return true;
  return false;
}
#define GI_IN(item, ...) gi_in(item, (const uint8_t[]){__VA_ARGS__}, (int)sizeof((const uint8_t[]){__VA_ARGS__}))

static int gi_tm(int item) {
  if (gi.one) return item >= 0xC9 && item < 0xC9 + 50 ? item - 0xC9 : item >= 0xC4 && item < 0xC9 ? 50 + item - 0xC4 : -1;
  if (item < 0xBF || item > 0xF9 || item == 0xC3 || item == 0xDC) return -1;
  return item - 0xBF - (item > 0xC3) - (item > 0xDC);
}

static enum gi_kind gi_kind(int item) {
  if (item <= 0 || item > 0xFE) return GI_NOTHING;
  if (gi_tm(item) >= 0) return GI_TM;
  if (gi.one) {
    if (GI_IN(item, 0x11, 0x12, 0x13, 0x14, 0x3C, 0x3D, 0x3E)) return GI_HP;
    if (GI_IN(item, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x34)) return GI_STATUS;
    if (GI_IN(item, 0x35, 0x36)) return GI_REVIVES;
    if (GI_IN(item, 0x50, 0x51)) return GI_ETHER;
    if (GI_IN(item, 0x52, 0x53)) return GI_ELIXIR;
    if (GI_IN(item, 0x1E, 0x38, 0x39)) return GI_REPEL;
    if (GI_IN(item, 0x0A, 0x20, 0x21, 0x22, 0x2F, 0x23, 0x24, 0x25, 0x26, 0x27, GI_G1_CANDY)) return GI_LEVEL;
    if (GI_IN(item, 0x4C, 0x4D, 0x4E)) return GI_ROD;
    return item == GI_G1_FULL_RESTORE ? GI_RESTORE : item == GI_G1_PP_UP ? GI_PP_UP : item == GI_G1_BIKE ? GI_BIKE : item == GI_G1_ROPE ? GI_ROPE : GI_NOTHING;
  }
  if (GI_IN(item, 0x0F, 0x10, 0x11, 0x12, 0x2E, 0x2F, 0x30, 0x48, 0xAD, 0xAE, 0x72, 0x8B, 0x79, 0x7A)) return GI_HP;
  if (GI_IN(item, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x26, 0x4A, 0x4E, 0x4F, 0x50, 0x54, 0x6D, GI_G2_HEAL_POWDER)) return GI_STATUS;
  if (GI_IN(item, GI_G2_REVIVE, 0x28, GI_G2_REVIVAL_HERB)) return GI_REVIVES;
  if (GI_IN(item, 0x3F, 0x40, 0x96)) return GI_ETHER;
  if (GI_IN(item, 0x41, 0x15)) return GI_ELIXIR;
  if (GI_IN(item, 0x14, 0x2A, 0x2B)) return GI_REPEL;
  if (GI_IN(item, 0x1A, 0x1B, 0x1C, 0x1D, 0x1F)) return GI_VITAMIN;
  if (GI_IN(item, 0x08, 0x16, 0x17, 0x18, 0x22, 0xA9, GI_G2_CANDY)) return GI_LEVEL;
  if (GI_IN(item, 0x3A, 0x3B, 0x3D)) return GI_ROD;
  if (GI_IN(item, 0x36, 0x74)) return GI_GAME;
  if (GI_IN(item, 0x9C, 0x37, 0xAF, 0x7F, 0x85)) return GI_FIELD;
  return item == GI_G2_FULL_RESTORE ? GI_RESTORE : item == GI_G2_PP_UP ? GI_PP_UP : item == GI_G2_BIKE ? GI_BIKE : item == GI_G2_ROPE ? GI_ROPE : GI_NOTHING;
}

static bool gi_picks_mon(int item) {
  const enum gi_kind k = gi_kind(item);
  return k >= GI_HP && k <= GI_TM;
}

static int gi_repel_steps(int item) {
  if (gi.one) return item == 0x1E ? 100 : item == 0x38 ? 200 : 250;
  return item == 0x14 ? 100 : item == 0x2A ? 200 : 250;
}

static bool gi_rope_works(void) {
  if (gi.one) return GI_IN(gi8(gi.one->curMapTileset), 3, 15, 17, 22, 16) && gi8(gi.one->curMap) != 0xF7;
  const int env = gi8(gi.map->environment);
  return (env == 4 || env == 7) && gi8(gi.map->digWarp) && gi8(gi.map->digWarp + 1) && gi8(gi.map->digWarp + 2);
}

static bool gi_can_use(int item) {
  const enum gi_kind k = gi_kind(item);
  return k != GI_NOTHING && (k != GI_ROPE || gi_rope_works());
}

static bool gi_mail(int item) { return item == 0x9E || (item >= 0xB5 && item <= 0xBD); }
static bool gi_can_give(int item) {
  if (!gi.two || item <= 0 || item > 0xFE || gi_mail(item) || gi_tm(item) >= 0) return false;
  for (int p = 0; p < PD_POCKET_COUNT; p++)
    for (int i = 0; p != PD_POCKET_KEY && p != PD_POCKET_TMHM && i < snap.bag[p].count; i++)
      if (snap.bag[p].items[i].id == item) return true;
  return false;
}

static int gi_pocket(uint32_t at, int max, int item) {
  int n = gi8(at), sum = 0;
  if (n > max) n = max;
  for (int i = 0; i < n; i++)
    if (gi8(at + 1 + 2 * (uint32_t)i) == item) sum += gi8(at + 2 + 2 * (uint32_t)i);
  return sum;
}
static int gi_bag_slot(int item) {
  int n = gi8(gi.one->numBagItems);
  if (n > GI_G1_BAG) n = GI_G1_BAG;
  for (int i = 0; i < n; i++)
    if (gi8(gi.one->numBagItems + 1 + 2 * (uint32_t)i) == item && gi8(gi.one->numBagItems + 2 + 2 * (uint32_t)i)) return i;
  return -1;
}
static int gi_quantity(int item) {
  if (gi.one) return gi_pocket(gi.one->numBagItems, GI_G1_BAG, item);
  const int tm = gi_tm(item);
  if (tm >= 0) return gi8(gi.gb->tmsHms + (uint32_t)tm);
  int keys = gi8(gi.gb->numKeyItems), key = 0;
  if (keys > 25) keys = 25;
  for (int i = 0; i < keys; i++) key += gi8(gi.gb->numKeyItems + 1 + (uint32_t)i) == item;
  return key + gi_pocket(gi.gb->numItems, 20, item) + gi_pocket(gi.gb->numBalls, 12, item);
}

static int gi_stride(void) { return gi.one ? GI_G1_MON : GI_G2_MON; }
static uint32_t gi_mon_at(int slot) { return gi.gb->partyMons + (uint32_t)(slot * gi_stride()); }
static const uint8_t *gi_mon(int slot) { return gi.party + slot * gi_stride(); }

static void gi_party_read(void) {
  memset(gi.party, 0, sizeof gi.party);
  gi.count = gi8(gi.gb->partyCount);
  if (gi.count > GI_PARTY) gi.count = 0;
  pd_lr_read_memory(core, gi.gb->partyCount + 1, gi.species, GI_PARTY);
  pd_lr_read_memory(core, gi.gb->partyMons, gi.party, (size_t)(GI_PARTY * gi_stride()));
}

static int gi_moves_at(void) { return gi.one ? 8 : 2; }
static int gi_pp_at(void) { return gi.one ? 0x1D : 0x17; }
static int gi_status_at(void) { return gi.one ? 4 : 0x20; }
static int gi_hp(const uint8_t *m) { return gi.one ? m[1] << 8 | m[2] : m[0x22] << 8 | m[0x23]; }
static int gi_max_hp(const uint8_t *m) { return m[gi.one ? 0x22 : 0x24] << 8 | m[gi.one ? 0x23 : 0x25]; }

static int gi_base_pp(int move) {
  if (!move) return 0;
  return gi.one ? gi_rom8(0x38000u + (uint32_t)(move - 1) * 6 + 5) : gi_rom8(gi.two->moves + (uint32_t)(move - 1) * 7 + 5);
}
static int gi_pp_step(int move) {
  const int step = gi_base_pp(move) / 5;
  return step < 7 ? step : 7;
}
static int gi_max_pp(int move, int pp) { return gi_base_pp(move) + (pp >> 6) * gi_pp_step(move); }

static bool gi_pp_low(const uint8_t *m, int i) {
  const int move = m[gi_moves_at() + i], pp = m[gi_pp_at() + i];
  return move && (pp & 0x3F) < gi_max_pp(move, pp);
}
static bool gi_pp_raises(const uint8_t *m, int i) {
  const int move = m[gi_moves_at() + i];
  return move && (gi.one || move != 0xA6) && m[gi_pp_at() + i] < 0xC0;
}

static int gi_tm_move(int tm) { return gi_rom8((gi.one ? gi.one->technicalMachines : gi.two->tmTmHmMoves) + (uint32_t)tm); }

static bool gi_learns(int species, int tm) {
  uint32_t bits;
  if (gi.one) {
    const int dex = species ? gi_rom8(gi.one->pokedexOrder + (uint32_t)species - 1) : 0;
    if (dex < 1 || dex > 151) return false;
    bits = (dex == 151 && gi.one->mewBaseStats ? gi.one->mewBaseStats : gi.one->baseStats + (uint32_t)(dex - 1) * 28) + 20;
  } else {
    if (species < 1 || species > GI_G2_LAST_SPECIES) return false;
    bits = gi.two->tmBaseData + (uint32_t)(species - 1) * 32 + 0x18;
  }
  return gi_rom8(bits + (uint32_t)tm / 8) >> (tm % 8) & 1;
}
static bool gi_knows(const uint8_t *m, int move) { return !move || memchr(m + gi_moves_at(), move, 4) != NULL; }
static bool gi_is_hm(int move) {
  for (int tm = 50; tm < (gi.one ? 55 : GI_G2_TMS); tm++)
    if (gi_tm_move(tm) == move) return true;
  return false;
}

static bool gi_starter(int slot) {
  uint8_t a[5], b[5];
  if (!gi.one || !gi.one->pikaSpawnState || gi_mon(slot)[0] != 0x54) return false;
  pd_lr_read_memory(core, gi.one->pikaPlayerId, a, 2);
  if (memcmp(gi_mon(slot) + 12, a, 2)) return false;
  pd_lr_read_memory(core, gi.gb->partyMons + GI_PARTY * GI_G1_MON + (uint32_t)slot * 11, a, 5);
  pd_lr_read_memory(core, gi.one->pikaPlayerName, b, 5);
  return !memcmp(a, b, 5);
}
static void gi_starter_mood(int which) {
  const struct pd_gb1_items *t = gi.one;
  const int now = gi8(t->pikaHappiness), to = gi_rom8(t->pikaMoods + (uint32_t)which - 1);
  const int d = gi_rom8(t->pikaHappinessTable + (uint32_t)(which - 1) * 3 + (now < 100 ? 0 : now < 200 ? 1 : 2)), sum = now + d;
  int mood = gi8(t->pikaMood);
  if (to > 0x80 && mood < to && !gi8(t->pikaEmotionModifier)) mood = to;
  if (to < 0x80 && mood >= to) mood = to;
  gi_put(t->pikaHappiness, d < 100 ? (sum > 0xFF ? 0xFF : sum) : sum > 0xFF ? sum - 0x100 : 0);
  gi_put(t->pikaMood, mood);
}

static bool gi_evolves(int species, int level, int item) {
  if (species < 1 || (gi.two && species > GI_G2_LAST_SPECIES)) return false;
  const int bank = gi.one ? 0x0E : 0x10;
  const int ptr = gi_rom16((gi.one ? gi.one->evosMoves : gi.two->partyEvosAttacksPointers) + (uint32_t)(species - 1) * 2);
  if (ptr < 0x4000 || ptr > 0x7FFF) return false;
  uint32_t at = gi_off(bank, ptr);
  for (int i = 0; i < 8; i++) {
    const int kind = gi_rom8(at);
    if (!kind) return false;
    if (kind == 2 && gi_rom8(at + 1) == item && (gi.two || level >= gi_rom8(at + 2))) return true;
    at += (gi.one && kind == 2) || (gi.two && kind == 5) ? 4 : 3;
  }
  return false;
}

static int gi_table(uint32_t table, int item, int at) {
  for (uint32_t e = table; e < table + 96 && gi_rom8(e) != 0xFF; e += 3)
    if (gi_rom8(e) == item) return at == 1 ? gi_rom16(e + 1) : gi_rom8(e + 2);
  return 0;
}
static int gi_heals(int item) {
  if (gi.two) return gi_table(gi.two->healingHp, item, 1);
  return item == 0x12 ? 200 : item == 0x13 || item == 0x3C ? 50 : item == 0x14 ? 20 : item == 0x3D ? 60 : item == 0x3E ? 80 : 999;
}
static int gi_cures(int item) {
  if (gi.two) return gi_table(gi.two->statusHealing, item, 2);
  return item == 0x0B ? 0x08 : item == 0x0C ? 0x10 : item == 0x0D ? 0x20 : item == 0x0E ? 0x07 : item == 0x0F ? 0x40 : 0xFF;
}
static int gi_restores(int item) {
  if (gi.one) return item == 0x50 || item == 0x52 ? 10 : GI_ALL;
  return item == 0x3F || item == 0x41 ? 10 : item == 0x96 ? 5 : GI_ALL;
}
static int gi_vitamin_at(int item) { return 0x0B + (item == 0x1F ? 8 : (item - 0x1A) * 2); }

static enum pd_slot_verdict gi_verdict(int slot, int item) {
  const uint8_t *m = gi_mon(slot);
  const int species = gi.species[slot], hp = gi_hp(m), max = gi_max_hp(m), status = m[gi_status_at()];
  bool ok = false;
  if (gi.two && species == GI_G2_EGG) return PD_SLOT_EGG;
  switch (gi_kind(item)) {
  case GI_HP: ok = hp && hp < max; break;
  case GI_RESTORE: ok = hp && (hp < max || status); break;
  case GI_STATUS: ok = hp && (status & gi_cures(item)); break;
  case GI_REVIVES: ok = !hp; break;
  case GI_ETHER:
  case GI_ELIXIR:
    for (int i = 0; i < 4; i++) ok |= gi_pp_low(m, i);
    break;
  case GI_PP_UP:
    for (int i = 0; i < 4; i++) ok |= gi_pp_raises(m, i);
    break;
  case GI_VITAMIN: ok = m[gi_vitamin_at(item)] < 100; break;
  case GI_TM: ok = gi_learns(species, gi_tm(item)) && !gi_knows(m, gi_tm_move(gi_tm(item))); break;
  case GI_LEVEL:
    if (gi.one && item >= 0x23 && item <= 0x27) ok = m[0x11 + 2 * (item - 0x23)] < 100;
    else if (item == (gi.one ? GI_G1_CANDY : GI_G2_CANDY)) ok = m[gi.one ? 0x21 : 0x1F] < 100;
    else ok = gi_evolves(species, m[gi.one ? 0x21 : 0x1F], item) && !gi_starter(slot) && (gi.one || m[1] != 0x70);
    break;
  default: break;
  }
  return ok ? PD_SLOT_OK : PD_SLOT_NO_EFFECT;
}

static void gi_targets(int item, bool give, struct pd_party_targets *out) {
  memset(out, 0, sizeof *out);
  gi_party_read();
  const enum gi_kind k = gi_kind(item);
  gi.forgetMove = 0;
  out->count = gi.count;
  for (int i = 0; i < gi.count; i++) {
    struct pd_party_target *t = &out->slots[i];
    const uint8_t *m = gi_mon(i);
    t->heldItem = gi.two ? m[1] : 0;
    if (give) {
      t->verdict = gi.species[i] == GI_G2_EGG ? PD_SLOT_EGG : gi_mail(m[1]) ? PD_SLOT_HOLDS_MAIL : m[1] == item ? PD_SLOT_HOLDS_IT : PD_SLOT_OK;
      continue;
    }
    t->verdict = gi_verdict(i, item);
    if (t->verdict != PD_SLOT_OK) continue;
    bool full = k == GI_TM;
    for (int j = 0; j < 4; j++) full = full && m[gi_moves_at() + j];
    for (int j = 0; j < 4; j++)
      t->moves[j] = k == GI_ETHER ? gi_pp_low(m, j) : k == GI_PP_UP ? gi_pp_raises(m, j) : full && !gi_is_hm(m[gi_moves_at() + j]);
    if (!full) continue;
    gi.forgetMove = gi_tm_move(gi_tm(item));
    if (!t->moves[0] && !t->moves[1] && !t->moves[2] && !t->moves[3]) t->verdict = PD_SLOT_NO_EFFECT;
  }
  out->result = PD_ITEM_USED;
}

static void gi_b(struct gi_code *c, int v) {
  if (c->len < (int)sizeof c->bytes) c->bytes[c->len++] = (uint8_t)v;
}
static void gi_w(struct gi_code *c, uint32_t v) {
  gi_b(c, (int)(v & 0xFF));
  gi_b(c, (int)(v >> 8 & 0xFF));
}
static void gi_op(struct gi_code *c, int op, uint32_t v) {
  gi_b(c, op);
  gi_w(c, v);
}
static void gi_set(struct gi_code *c, uint32_t at, int v) {
  gi_b(c, 0x3E);
  gi_b(c, v);
  gi_op(c, 0xEA, at);
}
static void gi_far1(struct gi_code *c, int bank, uint32_t fn) {
  if (bank) {
    gi_b(c, 0x06);
    gi_b(c, bank);
    gi_op(c, 0x21, fn);
    gi_op(c, 0xCD, gi.one->bankswitch);
  } else {
    gi_op(c, 0xCD, fn);
  }
}
static void gi_far2(struct gi_code *c, int bank, uint32_t fn) {
  gi_b(c, 0x3E);
  gi_b(c, bank);
  gi_op(c, 0x21, fn);
  gi_b(c, 0xCF);
}

static void gi_name_one(int item) {
  uint8_t b[20];
  int n = 0;
  for (const char *p = pd_item_name(&game, item); *p && n < (int)sizeof b - 1; p++) {
    if (*p >= 'A' && *p <= 'Z') b[n++] = (uint8_t)(0x80 + *p - 'A');
    else if (*p >= 'a' && *p <= 'z') b[n++] = (uint8_t)(0xA0 + *p - 'a');
    else if (*p == ' ') b[n++] = 0x7F;
  }
  b[n++] = 0x50;
  pk_gb_write(core, gi.one->whichPokemon - 0x47, b, n);
}

static bool gi_run_one(int item, int bagSlot, int slot) {
  const struct pd_gb1_items *t = gi.one;
  struct gi_code c = {.len = 0};
  const bool candy = item == GI_G1_CANDY, stone = GI_IN(item, 0x0A, 0x20, 0x21, 0x22, 0x2F), redraws = stone || candy;
  if (redraws) {
    gi_op(&c, 0xFA, t->statusFlags6);
    gi_b(&c, 0xE6);
    gi_b(&c, 0x18);
    gi_b(&c, 0x20);
    gi_b(&c, 0x06);
    gi_op(&c, 0xCD, t->whiteOutWithDelay3);
    gi_op(&c, 0xCD, t->restoreScreenTiles);
  }
  gi_b(&c, 0x3E);
  gi_b(&c, 0x90);
  gi_b(&c, 0xE0);
  gi_b(&c, 0xB0);
  gi_op(&c, 0xCD, t->loadGbPal);
  gi_b(&c, 0xAF);
  gi_b(&c, 0xE0);
  gi_b(&c, 0xBA);
  gi_far1(&c, (int)t->initMapSpritesBank, t->initMapSprites);
  gi_op(&c, 0x21, t->fontLoaded);
  gi_b(&c, 0xCB);
  gi_b(&c, 0x86);
  gi_op(&c, 0xFA, t->statusFlags6);
  gi_b(&c, 0xCB);
  gi_b(&c, 0x5F);
  gi_op(&c, 0xCC, t->loadPlayerSpriteGraphics);
  gi_op(&c, 0xCD, t->loadCurrentMapView);
  gi_set(&c, t->updateSpritesEnabled, 1);
  gi_op(&c, 0xCD, t->updateSprites);
  gi_b(&c, 0xF1);
  gi_b(&c, 0xE0);
  gi_b(&c, 0xB8);
  gi_op(&c, 0xEA, 0x2000);
  gi_b(&c, 0xC9);
  const uint32_t pick = GI_G1_ROUTINE + (uint32_t)c.len;
  if (slot >= 0) {
    if (candy) {
      gi_b(&c, 0xF0);
      gi_b(&c, 0xD7);
      gi_b(&c, 0xF5);
      gi_b(&c, 0xAF);
      gi_b(&c, 0xE0);
      gi_b(&c, 0xD7);
      gi_set(&c, t->partyMenuType, 1);
      gi_set(&c, t->partyMenuSavedItem, slot);
      gi_op(&c, 0xCD, t->whiteOutWithDelay3);
      gi_op(&c, 0xCD, t->clearSprites);
      gi_op(&c, 0xCD, t->partyMenuInit);
      gi_op(&c, 0xCD, t->drawPartyMenu);
      gi_op(&c, 0x21, t->statusFlags5);
      gi_b(&c, 0xCB);
      gi_b(&c, 0xB6);
      gi_b(&c, 0xF1);
      gi_b(&c, 0xE0);
      gi_b(&c, 0xD7);
    }
    gi_set(&c, t->whichPokemon, slot);
    gi_set(&c, t->curItem, gi_mon(slot)[0]);
    gi_b(&c, 0x3E);
    gi_b(&c, 3);
    gi_b(&c, 0xE0);
    gi_b(&c, 0xB8);
    gi_op(&c, 0xEA, 0x2000);
    gi_b(&c, 0xA7);
    gi_op(&c, 0xC3, stone ? t->evoStonePick : t->medicinePick);
  }
  const uint32_t entry = GI_G1_ROUTINE + (uint32_t)c.len;
  gi_b(&c, 0xF0);
  gi_b(&c, 0xB8);
  gi_b(&c, 0xF5);
  gi_b(&c, 0x3E);
  gi_b(&c, 1);
  gi_b(&c, 0xE0);
  gi_b(&c, 0x8C);
  gi_far1(&c, 1, t->textIdInit);
  gi_b(&c, 0xAF);
  gi_op(&c, 0xEA, t->pseudoItemId);
  gi_set(&c, t->curItem, item);
  gi_set(&c, t->whichPokemon, bagSlot);
  gi_op(&c, 0x21, GI_G1_ROUTINE);
  gi_b(&c, 0xE5);
  if (slot < 0) {
    gi_op(&c, 0xC3, t->useItem);
  } else {
    gi_b(&c, 0x3E);
    gi_b(&c, bagSlot);
    gi_b(&c, 0xF5);
    gi_b(&c, 0x3E);
    gi_b(&c, item);
    gi_b(&c, 0xF5);
    if (stone) gi_op(&c, 0xEA, t->evoStoneItemId);
    if (redraws) gi_set(&c, t->updateSpritesEnabled, 0xFF);
    gi_op(&c, 0xC3, pick);
  }
  if (!gi_call(entry, 0, 0, 0) || !pk_gb_write(core, GI_G1_ROUTINE, c.bytes, c.len)) return false;
  gi_name_one(item);
  return true;
}

static bool gi_remove(int item) {
  const int before = gi_quantity(item);
  if (gi.one) {
    const int at = gi_bag_slot(item);
    if (at < 0 || !gi_call(gi.one->removeItem, 0, 0, gi.one->numBagItems)) return false;
    gi_put(gi.one->whichPokemon, at);
    gi_put(gi.one->itemQuantity, 1);
  } else {
    if (!before || !gi_call(gi.two->tossItem, 0, 0, gi.gb->numItems)) return false;
    gi_put(gi.two->curItem, item);
    gi_put(gi.two->quantityChange, 1);
  }
  return gi_settle(GI_TRIES) && gi_quantity(item) == before - 1;
}
static bool gi_receive(int item) {
  const int before = gi_quantity(item);
  if (!gi_call(gi.two->tossItem + 0x13, 0, 0, gi.gb->numItems)) return false;
  gi_put(gi.two->curItem, item);
  gi_put(gi.two->quantityChange, 1);
  return gi_settle(GI_TRIES) && gi_quantity(item) == before + 1;
}

static enum pd_item_outcome gi_script(bool ran) {
  if (!ran || gi8(gi.two->fieldMoveSucceeded) != 1) return PD_ITEM_NOT_NOW;
  uint8_t q[3];
  pd_lr_read_memory(core, gi.two->queuedScript, q, 3);
  pk_gb_write(core, gi.map->queue + 1, q, 3);
  gi_put(gi.map->queue, 1);
  return PD_ITEM_USED;
}

static bool gi_long_call(uint32_t fn, int a, uint32_t hl) {
  for (int i = 0; i < GI_LONG_TRIES; i++)
    if (gi_call(fn, a, 0, hl)) return true;
  return false;
}

static enum pd_item_outcome gi_bike_one(void) {
  const struct pd_gb1_items *t = gi.one;
  const int state = gi8(t->walkBikeSurfState), map = gi8(t->curMap), tiles = gi8(t->curMapTileset);
  bool allowed = map == 0x22 || map == 0x09;
  for (uint32_t i = 0; i < 16 && gi_rom8(t->bikeRidingTilesets + i) != 0xFF; i++) allowed |= gi_rom8(t->bikeRidingTilesets + i) == tiles;
  if (state == 2 || (state == 1 ? gi8(t->statusFlags6) >> 5 & 1 : !allowed)) return PD_ITEM_NOT_NOW;
  if (!gi_call(t->playDefaultMusic, 0, 0, 0)) return PD_ITEM_FAILED;
  gi_put(t->walkBikeSurfState, state == 1 ? 0 : 1);
  if (state == 1 && t->pikaSpawnState) gi_put(t->pikaSpawnState, 0);
  return gi_long_call(t->loadPlayerSpriteGraphics, 0, 0) && gi_settle(GI_TRIES) ? PD_ITEM_USED : PD_ITEM_FAILED;
}

static enum pd_item_outcome gi_use_now(int item, bool *leaves) {
  const enum gi_kind k = gi_kind(item);
  *leaves = k != GI_REPEL;
  if (!gi_quantity(item)) return PD_ITEM_NONE_LEFT;
  if (k == GI_REPEL) {
    const uint32_t steps = gi.one ? gi.one->repelSteps : gi.two->repelEffect;
    if (gi.two && gi8(steps)) return PD_ITEM_NOT_NOW;
    if (!gi_remove(item)) return PD_ITEM_FAILED;
    gi_put(steps, gi_repel_steps(item));
    return PD_ITEM_USED;
  }
  if (gi.one) return k == GI_BIKE ? gi_bike_one() : gi_run_one(item, gi_bag_slot(item), -1) ? PD_ITEM_USED : PD_ITEM_FAILED;
  const struct pd_gb2_items *t = gi.two;
  if (k == GI_BIKE || k == GI_ROD) {
    const uint32_t fn = k == GI_BIKE ? t->bikeFunction : t->oldRodEffect + (item == 0x3A ? 0 : item == 0x3B ? 4 : 8);
    if (!gi_long_call(t->reanchorMap, 0, 0) || !gi_long_call(GI_G2_FARCALL, 3, fn)) return PD_ITEM_FAILED;
    gi_put(t->fieldMoveSucceeded, 0xFF);
    gi_put(t->usingItemWithSelect, k == GI_BIKE);
    const bool ran = gi_settle(GI_TRIES);
    gi_put(t->usingItemWithSelect, 0);
    return gi_script(ran);
  }
  if (!gi_call(GI_G2_FARCALL, 4, 0, t->useRegisteredItem)) return PD_ITEM_FAILED;
  gi_put(t->curItem, item);
  if (k == GI_GAME) return PD_ITEM_USED;
  gi_put(t->fieldMoveSucceeded, 0);
  return gi_script(gi_settle(GI_LONG_TRIES));
}

static bool gi_teach_two(int item, int slot, int forget) {
  const struct pd_gb2_items *t = gi.two;
  struct gi_code c = {.len = 0};
  gi_op(&c, 0xCD, t->tmOpenText);
  gi_far2(&c, 0x0B, t->tmGetTmhmItemMove);
  gi_op(&c, 0xFA, t->tmTempTmhm);
  gi_op(&c, 0xEA, t->tmPutativeTmhmMove);
  gi_op(&c, 0xCD, t->tmGetMoveName);
  gi_op(&c, 0xCD, t->tmCopyName1);
  gi_op(&c, 0x21, t->tmOptions);
  gi_b(&c, 0x7E);
  gi_b(&c, 0xF5);
  gi_b(&c, 0xCB);
  gi_b(&c, 0xA6);
  if (forget >= 0) {
    gi_op(&c, 0x21, gi_mon_at(slot) + 2 + (uint32_t)forget);
    gi_b(&c, 0x36);
    gi_b(&c, 0);
  }
  gi_far2(&c, 0x0B, t->tmTeach);
  gi_b(&c, 0xF1);
  gi_op(&c, 0xEA, t->tmOptions);
  gi_op(&c, 0xCD, t->tmCloseText);
  gi_b(&c, 0xC9);
  if (!gi_call(t->routine, 0, 0, 0) || !pk_gb_write(core, t->routine, c.bytes, c.len)) return false;
  gi_put(t->curItem, item);
  gi_put(t->curPartySpecies, gi.species[slot]);
  gi_put(t->curPartyMon, slot);
  return true;
}

static bool gi_level_two(int item, int slot) {
  const struct pd_gb2_items *t = gi.two;
  const bool candy = item == GI_G2_CANDY;
  struct gi_code c = {.len = 0};
  gi_op(&c, 0xCD, t->reanchorMap);
  gi_op(&c, 0xCD, t->partyFadeToMenu);
  gi_set(&c, t->partyPartyMenuActionText, candy ? 1 : 5);
  gi_set(&c, t->partyPartyMenuCursor, slot + 1);
  gi_op(&c, 0xCD, t->partyClearBgPalettes);
  gi_far2(&c, 0x14, t->partyLoadPartyMenuGfx);
  gi_far2(&c, 0x14, t->partyInitPartyMenuWithCancel);
  gi_far2(&c, 0x14, t->partyInitPartyMenuGfx);
  gi_far2(&c, 0x14, t->partyWritePartyMenuTilemap);
  gi_far2(&c, 0x14, t->partyPlacePartyMenuText);
  gi_op(&c, 0xCD, t->partyWaitBgMap);
  if (t->partyGetSgbLayout && !candy) {
    gi_b(&c, 0x06);
    gi_b(&c, 0x0A);
    gi_op(&c, 0xCD, t->partyGetSgbLayout);
  }
  gi_op(&c, 0xCD, t->partySetDefaultBgpAndObp);
  gi_op(&c, 0xCD, t->partyDelayFrame);
  gi_set(&c, t->curPartyMon, slot);
  gi_set(&c, t->curPartySpecies, gi.species[slot]);
  gi_far2(&c, 3, (candy ? t->partyRareCandyEffect : t->partyEvoStoneEffect) + 8);
  gi_op(&c, 0xCD, t->partyCloseSubmenu);
  gi_op(&c, 0xCD, t->tmCloseText);
  gi_b(&c, 0xC9);
  if (!gi_call(t->routine, 0, 0, 0) || !pk_gb_write(core, t->routine, c.bytes, c.len)) return false;
  gi_put(t->curItem, item);
  return true;
}

static bool gi_vitamin_two(int item, int slot) {
  const struct pd_gb2_items *t = gi.two;
  struct gi_code c = {.len = 0};
  const int at = gi_vitamin_at(item);
  if (!gi_remove(item)) return false;
  gi_far2(&c, 3, t->statBoosterParams);
  gi_far2(&c, 3, t->updateStatsAfterItem);
  gi_b(&c, 0xC9);
  if (!gi_call(t->routine, 0, 0, 0) || !pk_gb_write(core, t->routine, c.bytes, c.len)) return false;
  gi_put(t->curPartySpecies, gi.species[slot]);
  gi_put(t->curPartyMon, slot);
  gi_put(gi_mon_at(slot) + (uint32_t)at, gi_mon(slot)[at] + 10);
  return gi_settle(GI_TRIES);
}

static void gi_happiness_two(int slot, int which) {
  const int now = gi_mon(slot)[0x1B], d = gi_rom8(gi.two->happinessChanges + (uint32_t)(which - 1) * 3 + (now < 100 ? 0 : now < 200 ? 1 : 2));
  int next = d >= 100 ? now + d - 0x100 : now + d;
  if (next < 0) next = 0;
  gi_put(gi_mon_at(slot) + 0x1B, next > 0xFF ? 0xFF : next);
}

static void gi_put_hp(int slot, int hp) {
  const uint32_t at = gi_mon_at(slot) + (gi.one ? 1u : 0x22u);
  gi_put(at, hp >> 8);
  gi_put(at + 1, hp);
}

static bool gi_teach_one(int item, int slot, int forget) {
  const int tm = gi_tm(item), move = gi_tm_move(tm);
  int into = forget;
  if (tm < 50 ? !gi_remove(item) : !gi_settle(GI_TRIES)) return false;
  for (int i = 3; i >= 0; i--)
    if (!gi_mon(slot)[8 + i]) into = i;
  if (into < 0) return false;
  gi_put(gi_mon_at(slot) + 8 + (uint32_t)into, move);
  gi_put(gi_mon_at(slot) + 0x1D + (uint32_t)into, gi_base_pp(move));
  if (gi_starter(slot)) {
    gi_starter_mood(5);
    if (item == 0xE0 || item == 0xE1) {
      gi_put(gi.one->pikaEmotionModifier, 5);
      gi_put(gi.one->pikaMood, 0x85);
    }
  }
  return true;
}

static bool gi_medicine(int item, int slot, int move) {
  const enum gi_kind k = gi_kind(item);
  const uint8_t *m = gi_mon(slot);
  const int hp = gi_hp(m), max = gi_max_hp(m), heal = hp + gi_heals(item);
  if (!gi_remove(item)) return false;
  if (k == GI_HP) gi_put_hp(slot, heal < max ? heal : max);
  if (k == GI_RESTORE) gi_put_hp(slot, max);
  if (k == GI_STATUS || k == GI_RESTORE) gi_put(gi_mon_at(slot) + (uint32_t)gi_status_at(), 0);
  if (k == GI_REVIVES) gi_put_hp(slot, item == (gi.one ? GI_G1_REVIVE : GI_G2_REVIVE) ? max / 2 : max);
  for (int i = 0; i < 4; i++) {
    const int id = m[gi_moves_at() + i], pp = m[gi_pp_at() + i], most = gi_max_pp(id, pp), add = (pp & 0x3F) + gi_restores(item);
    const uint32_t at = gi_mon_at(slot) + (uint32_t)(gi_pp_at() + i);
    if (k == GI_PP_UP && i == move) gi_put(at, pp + 0x40 + gi_pp_step(id));
    if ((k == GI_ELIXIR || (k == GI_ETHER && i == move)) && gi_pp_low(m, i)) gi_put(at, (pp & 0xC0) | (add < most ? add : most));
  }
  if (gi_starter(slot)) {
    if (k == GI_REVIVES) gi_put(gi.one->pikaSpawnState, 3);
    if (item <= 0x27) gi_starter_mood(2);
  }
  if (gi.two && item >= 0x79 && item <= GI_G2_REVIVAL_HERB) gi_happiness_two(slot, item == 0x7A ? 0x10 : item == GI_G2_REVIVAL_HERB ? 0x11 : 0x0F);
  return true;
}

static enum pd_item_outcome gi_use_on(int item, int slot, int move, bool *leaves) {
  const enum gi_kind k = gi_kind(item);
  bool ok;
  *leaves = k == GI_LEVEL || (gi.two && k == GI_TM);
  if (!gi_quantity(item)) return PD_ITEM_NONE_LEFT;
  if (k == GI_TM) ok = gi.one ? gi_teach_one(item, slot, move) : gi_teach_two(item, slot, move);
  else if (k == GI_LEVEL) ok = gi.one ? gi_run_one(item, gi_bag_slot(item), slot) : gi_level_two(item, slot);
  else if (k == GI_VITAMIN) {
    ok = gi_vitamin_two(item, slot);
    if (ok) gi_happiness_two(slot, 2);
  } else ok = gi_medicine(item, slot, move);
  return ok ? PD_ITEM_USED : PD_ITEM_FAILED;
}

static enum pd_item_outcome gi_give(int item, int slot) {
  const int old = gi_mon(slot)[1];
  if (!gi_quantity(item)) return PD_ITEM_NONE_LEFT;
  if (!gi_remove(item)) return PD_ITEM_FAILED;
  if (old && !gi_receive(old)) return PD_ITEM_BAG_FULL;
  gi_put(gi_mon_at(slot) + 1, item);
  return PD_ITEM_GIVEN;
}

static void gi_take(int slot) {
  uint8_t who[GI_G2_MON];
  enum pd_item_outcome r = PD_ITEM_NOT_NOW;
  if (!gi.two || slot < 0 || snap.inBattle) return;
  gi_party_read();
  if (slot >= gi.count || !gi_mon(slot)[1] || gi_mail(gi_mon(slot)[1])) return;
  const int seen = gi.count, item = gi_mon(slot)[1];
  memcpy(who, gi_mon(slot), sizeof who);
  if (gi_begin()) {
    gi_party_read();
    if (gi.count != seen || memcmp(who, gi_mon(slot), sizeof who)) r = PD_ITEM_PARTY_CHANGED;
    else if (!gi_receive(item)) r = PD_ITEM_BAG_FULL;
    else {
      gi_put(gi_mon_at(slot) + 1, 0);
      r = PD_ITEM_TAKEN;
    }
  }
  gi_end(r == PD_ITEM_TAKEN);
  if (r != PD_ITEM_TAKEN) notice(pd_item_outcome_text(r));
  snapshot();
}

static void gi_leave(void) {
  ui.itemPicking = false;
  companion = false;
}

static void gi_pick(int item, bool give) {
  char text[48];
  if (!gi_quantity(item)) {
    notice(pd_item_outcome_text(PD_ITEM_NONE_LEFT));
    return;
  }
  if (give || gi_picks_mon(item)) {
    gi_targets(item, give, &bagTargets);
    ui.itemForget = gi.forgetMove;
    bag_show_targets();
    ui.itemPicking = true;
    ui.itemCursor = ui.itemMoveSlot = -1;
    return;
  }
  const bool repel = gi_kind(item) == GI_REPEL;
  if (repel && gi.two && gi8(gi.two->repelEffect)) {
    notice(item_reason(ITEM_STILL_ACTIVE));
    return;
  }
  bool leaves = false;
  const enum pd_item_outcome r = gi_begin() ? gi_use_now(item, &leaves) : PD_ITEM_NOT_NOW;
  gi_end(r == PD_ITEM_USED);
  if (r != PD_ITEM_USED) notice(pd_item_outcome_text(r));
  else if (leaves) gi_leave();
  if (r == PD_ITEM_USED && repel) {
    snprintf(text, sizeof text, "Used! It lasts %d steps.", gi_repel_steps(item));
    notice(text);
  }
  snapshot();
}

static void gi_apply(int item, bool give, int slot, int move) {
  if (slot < 0 || slot >= gi.count || bagTargets.slots[slot].verdict != PD_SLOT_OK) return;
  uint8_t who[GI_G2_MON];
  const int seen = gi.count, wanted = bagTargets.slots[slot].moves[0] || bagTargets.slots[slot].moves[1] ||
                              bagTargets.slots[slot].moves[2] || bagTargets.slots[slot].moves[3] ? move : -1;
  bool leaves = false;
  enum pd_item_outcome r = PD_ITEM_NOT_NOW;
  if (wanted >= 0 && (wanted > 3 || !bagTargets.slots[slot].moves[wanted])) return;
  memcpy(who, gi_mon(slot), (size_t)gi_stride());
  if (gi_begin()) {
    gi_party_read();
    r = gi.count != seen || memcmp(who, gi_mon(slot), (size_t)gi_stride()) ? PD_ITEM_PARTY_CHANGED
      : give ? gi_give(item, slot) : gi_use_on(item, slot, wanted, &leaves);
  }
  const bool done = r == PD_ITEM_USED || r == PD_ITEM_GIVEN;
  gi_end(done);
  if (!done) notice(pd_item_outcome_text(r));
  snapshot();
  if (done && leaves) gi_leave();
  if (r != PD_ITEM_USED || leaves || gi_kind(item) == GI_TM || !gi_quantity(item)) return;
  gi_targets(item, false, &bagTargets);
  ui.itemPicking = bag_show_targets();
  ui.itemCursor = slot;
}
