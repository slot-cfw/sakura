enum { GP_SLOTS = 20, GP_NAME = 11, GP_MONS = 0x16, GP_SRAM = 0x8000, GP_CHANGED = 0x80, GP_MAIL = 0x2F, GP_TEXT = 9 };
enum { GP_SAVE_ONE = 0x1C, GP_SAVE_TWO = 5, GP_MOVE_TWO = 3, GP_MENU_ITEM = 0xCC26, GP_SAVE_TRIES = 160 };
enum { GP_BACKUPS = 5, GP_BACKUP_FRAMES = 36000, GP_PIKACHU = 0x54, GP_DIRTY = 1 };
#define GP_CART(bank, addr) ((uint32_t)((bank) + 0x10) << 16 | (uint32_t)(addr))

static struct {
  const struct pd_gb1_boxes *one;
  const struct pd_gb2_boxes *two;
  uint8_t undo[GP_SRAM];
  bool saved;
  int savedAt;
} gp;

struct gp_box {
  uint8_t raw[0x470];
  int count;
};

static bool gp_on(void) { return gp.one || gp.two; }
static int gp_boxes(void) { return gp.one ? 12 : 14; }
static int gp_stride(void) { return gp.one ? 33 : 32; }
static int gp_ots(void) { return GP_MONS + GP_SLOTS * gp_stride(); }
static int gp_nicks(void) { return gp_ots() + GP_SLOTS * GP_NAME; }
static int gp_size(void) { return gp_nicks() + GP_SLOTS * GP_NAME; }
static uint32_t gp_cur_at(void) { return gp.one ? gp.one->curBox : gp.two->curBox; }
static uint32_t gp_active(void) { return gp.one ? gp.one->activeBox : gp.two->activeBox; }

static void gp_setup(const uint8_t *rom, size_t len) {
  memset(&gp, 0, sizeof gp);
  if (!gi_on()) return;
  for (int i = 0; gi.one && !gp.one && i < pd_gb1_boxes_count; i++)
    if (pd_gb1_boxes[i].partyCount == gi.gb->partyCount && gi_matches(rom, len, pd_gb1_boxes[i].code)) gp.one = &pd_gb1_boxes[i];
  for (int i = 0; gi.two && !gp.two && i < pd_gb2_boxes_count; i++)
    if (gi_matches(rom, len, pd_gb2_boxes[i].code)) gp.two = &pd_gb2_boxes[i];
}

static uint8_t *gp_cart(uint32_t at, size_t n) {
  struct GB *gb = core->board;
  const uint32_t off = ((at >> 16) - 0x10) * 0x2000 + (at & 0xFFFF) - 0xA000;
  return at >= 0x100000 && gb->memory.sram && off + n <= GP_SRAM && off + n <= gb->sramSize ? gb->memory.sram + off : NULL;
}
static bool gp_read(uint32_t at, void *out, size_t n) {
  if (at < 0x100000) return pd_lr_read_memory(core, at, out, n);
  const uint8_t *from = gp_cart(at, n);
  if (from) memcpy(out, from, n);
  return from != NULL;
}
static bool gp_write(uint32_t at, const void *in, size_t n) {
  if (at < 0x100000) return pk_gb_write(core, at, in, (int)n);
  uint8_t *to = gp_cart(at, n);
  if (!to) return false;
  memcpy(to, in, n);
  ((struct GB *)core->board)->sramDirty |= GP_DIRTY;
  return true;
}
static int gp8(uint32_t at) {
  uint8_t v = 0;
  return gp_read(at, &v, 1) ? v : 0;
}
static void gp_put(uint32_t at, int v) {
  const uint8_t b = (uint8_t)v;
  gp_write(at, &b, 1);
}

