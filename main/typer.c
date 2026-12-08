// SPDX-License-Identifier: MIT
#include "typer.h"
#include <string.h>

#define SHIFT 0x02

int tdk_ascii_key(char c, uint16_t *param)
{
    uint8_t u = 0, m = 0;
    if (c >= 'a' && c <= 'z') u = (uint8_t)(0x04 + c - 'a');
    else if (c >= 'A' && c <= 'Z') { u = (uint8_t)(0x04 + c - 'A'); m = SHIFT; }
    else if (c >= '1' && c <= '9') u = (uint8_t)(0x1E + c - '1');
    else if (c == '0') u = 0x27;
    else if (c == ' ') u = 0x2C;
    else {
        static const char un[] = "-=[]\\;'`,./", sh[] = "_+{}|:\"~<>?";
        static const uint8_t uu[] = { 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38 };
        static const char num[] = "!@#$%^&*()";
        const char *p;
        if (c && (p = strchr(un, c))) u = uu[p - un];
        else if (c && (p = strchr(sh, c))) { u = uu[p - sh]; m = SHIFT; }
        else if (c && (p = strchr(num, c))) { u = (uint8_t)(p - num == 9 ? 0x27 : 0x1E + (p - num)); m = SHIFT; }
        else return -1;
    }
    *param = (uint16_t)((m << 8) | u);
    return 0;
}

void tdk_typer_start(tdk_typer_t *t, const char *text)
{
    memset(t, 0, sizeof *t);
    strncpy(t->buf, text, TDK_TEXT_LEN - 1);
    t->active = t->buf[0] != 0;
}

void tdk_typer_stop(tdk_typer_t *t) { t->active = 0; t->down = 0; }
int tdk_typer_active(const tdk_typer_t *t) { return t->active; }

int tdk_typer_step(tdk_typer_t *t, tdk_action_t *a, int *press)
{
    if (!t->active) return 0;
    if (t->down) {   // release the key that is down
        t->down = 0; *a = t->cur; *press = 0;
        if (t->pos >= TDK_TEXT_LEN || !t->buf[t->pos]) t->active = 0;
        return 1;
    }
    for (;;) {
        char c = t->buf[t->pos++];
        if (!c) { t->active = 0; return 0; }
        uint16_t p;
        if (tdk_ascii_key(c, &p) != 0) continue;   // validated away already; skip anyway
        t->cur = (tdk_action_t){ .type = TDK_ACT_KEY, .param = p };
        t->down = 1; *a = t->cur; *press = 1;
        return 1;
    }
}
