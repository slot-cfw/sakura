enum { SK_PAPER = 0xF8F8F8 };

const uint32_t* sk_lit(const uint32_t* px, int from) {
    static uint32_t lit[PD_SPRITE * PD_SPRITE], raw[PD_SPRITE * PD_SPRITE];
    static short queue[PD_SPRITE * PD_SPRITE];
    static bool outside[PD_SPRITE * PD_SPRITE];
    static int size;
    if (!px || !ui_game || !ui_game->cfg || !ui_game->cfg->gb || from > PD_SPRITE || !sk_dark()) return px;
    const int n = from * from;
    if (size == from && !memcmp(raw, px, (size_t) n * sizeof *px)) return lit;
    size = from;
    memcpy(raw, px, (size_t) n * sizeof *px);
    memset(outside, 0, sizeof outside);
    int head = 0, tail = 0;
    for (int i = 0; i < from; i++) {
        const int edge[4] = { i, n - from + i, i * from, i * from + from - 1 };
        for (int k = 0; k < 4; k++)
            if (px[edge[k]] & 0xFF000000u && !outside[edge[k]]) outside[edge[k]] = true, queue[tail++] = (short) edge[k];
    }
    while (head < tail) {
        const int at = queue[head++], x = at % from, y = at / from;
        const int next[4] = { x ? at - 1 : -1, x < from - 1 ? at + 1 : -1, y ? at - from : -1, y < from - 1 ? at + from : -1 };
        for (int k = 0; k < 4; k++)
            if (next[k] >= 0 && px[next[k]] & 0xFF000000u && !outside[next[k]]) outside[next[k]] = true, queue[tail++] = (short) next[k];
    }
    for (int i = 0; i < n; i++) {
        const int x = i % from, y = i / from;
        lit[i] = px[i];
        if (!(px[i] & 0xFF000000u)) continue;
        bool rim = !outside[i];
        for (int dy = -1; dy <= 1 && !rim; dy++)
            for (int dx = -1; dx <= 1 && !rim; dx++)
                rim = x + dx >= 0 && x + dx < from && y + dy >= 0 && y + dy < from && !outside[i + dy * from + dx];
        if (rim) lit[i] = SK_PAPER;
    }
    return lit;
}