static int gp_current(void) {
  const int box = gp8(gp_cur_at()) & (gp.one ? 0x7F : 0xFF);
  return box < gp_boxes() ? box : -1;
}
static uint32_t gp_place(int box) {
  return gp.one ? GP_CART(2 + box / 6, 0xA000 + box % 6 * 0x462) : GP_CART(2 + box / 7, 0xA000 + box % 7 * 0x450);
}
static uint32_t gp_box_at(int box) {
  if (box == gp_current()) return gp_active();
  return gp.one && !(gp8(gp_cur_at()) & GP_CHANGED) ? 0 : gp_place(box);
}
static bool gp_load(uint32_t at, struct gp_box *b) {
  memset(b, 0, sizeof *b);
  if (!at) return true;
  if (!gp_read(at, b->raw, (size_t)gp_size())) return false;
  b->count = b->raw[0] <= GP_SLOTS ? b->raw[0] : 0;
  return true;
}

static uint32_t gp_key(const uint8_t *m) {
  if (gp.two) return (uint32_t)m[6] << 24 | (uint32_t)m[7] << 16 | (uint32_t)m[21] << 8 | m[22];
  return (uint32_t)m[12] << 24 | (uint32_t)m[13] << 16 | (uint32_t)m[27] << 8 | (uint32_t)(m[28] ^ gi_rom8(gi.one->pokedexOrder + (uint32_t)m[0] - 1));
}
static const uint8_t *gp_rec(const struct gp_box *b, int slot) { return b->raw + GP_MONS + slot * gp_stride(); }

static int gp_root(int v) {
  int r = 0;
  while (r < 255 && r * r < v) r++;
  return r;
}
static void gp_grow(const uint8_t *rec, uint8_t *out) {
  const int level = rec[gp.one ? 3 : 31], at = gp.one ? 34 : 36, dvs = gp.one ? 27 : 21, exps = gp.one ? 17 : 11;
  const int species = gp.one ? (rec[0] ? gi_rom8(gi.one->pokedexOrder + (uint32_t)rec[0] - 1) : 0) : rec[0];
  const uint32_t base = gp.two ? gi.two->tmBaseData + (uint32_t)(species - 1) * 32 + 1
                      : (species == 151 && gi.one->mewBaseStats ? gi.one->mewBaseStats : gi.one->baseStats + (uint32_t)(species - 1) * 28) + 1;
  const int dv[5] = {(rec[dvs] >> 4 & 1) << 3 | (rec[dvs] & 1) << 2 | (rec[dvs + 1] >> 4 & 1) << 1 | (rec[dvs + 1] & 1),
                     rec[dvs] >> 4, rec[dvs] & 15, rec[dvs + 1] >> 4, rec[dvs + 1] & 15};
  memcpy(out, rec, (size_t)gp_stride());
  if (gp.one) out[33] = rec[3];
  if (species < 1) return;
  for (int i = 0; i < (gp.one ? 5 : 6); i++) {
    const int k = i < 5 ? i : 4, exp = gp_root(rec[exps + 2 * k] << 8 | rec[exps + 2 * k + 1]) / 4;
    int v = ((gi_rom8(base + (uint32_t)i) + dv[k]) * 2 + exp) * level / 100 + (i ? 5 : level + 10);
    if (v > 999) v = 999;
    out[at + 2 * i] = (uint8_t)(v >> 8);
    out[at + 2 * i + 1] = (uint8_t)v;
  }
  if (gp.two) {
    out[34] = out[36];
    out[35] = out[37];
  } else if ((out[1] << 8 | out[2]) > (out[34] << 8 | out[35])) {
    out[1] = out[34];
    out[2] = out[35];
  }
}

