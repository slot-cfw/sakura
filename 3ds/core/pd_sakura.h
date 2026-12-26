#pragma once

#include "pd_modern.h"
#include "pd_tr.h"
#include "pd_ui_internal.h"

struct sk_size {
    int strip, row, line, num, title, corner, gap;
};

static inline struct sk_size sk_size(void) {
    return ui_bar_height >= 40 ? (struct sk_size){38, 44, 36, 9, 11, 56, 3} : (struct sk_size){30, 36, 30, 8, 9, 44, 3};
}

static inline bool sk_fits(const struct pd_canvas* c) { return ui_bar_height && c->w >= 320; }

static inline void sk_text(struct pd_canvas* c, int x, int y, int h, int room, const char* text, uint32_t color,
                           uint32_t shadow, int num) {
    if (pd_text_sized_width(text, num, 8) > room) num = 8;
    if (pd_text_sized_width(text, num, 8) > room) {
        pd_text_fit(c, x, pd_text_y(y, h), room, text, color, shadow);
        return;
    }
    pd_text_sized(c, x, y + (h - 18 * num / 8) / 2, text, color, shadow, num, 8);
}

static inline int sk_text_width(const char* text, int num, int room) {
    int w = pd_text_sized_width(text, num, 8);
    if (w > room) w = pd_text_sized_width(text, 8, 8);
    return w > room ? room : w;
}

static inline void sk_text_right(struct pd_canvas* c, int right, int y, int h, int room, const char* text, uint32_t color,
                                 uint32_t shadow, int num) {
    sk_text(c, right - sk_text_width(text, num, room), y, h, room, text, color, shadow, num);
}

static inline void sk_text_mid(struct pd_canvas* c, int x, int y, int w, int h, const char* text, uint32_t color,
                               uint32_t shadow, int num) {
    sk_text(c, x + (w - sk_text_width(text, num, w)) / 2, y, h, w, text, color, shadow, num);
}

static inline void sk_ring(struct pd_canvas* c, int x, int y, int w, int h) {
    if (pd_modern) {
        pd_modern->frame(c, x, y, w, h, 6.f, 2, 0xFF7331, 255);
        return;
    }
    pd_fill(c, x, y, w, 2, 0xFF7331);
    pd_fill(c, x, y + h - 2, w, 2, 0xFF7331);
    pd_fill(c, x, y, 2, h, 0xFF7331);
    pd_fill(c, x + w - 2, y, 2, h, 0xFF7331);
}

static inline void sk_chip(struct pd_ui* ui, struct pd_canvas* c, int x, int y, int w, int h, const char* text, bool on,
                           bool cursor, int id) {
    on = on || ui->pressedId == id;
    pd_chip_face(c, x, y, w, h, on);
    if (*text) sk_text_mid(c, x + 4, y, w - 8, h, text, pd_chip_text(on), pd_chip_shadow(on), sk_size().num);
    if (cursor) sk_ring(c, x, y, w, h);
    ui_add_hit(ui, x, y, w, h, id);
}

static inline int sk_chip_room(const char* label, int cap) {
    const int w = pd_text_sized_width(label, 8, 8) + 8;
    return w < cap ? w : cap;
}

static inline int sk_wrap_lines(const struct pd_canvas* c, int w, int most, const char* text) {
    struct pd_canvas none = *c;
    pd_clip(&none, 0, 0, 0, 0);
    return pd_text_wrap(&none, 0, 0, w, 16, most, text, 0, 0);
}

static inline void sk_strip(struct pd_ui* ui, struct pd_canvas* c, int x, int y, int w, const char* const* labels,
                            const int* ids, int n, int open, int cursor) {
    const int gap = sk_size().gap, room = w - gap * (n - 1);
    int sum = 0, cap = w;
    do {
        sum = 0;
        for (int i = 0; i < n; i++) sum += sk_chip_room(labels[i], cap);
    } while (sum > room && --cap > 16);
    const int spare = room > sum ? (room - sum) / n : 0;
    for (int i = 0, at = x; i < n; i++) {
        int cw = sk_chip_room(labels[i], cap) + spare;
        if (i == n - 1) cw = x + w - at;
        sk_chip(ui, c, at, y, cw, sk_size().strip, labels[i], i == open, i == cursor, ids[i]);
        at += cw + gap;
    }
}

static inline bool sk_dark(void) {
    const uint32_t v = pd_style ? pd_style->well : PD_LIST_FILL;
    return (v >> 16 & 255) * 3 + (v >> 8 & 255) * 6 + (v & 255) < 1000;
}

const uint32_t* sk_lit(const uint32_t* px, int from);

static inline void sk_picture(struct pd_canvas* c, int x, int y, int size, const uint32_t* px, int from) {
    px = sk_lit(px, from);
    for (int j = 0; px && j < size; j++)
        for (int i = 0; i < size; i++) {
            const uint32_t v = px[j * from / size * from + i * from / size];
            if (v & 0xFF000000u || x + i < c->cx0 || x + i >= c->cx1 || y + j < c->cy0 || y + j >= c->cy1) continue;
            pd_put(c, x + i, y + j, v);
        }
}

extern const struct pd_mono SK_ICON_CLOSE;
bool sk_spoil_ask(struct pd_ui* ui, struct pd_canvas* c);
bool sk_confirm(struct pd_ui* ui, struct pd_canvas* c, const char* title, const char* text, const char* yes);
bool sk_wrong_game(struct pd_ui* ui, struct pd_canvas* c, const char* text);
bool sk_notice(struct pd_canvas* c, const char* title, const char* line1, const char* line2);
bool sk_game_picker(struct pd_ui* ui, struct pd_canvas* c, const struct pd_host_info* host, const char* text, int n, bool overlay);

struct sk_ink {
    uint32_t text, shadow, value, valueShadow, muted, mutedShadow;
};

static inline int sk_row_fit(int row, int view) {
    const int n = (view + row / 2) / row;
    return n ? view / n : row;
}

static inline struct sk_ink sk_row_face_in(struct pd_canvas* c, int x, int y, int w, int h, int inset, bool selected, bool focused) {
    struct sk_ink ink = {PD_LABEL, PD_LABEL_SHADOW, PD_VALUE, PD_VALUE_SHADOW, PD_MUTED, PD_MUTED_SHADOW};
    if (selected) pd_chip_face(c, x + 1, y + inset, w - 2, h - 2 * inset, focused);
    if (selected && focused) {
        const uint32_t text = pd_chip_text(true), shadow = pd_chip_shadow(true);
        ink = (struct sk_ink){text, shadow, text, shadow, text, shadow};
    }
    return ink;
}

static inline struct sk_ink sk_row_face(struct pd_canvas* c, int x, int y, int w, int h, bool selected, bool focused) {
    return sk_row_face_in(c, x, y, w, h, 1, selected, focused);
}

static inline int sk_scroll(struct pd_ui* ui, int scroll, int top, int h, int total, int view) {
    if (ui->pageFollow) scroll = ui_scroll_to(scroll, top, h, view);
    ui->pageFollow = false;
    return ui_clamp_scroll(scroll, total, view);
}

static inline void sk_enter_page(struct pd_ui* ui, int mode) {
    const int key = (int) ui->tab + 64 * mode;
    if (ui->pageTab == key) return;
    ui->pageTab = key;
    ui->pageStrip = 0;
    ui->pageFollow = true;
}

static inline void sk_enter(struct pd_ui* ui) { sk_enter_page(ui, 0); }
