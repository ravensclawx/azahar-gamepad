/* Azahar's GamePad app: its waiting screen, as wup-azahar's own picture on the GamePad while no game runs
 * (src/citra_qt/wiiu_gamepad/gamepad_splash.cpp): black, Azahar's logo in the middle, and under it, in white, what to
 * do. main.c draws it (app_draw_waiting) while no computer streams. */
#include "azahar_logo.h"

static void app_draw_waiting(int wifi) {
    px_t *scr = wup_screen();
    gfx_fill(0, 0, GFX_W, GFX_H, RGB(0, 0, 0));
    /* the logo and the two lines under it, centred together (wup-azahar's picture on the GamePad is laid out the same) */
    const int gap = 28, line = 28;
    int top = (GFX_H - (AZAHAR_LOGO_SIZE + gap + 2 * line + 4)) / 2, lx = (GFX_W - AZAHAR_LOGO_SIZE) / 2;
    for (int y = 0; y < AZAHAR_LOGO_SIZE; y++)
        memcpy(&scr[(top + y) * GFX_W + lx], &azahar_logo[y * AZAHAR_LOGO_SIZE], AZAHAR_LOGO_SIZE * sizeof(px_t));
    const char *a = wifi ? "Start Azahar on your computer" : "Connect to Wi-Fi in the Homebrew Menu";
    int y = top + AZAHAR_LOGO_SIZE + gap;
    gfx_text_c(&font_label, GFX_W / 2, y + font_label.ascent, a, RGB(255, 255, 255));
    gfx_text_c(&font_label, GFX_W / 2, y + line + 4 + font_label.ascent, "to get started", RGB(255, 255, 255));
    gfx_present_all();
}