static void gp_boxes_read(struct pd_boxes *b, int box) {
  b->ok = false;
  const int current = gp_current();
  if (current < 0) return;
  b->boxCount = gp_boxes();
  b->slots = GP_SLOTS;
  b->list = true;
  b->current = current;
  b->saves = true;
  if (box < 0 || box >= b->boxCount) box = 0;
  b->shown = box;
  memset(b->has, 0, sizeof b->has);
  for (int i = 0; i < b->boxCount; i++) {
    struct gp_box raw;
    if (!gp_load(gp_box_at(i), &raw)) return;
    b->count[i] = (uint8_t)raw.count;
    b->wallpaper[i] = 0;
    uint8_t name[GP_NAME];
    memset(name, 0x50, sizeof name);
    *b->names[i] = 0;
    if (gp.two && gp_read(gp.two->boxNames + (uint32_t)i * GP_TEXT, name, GP_TEXT)) pd_gb_text(gi.gb, name, b->names[i], sizeof b->names[i]);
    if (!*b->names[i]) snprintf(b->names[i], sizeof b->names[i], "BOX%d", i + 1);
    for (int s = 0; i == box && s < raw.count; s++) {
      uint8_t mon[GI_G2_MON] = {0};
      gp_grow(gp_rec(&raw, s), mon);
      b->has[s] = pd_gb_decode(gi.gb, mon, gp.two && raw.raw[1 + s] == GI_G2_EGG, &b->mons[s]);
      if (b->has[s]) pd_gb_text(gi.gb, raw.raw + gp_nicks() + s * GP_NAME, b->mons[s].nickname, sizeof b->mons[s].nickname);
    }
  }
  b->ok = true;
}

static bool gp_far(int bank, uint32_t fn) {
  for (int i = 0; i < GI_TRIES; i++)
    if (gp.one ? gi_call(gp.one->bankswitch, 0, bank, fn) : gi_call(GI_G2_FARCALL, bank, 0, fn)) return true;
  return false;
}

static bool gp_step(uint32_t fn, int slot, int species, int way) {
  if (gp.one) {
    if (!gi_call(fn, 0, 0, 0)) return false;
    gi_put(gp.one->whichPokemon, slot);
    gi_put(gp.one->curPartySpecies, species);
    gi_put(gp.one->moveMonType, way);
  } else {
    if (!gi_call(GI_G2_FARCALL, GP_MOVE_TWO, 0, fn)) return false;
    gi_put(gp.two->curPartyMon, slot);
    gi_put(gp.two->curPartySpecies, species);
    gi_put(gp.two->withdrawDeposit, way);
  }
  return gi_settle(GI_LONG_TRIES);
}
static bool gp_copy(int slot, int species, bool toBox) { return gp_step(gp.one ? gp.one->moveMon : gp.two->send, slot, species, toBox); }
static bool gp_remove(int slot, int species, bool fromBox) { return gp_step(gp.one ? gp.one->removePokemon : gp.two->remove, slot, species, fromBox); }

static bool gp_open_one(int box) {
  uint8_t text[2];
  if (!(gp8(gp.one->curBox) & GP_CHANGED) && (!gp_far(GP_SAVE_ONE, gp.one->emptyAllBoxes) || !gi_settle(GI_LONG_TRIES))) return false;
  gp_read(gp.one->curMapTextPtr, text, 2);
  if (!gi_call(gp.one->setMapTextPointer, 0, 0, (uint32_t)(text[0] | text[1] << 8)) || !gi_settle(GI_TRIES)) return false;
  if (!gp_far(GP_SAVE_ONE, gp.one->changeBoxEntry)) return false;
  gi_put(GP_MENU_ITEM, box);
  if (!gi_settle(GP_SAVE_TRIES)) return false;
  gp_write(gp.one->curMapTextPtr, text, 2);
  return gp8(gp.one->curBox) == (box | GP_CHANGED);
}

static bool gp_open_two(int box) {
  struct gp_box want, got;
  if (!gp_far(GP_SAVE_TWO, gp.two->saveBox) || !gi_settle(GI_LONG_TRIES)) return false;
  gp_put(gp.two->curBox, box);
  if (!gp_far(GP_SAVE_TWO, gp.two->loadBox) || !gi_settle(GI_LONG_TRIES)) return false;
  if (!gp_load(gp_place(box), &want) || !gp_load(gp_active(), &got) || memcmp(want.raw, got.raw, (size_t)gp_size())) return false;
  return gp_far(GP_SAVE_TWO, gp.two->saveGame) && gi_settle(GP_SAVE_TRIES) && gp_current() == box;
}

