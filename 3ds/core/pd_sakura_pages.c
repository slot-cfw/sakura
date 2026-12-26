#include <stdio.h>
#include <string.h>

#include "pd_sakura.h"

static const char* const CLOSE_ROWS[] = {
    "110000011", "111000111", "011101110", "001111100", "000111000", "001111100", "011101110", "111000111", "110000011",
};
const struct pd_mono SK_ICON_CLOSE = { 9, 9, CLOSE_ROWS };

static void page_back(struct pd_ui* ui, struct pd_canvas* c) {
    pd_fill(c, 0, 0, c->w, c->h, pd_style ? pd_style->well : pd_backdrop_colors[0]);
    ui_add_hit(ui, 0, 0, c->w, c->h, HIT_SCRIM);
}

static void page_title(struct pd_canvas* c, const char* title) {
    const struct sk_size z = sk_size();
    pd_chip_face(c, MARGIN, CONTENT_Y, c->w - 2 * MARGIN, z.strip, false);
    sk_text(c, MARGIN + 12, CONTENT_Y, z.strip, c->w - 2 * MARGIN - 24, title, pd_chip_text(false), pd_chip_shadow(false), z.title);
}

static void page_text(struct pd_canvas* c, int y, int h, const char* text) {
    const int x = MARGIN + 16, w = c->w - 2 * x, line = 18, most = (h - 12) / line, lines = sk_wrap_lines(c, w, most, text);
    pd_list_box(c, MARGIN, y, c->w - 2 * MARGIN, h);
    pd_text_wrap_centered(c, x, y + (h - lines * line) / 2 + 2, w, line, most, text, PD_LABEL, PD_LABEL_SHADOW);
}

struct page_choice {
    const char* label;
    int id;
};

static void page_ask(struct pd_ui* ui, struct pd_canvas* c, const char* title, const char* text, const struct page_choice choices[2], int start) {
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, bh = z.strip + 10, bw = (w - z.gap) / 2, by = c->h - MARGIN - bh, y = CONTENT_Y + z.strip + z.gap;
    page_back(ui, c);
    page_title(c, title);
    page_text(c, y, by - z.gap - y, text);
    const int at = ui->focusId == choices[0].id || ui->focusId == choices[1].id ? ui->focusId : start;
    for (int i = 0; i < 2; i++)
        sk_chip(ui, c, i ? x + w - bw : x, by, bw, bh, pd_tr(choices[i].label), at == choices[i].id, false, choices[i].id);
    ui->startId = start;
}

bool sk_spoil_ask(struct pd_ui* ui, struct pd_canvas* c) {
    static const struct {
        const char *label, *text;
        int id;
    } CHOICES[2] = {
        { "NO SPOILERS", "Only what you've found so far", HIT_SPOIL_HIDE },
        { "SHOW EVERYTHING", "Every POKéMON, move and boss", HIT_SPOIL_SHOW },
    };
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int w = c->w - 2 * MARGIN, top = CONTENT_Y + z.strip + z.gap, h = (c->h - MARGIN - top - z.gap) / 2;
    const bool english = pd_tr_language() == PD_LANG_EN;
    const int at = ui->focusId == HIT_SPOIL_SHOW ? HIT_SPOIL_SHOW : HIT_SPOIL_HIDE;
    page_back(ui, c);
    page_title(c, pd_tr("PLAY WITHOUT SPOILERS?"));
    for (int i = 0; i < 2; i++) {
        const int id = CHOICES[i].id, y = top + i * (h + z.gap), mid = y + h / 2;
        const bool on = ui->pressedId == id || (ui->pressedId != HIT_SPOIL_HIDE && ui->pressedId != HIT_SPOIL_SHOW && at == id);
        pd_chip_face(c, MARGIN, y, w, h, on);
        sk_text_mid(c, MARGIN + 12, english ? mid - 26 : y, w - 24, english ? 28 : h, pd_tr(CHOICES[i].label), pd_chip_text(on), pd_chip_shadow(on), z.title + 3);
        if (english) sk_text_mid(c, MARGIN + 12, mid + 4, w - 24, 20, CHOICES[i].text, pd_chip_text(on), pd_chip_shadow(on), z.num);
        ui_add_hit(ui, MARGIN, y, w, h, id);
    }
    ui->startId = HIT_SPOIL_HIDE;
    return true;
}

bool sk_confirm(struct pd_ui* ui, struct pd_canvas* c, const char* title, const char* text, const char* yes) {
    const struct page_choice choices[2] = { { yes, HIT_YES }, { "CANCEL", HIT_NO } };
    if (!sk_fits(c)) return false;
    page_ask(ui, c, pd_tr(title), pd_tr(text), choices, HIT_NO);
    return true;
}