static bool gp_shift(uint32_t at, int size, int from, int to) {
  uint8_t all[GP_SLOTS * 48], one[48];
  const int low = from < to ? from : to, high = from < to ? to : from;
  const size_t n = (size_t)((high - low + 1) * size);
  if (from == to) return true;
  if (!gp_read(at + (uint32_t)(low * size), all, n)) return false;
  memcpy(one, all + (from - low) * size, (size_t)size);
  if (from > to) memmove(all + size, all, n - (size_t)size);
  else memmove(all, all + size, n - (size_t)size);
  memcpy(all + (to - low) * size, one, (size_t)size);
  return gp_write(at + (uint32_t)(low * size), all, n);
}
static bool gp_shift_box(int from, int to) {
  const uint32_t at = gp_active();
  return gp_shift(at + 1, 1, from, to) && gp_shift(at + GP_MONS, gp_stride(), from, to) &&
         gp_shift(at + (uint32_t)gp_ots(), GP_NAME, from, to) && gp_shift(at + (uint32_t)gp_nicks(), GP_NAME, from, to);
}
static bool gp_shift_party(int from, int to) {
  const uint32_t ots = gi.gb->partyMons + (uint32_t)(GI_PARTY * gi_stride()), nicks = ots + GI_PARTY * GP_NAME;
  return gp_shift(gi.gb->partyCount + 1, 1, from, to) && gp_shift(gi.gb->partyMons, gi_stride(), from, to) &&
         gp_shift(ots, GP_NAME, from, to) && gp_shift(nicks, GP_NAME, from, to) &&
         (gp.one || gp_shift(GP_CART(0, 0xA600), GP_MAIL, from, to));
}

static bool gp_starter(const uint8_t *mon, const uint8_t *ot) {
  uint8_t id[2], name[5];
  if (!gi.one || !gi.one->pikaSpawnState || mon[0] != GP_PIKACHU) return false;
  return gp_read(gi.one->pikaPlayerId, id, 2) && gp_read(gi.one->pikaPlayerName, name, 5) && !memcmp(mon + 12, id, 2) && !memcmp(ot, name, 5);
}

static bool gp_fights(int slot) { return gi.species[slot] != GI_G2_EGG && gi_hp(gi_mon(slot)) > 0; }

static bool gp_out(int slot) {
  const int had = gp8(gp_active()), party = gi8(gi.gb->partyCount), species = gi8(gi.gb->partyCount + 1 + (uint32_t)slot);
  return gp_copy(slot, species, true) && gp8(gp_active()) == had + 1 && gp_remove(slot, species, false) && gi8(gi.gb->partyCount) == party - 1;
}
static bool gp_in(int slot) {
  const int had = gp8(gp_active()), party = gi8(gi.gb->partyCount), species = gp8(gp_active() + 1 + (uint32_t)slot);
  return gp_copy(slot, species, false) && gi8(gi.gb->partyCount) == party + 1 && gp_remove(slot, species, true) && gp8(gp_active()) == had - 1;
}

static bool gp_trade_full(int slot, int partySlot) {
  const uint32_t ots = gi.gb->partyMons + (uint32_t)(GI_PARTY * gi_stride()), at = gp_active();
  const int species = gi.species[partySlot], end = GP_SLOTS - 1, pps = gi_pp_at();
  uint8_t mon[GI_G2_MON], ot[GP_NAME], nick[GP_NAME];
  const uint8_t tail[2] = {(uint8_t)species, 0xFF};
  memcpy(mon, gi_mon(partySlot), (size_t)gi_stride());
  if (!gp_read(ots + (uint32_t)(partySlot * GP_NAME), ot, GP_NAME) || !gp_read(ots + (uint32_t)((GI_PARTY + partySlot) * GP_NAME), nick, GP_NAME)) return false;
  if (gp.one) mon[3] = mon[33];
  for (int i = 0; gp.two && i < 4; i++) mon[pps + i] = (uint8_t)((mon[pps + i] & 0xC0) | gi_max_pp(mon[gi_moves_at() + i], mon[pps + i]));
  if (!gp_remove(partySlot, species, false) || gi8(gi.gb->partyCount) != GI_PARTY - 1 || !gp_in(slot)) return false;
  if (!gp_write(at + 1 + (uint32_t)end, tail, 2) || !gp_write(at + (uint32_t)(GP_MONS + end * gp_stride()), mon, (size_t)gp_stride()) ||
      !gp_write(at + (uint32_t)(gp_ots() + end * GP_NAME), ot, GP_NAME) || !gp_write(at + (uint32_t)(gp_nicks() + end * GP_NAME), nick, GP_NAME)) return false;
  gp_put(at, GP_SLOTS);
  return true;
}

static const char *gp_reorder(int from, int to, uint32_t key) {
  struct gp_box b;
  if (!gp_load(gp_active(), &b)) return pd_box_outcome_text(PD_BOX_FAILED);
  if (from < 0 || from >= b.count || to < 0 || to >= b.count || gp_key(gp_rec(&b, from)) != key) return pd_box_outcome_text(PD_BOX_CHANGED);
  const int count = b.count;
  if (!gp_shift_box(from, to) || !gp_load(gp_active(), &b) || b.count != count || gp_key(gp_rec(&b, to)) != key)
    return pd_box_outcome_text(PD_BOX_FAILED);
  return NULL;
}

static const char *gp_move(int ask, int slot, uint32_t key, int partySlot, uint32_t partyKey) {
  struct gp_box b;
  const bool in = ask != PD_ACTION_BOX_DEPOSIT, out = ask != PD_ACTION_BOX_WITHDRAW;
  const char *failed = pd_box_outcome_text(PD_BOX_FAILED), *changed = pd_box_outcome_text(PD_BOX_CHANGED);
  const uint32_t ots = gi.gb->partyMons + (uint32_t)(GI_PARTY * gi_stride());
  uint8_t ot[GP_NAME] = {0};
  gi_party_read();
  const int party = gi.count;
  if (!gp_load(gp_active(), &b)) return failed;
  const int count = b.count;
  if (in && (slot < 0 || slot >= count || gp_key(gp_rec(&b, slot)) != key)) return changed;
  if (out && (partySlot < 0 || partySlot >= party || gp_key(gi_mon(partySlot)) != partyKey)) return changed;
  if (!out && party >= GI_PARTY) return pd_box_outcome_text(PD_BOX_PARTY_FULL);
  if (!in && count >= GP_SLOTS) return pd_box_outcome_text(PD_BOX_FULL);
  if (out) {
    gp_read(ots + (uint32_t)(partySlot * GP_NAME), ot, GP_NAME);
    bool others = gp.one ? party > 1 : false;
    for (int i = 0; gp.two && i < party; i++) others |= i != partySlot && gp_fights(i);
    if (gp.two && gi_mail(gi_mon(partySlot)[1])) return pd_box_outcome_text(PD_BOX_HOLDS_MAIL);
    if (!others && !(in && (gp.one || b.raw[1 + slot] != GI_G2_EGG))) return pd_box_outcome_text(PD_BOX_LAST_MON);
  }
  if ((out && gp_starter(gi_mon(partySlot), ot)) || (in && gp_starter(gp_rec(&b, slot), b.raw + gp_ots() + slot * GP_NAME)))
    return "PIKACHU wants to stay with you.";
  if (!out) {
    if (!gp_in(slot)) return failed;
  } else if (!in) {
    if (!gp_out(partySlot)) return failed;
  } else {
    const bool ok = party < GI_PARTY ? gp_in(slot) && gp_out(partySlot)
                  : count < GP_SLOTS ? gp_out(partySlot) && gp_in(slot) : gp_trade_full(slot, partySlot);
    if (!ok || !gp_shift_box(count - 1, slot) || !gp_shift_party(party - 1, partySlot)) return failed;
  }
  gi_party_read();
  if (!gp_load(gp_active(), &b)) return failed;
  if (gi.count != party + in - out || b.count != count + out - in) return failed;
  if (out && gp_key(gp_rec(&b, in ? slot : count)) != partyKey) return failed;
  if (in && gp_key(gi_mon(out ? partySlot : party)) != key) return failed;
  return NULL;
}