bool sk_wrong_game(struct pd_ui* ui, struct pd_canvas* c, const char* text) {
    static const struct page_choice CHOICES[2] = { { "KEEP", HIT_GAME_KEEP }, { "PICK AGAIN", HIT_GAME_AGAIN } };
    if (!sk_fits(c)) return false;
    page_ask(ui, c, pd_tr("WRONG GAME?"), text, CHOICES, HIT_GAME_AGAIN);
    return true;
}

bool sk_notice(struct pd_canvas* c, const char* title, const char* line1, const char* line2) {
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int y = CONTENT_Y + z.strip + z.gap, h = c->h - y, w = c->w - 2 * MARGIN;
    const char* const lines[2] = { line1 ? pd_tr(line1) : "", line2 ? pd_tr(line2) : "" };
    if (!*lines[0] && !*lines[1]) {
        pd_list_box(c, MARGIN, CONTENT_Y, w, c->h - CONTENT_Y);
        sk_text_mid(c, MARGIN + 12, CONTENT_Y, w - 24, c->h - CONTENT_Y, pd_tr(title), PD_MUTED, PD_MUTED_SHADOW, z.title);
        return true;
    }
    page_title(c, pd_tr(title));
    pd_list_box(c, MARGIN, y, w, h);
    const int n = !!*lines[0] + !!*lines[1];
    for (int i = 0, at = y + (h - n * 24) / 2; i < 2; i++) {
        if (!*lines[i]) continue;
        sk_text_mid(c, MARGIN + 12, at, w - 24, 24, lines[i], i ? PD_MUTED : PD_LABEL, i ? PD_MUTED_SHADOW : PD_LABEL_SHADOW, i ? 8 : z.num);
        at += 24;
    }
    return true;
}

bool sk_game_picker(struct pd_ui* ui, struct pd_canvas* c, const struct pd_host_info* host, const char* text, int n, bool overlay) {
    static int seen = -1;
    if (!sk_fits(c)) return false;
    const struct sk_size z = sk_size();
    const int x = MARGIN, w = c->w - 2 * MARGIN, y = CONTENT_Y + z.strip + z.gap, by = c->h - (overlay ? MARGIN : 0) - z.strip;
    const int current = host ? host->gameOptionCurrent : -1, at = ui->focusId - HIT_GAME_OPTION;
    if (overlay) page_back(ui, c);
    page_title(c, pd_tr("WHICH GAME IS THIS?"));
    const int f = pd_list_box(c, x, y, w, by - z.gap - y), ix = x + f, iy = y + f, ih = by - z.gap - y - 2 * f;
    const int words = sk_wrap_lines(c, w - 2 * f - 34, 4, text), head = words * 17 + 14, total = head + n * z.line, iw = w - 2 * f - (total > ih ? 10 : 0);
    ui_add_scroll_hit(ui, ix, iy, iw, ih, HIT_GAME_LIST);
    if (ui->focusId != seen && at == 0) ui->pickerScroll = 0;
    else if (ui->focusId != seen && at > 0 && at < n) ui->pickerScroll = ui_scroll_to(ui->pickerScroll, head + at * z.line, z.line, ih);
    seen = ui->focusId;
    ui->pickerScroll = ui_clamp_scroll(ui->pickerScroll, total, ih);
    if (ui->startId < 0 || overlay) ui->startId = HIT_GAME_OPTION + (current >= 0 && current < n ? current : 0);
    pd_clip(c, ix, iy, iw, ih);
    pd_text_wrap(c, ix + 12, iy + 7 - ui->pickerScroll, iw - 24, 17, 4, text, PD_MUTED, PD_MUTED_SHADOW);
    for (int i = 0; i < n; i++) {
        const int ry = iy + head + i * z.line - ui->pickerScroll, id = HIT_GAME_OPTION + i;
        if (ry + z.line <= iy) continue;
        if (ry >= iy + ih) break;
        const bool pressed = ui->pressedId == id || at == i;
        const struct sk_ink ink = sk_row_face(c, ix, ry, iw, z.line, i == current || pressed, pressed);
        sk_text(c, ix + 12, ry, z.line, iw - 24, host->gameOptions[i], ink.text, ink.shadow, z.num);
        const int top = ry < iy ? iy : ry, bottom = ry + z.line > iy + ih ? iy + ih : ry + z.line;
        ui_add_scroll_hit(ui, ix, top, iw, bottom - top, id);
    }
    pd_unclip(c);
    ui_list_rail(ui, c, x + w - f, iy, ih, ui->pickerScroll, total);
    sk_chip(ui, c, x, by, w, z.strip, pd_tr("NONE OF THESE"), false, false, HIT_GAME_NONE);
    return true;
}