static bool gp_backup(void) {
  char dir[1100], from[1200], to[1200];
  if (gp.saved && frames - gp.savedAt < GP_BACKUP_FRAMES) return true;
  if (!*pdDir) return false;
  snprintf(dir, sizeof dir, "%s/backups", pdDir);
  pd_mkdir(dir);
  snprintf(to, sizeof to, "%s/%08x-new.sav", dir, (unsigned)romCrc);
  FILE *f = fopen(to, "wb");
  if (!f) return false;
  const uint8_t *cart = gp_cart(GP_CART(0, 0xA000), GP_SRAM);
  const bool wrote = cart && fwrite(cart, 1, GP_SRAM, f) == GP_SRAM;
  if (fclose(f) || !wrote) {
    remove(to);
    return false;
  }
  for (int i = GP_BACKUPS; i > 0; i--) {
    if (i > 1) snprintf(from, sizeof from, "%s/%08x-%d.sav", dir, (unsigned)romCrc, i - 1);
    else snprintf(from, sizeof from, "%s/%08x-new.sav", dir, (unsigned)romCrc);
    snprintf(to, sizeof to, "%s/%08x-%d.sav", dir, (unsigned)romCrc, i);
    if (i == 1 || i == GP_BACKUPS) remove(to);
    if (rename(from, to) && i == 1) return false;
  }
  gp.saved = true;
  gp.savedAt = frames;
  return true;
}

static const char *gp_order(int ask, int box, int slot, uint32_t key, int partySlot, uint32_t partyKey) {
  const int current = gp_current();
  uint8_t *cart = gp_cart(GP_CART(0, 0xA000), GP_SRAM);
  if (current < 0 || box < 0 || box >= gp_boxes() || !cart) return pd_box_outcome_text(PD_BOX_FAILED);
  if (box != current && gp.two) {
    uint8_t mine[2], theirs[2];
    if (gp8(gp.two->saveCheck) != 99 || !gp_read(gp.two->playerId, mine, 2) || !gp_read(gp.two->savedPlayerId, theirs, 2) || memcmp(mine, theirs, 2))
      return "Save in the game first, then try again.";
  }
  if (!gp_backup()) return "Couldn't back up the save, so nothing was moved.";
  memcpy(gp.undo, cart, GP_SRAM);
  const char *why = pd_box_outcome_text(PD_BOX_NOT_NOW);
  if (gi_begin()) {
    why = box == current || (gp.one ? gp_open_one(box) : gp_open_two(box)) ? (ask == PD_ACTION_BOX_ORDER ? gp_reorder(slot, partySlot, key) : gp_move(ask, slot, key, partySlot, partyKey))
                                                                           : pd_box_outcome_text(PD_BOX_FAILED);
  }
  gi_end(!why);
  if (!(cart = gp_cart(GP_CART(0, 0xA000), GP_SRAM))) return pd_box_outcome_text(PD_BOX_FAILED);
  if (why) memcpy(cart, gp.undo, GP_SRAM);
  uint8_t *kept = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
  if (kept && kept != cart && retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) >= GP_SRAM) memcpy(kept, cart, GP_SRAM);
  static int16_t sound[2 * 1024];
  while (gbSound.left && pk_gb_audio_read(&gbSound, sound, 1024) > 0) {}
  return why;
}
