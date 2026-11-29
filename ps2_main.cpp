// Angry Birds Rio para PS2 - capa de PlayStation 2: pantallas, dibujo (gsKit), mando, mouse USB, teclado USB y memory card.  El juego vive en game.cpp.
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <libpad.h>
#include <libmc.h>
#include <libmouse.h>
#include <libkbd.h>
#include <gsKit.h>
#include <dmaKit.h>
#include "game.h"
#include "ab_sprites.h"
extern "C" {
extern unsigned char ab_atlas[]; extern unsigned char ab_back[]; extern unsigned char ab_mid[]; extern unsigned char ab_front[];
extern unsigned char ab_title[]; extern unsigned char ab_levels[]; extern unsigned char ab_bg[]; extern unsigned char ab_font[];
extern unsigned char usbd_irx[]; extern unsigned int size_usbd_irx; extern unsigned char ps2mouse_irx[]; extern unsigned int size_ps2mouse_irx;
extern unsigned char ps2kbd_irx[]; extern unsigned int size_ps2kbd_irx;
}
static const float SW = 640.f, SH = 448.f;           // pantalla virtual
static const float SC = 2.f / 3.f, OY = 24.f;        // escenario 960x600 -> 640x400, bajado 24 px para centrarlo
static GSGLOBAL* gs; static float kx = 1.f, ky = 1.f;
static char padBuf[256] __attribute__((aligned(64)));
static GSTEXTURE tAtlas, tFont, tBack, tMid, tFront, tTitle, tLevels, tBg;

static u64 rgba(int r, int g, int b, int a) { return GS_SETREG_RGBAQ(r, g, b, a, 0x00); }
static const u64 WHITE = GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00);

// ---------------------------------------------------------------- texturas: atlas y fuente quedan siempre en la memoria de video; el resto comparte un bloque
static u32 poolBase = 0, transBase = 0;
static void mkTex(GSTEXTURE& t, const unsigned char* data, int w, int h, int psm, u32 vram) {
    memset(&t, 0, sizeof(t)); t.Width = w; t.Height = h; t.PSM = psm; t.Filter = GS_FILTER_LINEAR;
    int bytes = w * h * (psm == GS_PSM_CT16 ? 2 : 4);
    t.Mem = (u32*)memalign(128, bytes); memcpy(t.Mem, data, bytes); t.Vram = vram;
}
static u32 asz(int w, int h, int psm) { return (gsKit_texture_size(w, h, psm) + 8191) & ~8191u; }
enum { SET_TITLE, SET_LEVELS, SET_BG, SET_GAME };
static int loadedSet = -1;
static void useSet(int s) {
    if (loadedSet == s) return;
    loadedSet = s;
    if (s == SET_TITLE) gsKit_texture_upload(gs, &tTitle);
    else if (s == SET_LEVELS) gsKit_texture_upload(gs, &tLevels);
    else if (s == SET_BG) gsKit_texture_upload(gs, &tBg);
    else { gsKit_texture_upload(gs, &tBack); gsKit_texture_upload(gs, &tMid); gsKit_texture_upload(gs, &tFront); }
}

// ---------------------------------------------------------------- primitivas
static void rect(float x1, float y1, float x2, float y2, u64 col) { gsKit_prim_sprite(gs, x1 * kx, y1 * ky, x2 * kx, y2 * ky, 2, col); }
static void quadUV(GSTEXTURE& t, float x1, float y1, float x2, float y2, float u1, float v1, float u2, float v2, u64 col = WHITE) {
    x1 *= kx; x2 *= kx; y1 *= ky; y2 *= ky;
    gsKit_prim_triangle_texture(gs, &t, x1, y1, u1, v1, x2, y1, u2, v1, x1, y2, u1, v2, 1, col);
    gsKit_prim_triangle_texture(gs, &t, x2, y1, u2, v1, x2, y2, u2, v2, x1, y2, u1, v2, 1, col);
}
// dibuja un cuadro del atlas con su origen en (X,Y) de pantalla, girado ang grados
static void spr(int id, int fr, float X, float Y, float angDeg, float scale = 1.f, float flipx = 1.f) {
    if (fr >= SPR_NFRAMES[id]) fr = SPR_NFRAMES[id] - 1;
    const SprFrame& f = SPR_TAB[id][fr];
    float a = angDeg * 3.14159265f / 180.f, c = cosf(a), s = sinf(a);
    float lx[4] = { f.ox, f.ox + f.w, f.ox, f.ox + f.w }, ly[4] = { f.oy, f.oy, f.oy + f.h, f.oy + f.h }, P[4][2];
    for (int i = 0; i < 4; i++) { float px = lx[i] * scale * flipx, py = ly[i] * scale; P[i][0] = (X + px * c - py * s) * kx; P[i][1] = (Y + px * s + py * c) * ky; }
    float u1 = f.u, v1 = f.v, u2 = f.u + f.w, v2 = f.v + f.h;
    gsKit_prim_triangle_texture(gs, &tAtlas, P[0][0], P[0][1], u1, v1, P[1][0], P[1][1], u2, v1, P[2][0], P[2][1], u1, v2, 1, WHITE);
    gsKit_prim_triangle_texture(gs, &tAtlas, P[1][0], P[1][1], u2, v1, P[3][0], P[3][1], u2, v2, P[2][0], P[2][1], u1, v2, 1, WHITE);
}
static void thickLine(float x1, float y1, float x2, float y2, float w, u64 col) {          // goma de la honda
    float dx = x2 - x1, dy = y2 - y1, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.5f) return;
    float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    gsKit_prim_triangle(gs, (x1 + nx) * kx, (y1 + ny) * ky, (x1 - nx) * kx, (y1 - ny) * ky, (x2 + nx) * kx, (y2 + ny) * ky, 1, col);
    gsKit_prim_triangle(gs, (x2 + nx) * kx, (y2 + ny) * ky, (x1 - nx) * kx, (y1 - ny) * ky, (x2 - nx) * kx, (y2 - ny) * ky, 1, col);
}
// ---- texto con la fuente propia (ASCII 32..126; indice 95 = estrella dorada, 96 = estrella gris)
static float glyphAdv(int idx) { return (float)FONT_ADV[idx]; }
static float textW(const char* s, float sc) { float w = 0; for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; w += glyphAdv(c - 32) * sc; } return w; }
static void glyph(int idx, float x, float y, float sc) {
    float u = (float)((idx % FONT_COLS) * FONT_CW), v = (float)((idx / FONT_COLS) * FONT_CH);
    quadUV(tFont, x, y, x + FONT_CW * sc, y + FONT_CH * sc, u, v, u + FONT_CW, v + FONT_CH);
}
static void text(const char* s, float x, float y, float sc, bool center = false) {          // (x,y) = esquina superior izquierda (o centro horizontal)
    if (center) x -= textW(s, sc) / 2;
    for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = '?'; glyph(c - 32, x, y, sc); x += glyphAdv(c - 32) * sc; }
}

// ---------------------------------------------------------------- guardado en la memory card (ranura 1)
// NO hay autoguardado: todo vive en memoria y solo se escribe cuando el jugador toca el disquete.
struct SaveData { char magic[4]; int version; char name[16]; unsigned char stars[20]; unsigned char opts[4]; };   // opts: 0 sonido, 1 musica, 2 modo (0 consola, 1 clasico)
static SaveData sv; static bool mcOK = false, hasCardSave = false, dirty = false;
enum { FIO_RD = 0x0001, FIO_WR = 0x0002, FIO_CREAT = 0x0200, FIO_TRUNC = 0x0400 };
static int mcResult() { int cmd = 0, res = 0; mcSync(0, &cmd, &res); return res; }
static void saveClear() { memset(&sv, 0, sizeof(sv)); memcpy(sv.magic, "ABR1", 4); sv.version = 2; sv.opts[0] = 1; sv.opts[1] = 1; sv.opts[2] = 0; }
static bool cardPresent() {                                    // 0 o -1: hay tarjeta; menos de -1: no hay o no esta formateada
    int type = 0, freeKb = 0, fmt = 0;
    mcGetInfo(0, 0, &type, &freeKb, &fmt);
    return mcResult() >= -1;
}
static void saveInit() { saveClear(); if (mcInit(MC_TYPE_MC) < 0) return; mcOK = cardPresent(); }
static bool saveLoad() {                                       // acepta partidas de la 1.1 (44 bytes) y de la 1.2 (48 bytes)
    if (!mcOK) return false;
    mcOpen(0, 0, "ANGRYBIRDSRIO/jugador.dat", FIO_RD);
    int fd = mcResult();
    if (fd < 0) return false;
    unsigned char buf[64]; memset(buf, 0, sizeof(buf));
    mcRead(fd, buf, (int)sizeof(buf)); int n = mcResult();
    mcClose(fd); mcResult();
    if (n < 44 || memcmp(buf, "ABR1", 4) != 0) return false;
    SaveData tmp; saveClear(); tmp = sv; memcpy(&tmp, buf, 44);
    if (n >= (int)sizeof(SaveData) && tmp.version >= 2) memcpy(tmp.opts, buf + 44, 4); else { tmp.opts[0] = 1; tmp.opts[1] = 1; tmp.opts[2] = 0; }
    tmp.version = 2; tmp.name[15] = 0; sv = tmp; return true;
}
static bool saveWrite() {
    mcOK = cardPresent();
    if (!mcOK) return false;
    mcMkDir(0, 0, "ANGRYBIRDSRIO"); mcResult();                    // si ya existe da error y no importa
    mcOpen(0, 0, "ANGRYBIRDSRIO/jugador.dat", FIO_WR | FIO_CREAT | FIO_TRUNC);
    int fd = mcResult();
    if (fd < 0) return false;
    mcWrite(fd, &sv, (int)sizeof(sv)); int w = mcResult();
    mcClose(fd); mcResult();
    return w == (int)sizeof(sv);
}
// aviso corto en pantalla
static char toastTxt[48]; static float toastT = 0;
static void toast(const char* t) { snprintf(toastTxt, sizeof(toastTxt), "%s", t); toastT = 2.5f; }

// ---------------------------------------------------------------- entrada: mando, mouse USB y teclado USB
struct Pad { unsigned btn = 0, edge = 0; float lx = 0, ly = 0, rx = 0; float dx = 0, dy = 0; };
static void readPad(Pad& pad) {
    Pad np; np.btn = pad.btn; int st = padGetState(0, 0);
    if (st == PAD_STATE_STABLE || st == PAD_STATE_FINDCTP1) {
        struct padButtonStatus b;
        if (padRead(0, 0, &b) != 0) {
            unsigned btn = 0xffff ^ b.btns;
            float ax = ((int)b.ljoy_h - 128) / 128.f, ay = ((int)b.ljoy_v - 128) / 128.f, rx = ((int)b.rjoy_h - 128) / 128.f;
            if (fabsf(ax) < 0.2f && fabsf(ay) < 0.2f) { ax = 0; ay = 0; }
            if (fabsf(rx) < 0.25f) rx = 0;
            float dx = 0, dy = 0;
            if (btn & PAD_LEFT) dx = -1;
            if (btn & PAD_RIGHT) dx = 1;
            if (btn & PAD_UP) dy = -1;
            if (btn & PAD_DOWN) dy = 1;
            np.btn = btn; np.edge = btn & ~pad.btn; np.lx = ax; np.ly = ay; np.rx = rx; np.dx = dx; np.dy = dy;
        }
    }
    pad = np;
}
struct Mouse { bool active = false; float x = 320, y = 224; float dx = 0, dy = 0; bool down = false, pressed = false, released = false; };
static Mouse mouse; static float chatT = 0;
// El modo clasico mueve la manito con la palanca izquierda / cruceta (X = clic) SIN depender del USB.
// El mouse USB solo se usa si la consola lo detecto (realOk) y se ignoran datos sospechosos (saltos enormes o el mismo valor para siempre).
static int mStuck = 0, mLastDX = 0, mLastDY = 0, mBtnStuck = 0;
static void readMouse(bool realOk, bool classic, const Pad& pad) {
    float ddx = 0, ddy = 0; bool now = false;
    float sx_ = pad.lx != 0 ? pad.lx : pad.dx, sy_ = pad.ly != 0 ? pad.ly : pad.dy;
    bool padMove = classic && (sx_ != 0 || sy_ != 0);
    if (realOk) {
        PS2MouseData d; memset(&d, 0, sizeof(d)); PS2MouseRead(&d);
        int dx = d.x, dy = d.y;
        if ((dx != 0 || dy != 0) && dx == mLastDX && dy == mLastDY) mStuck++; else mStuck = 0;
        mLastDX = dx; mLastDY = dy;
        if (d.buttons != 0) mBtnStuck++; else mBtnStuck = 0;
        bool junk = mStuck > 45 || dx > 127 || dx < -127 || dy > 127 || dy < -127;      // un mouse HID reporta -127..127 por lectura
        if (!junk) {
            if (!padMove) { ddx = (float)dx; ddy = (float)dy; }
            if (mBtnStuck < 300) now = (d.buttons & PS2MOUSE_BTN1) != 0;
            if (dx != 0 || dy != 0 || d.buttons != 0) mouse.active = true;               // el puntero aparece cuando se mueve o se hace clic
        }
    }
    if (classic) {
        mouse.active = true;
        ddx += sx_ * 7.f; ddy += sy_ * 7.f;
        if (pad.btn & PAD_CROSS) now = true;
    }
    bool was = mouse.down;
    mouse.dx = ddx; mouse.dy = ddy; mouse.x += ddx; mouse.y += ddy;
    mouse.x = fminf(fmaxf(mouse.x, 0.f), SW - 1.f);
    mouse.y = fminf(fmaxf(mouse.y, 0.f), SH - 1.f);
    mouse.down = now; mouse.pressed = now && !was; mouse.released = !now && was;
}
static char keyQ[32]; static int keyN = 0;
static void readKeys() {
    keyN = 0; char c = 0;
    while (keyN < 31 && PS2KbdRead(&c) > 0) keyQ[keyN++] = c;
}
static bool inRect(float px, float py, float x1, float y1, float x2, float y2) { return px >= x1 && px <= x2 && py >= y1 && py <= y2; }
static bool inCircle(float px, float py, float cx, float cy, float r) { return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r; }

// ---------------------------------------------------------------- escena del nivel
static float sx(float X, float cam) { return (X - cam) * SC; }
static float sy(float Y) { return Y * SC + OY; }
static void drawLevel(const Game& g) {
    float cam = g.cx;
    float bx = -cam * 0.128f * SC; float bw = 1024.f * SC, bh = 690.f * SC, by = sy(-180.f);          // fondo: se mueve poco (0.128 del desplazamiento)
    quadUV(tBack, bx, by, bx + bw, by + bh, 0, 0, 512, 256);
    for (auto* v : { &g.dotsOld, &g.dotsNew }) for (auto& d : *v) spr(SPR_ORBIT_POINT, 0, sx(d.x, cam), sy(d.y), 0, d.small ? 0.8f : 1.f);
    float rubW = ((75.f - g.pullDist) / 75.f / 2.f + 0.5f) * 15.f * SC; u64 rub = rgba(49, 21, 10, 0x80);   // color de la goma del original: (49,21,10)
    thickLine(sx(g.bp[0], cam), sy(g.bp[1]), sx(g.pocket[0], cam), sy(g.pocket[1]), rubW, rub);
    spr(SPR_BACKBRANCH, 0, sx(g.bp[0], cam), sy(g.bp[1]), 0);
    float mx = sx(-50.f, cam), my = sy(500.f); quadUV(tMid, mx, my, mx + 2001.f * SC, my + 138.f * SC, 0, 0, 512, 128);
    for (auto& o : g.objs) {                                           // los objetos van en el orden del XML, como en el original
        if (!o.visible || o.broken) continue;
        int fr = o.frame;
        if (o.kind == K_BIRD && o.bird >= 0) { int st = g.birds[o.bird].state; fr = st == B_FLYING ? 1 : (st == B_HIT ? 2 : 0); }
        spr(o.spr, fr, sx(o.x, cam), sy(o.y), o.angle);
    }
    thickLine(sx(g.fp[0], cam), sy(g.fp[1]), sx(g.pocket[0], cam), sy(g.pocket[1]), rubW, rub);
    spr(SPR_FRONTBRANCH, 0, sx(g.fp[0], cam), sy(g.fp[1]), 0);
    if (g.pulling) spr(SPR_SHOOTER_LOADER, 0, sx(g.pocket[0], cam), sy(g.pocket[1]), g.pullAng * 180.f / 3.14159265f);
    float fxs = -fminf(cam * 1.8f, 900.f) * SC; float per = (float)AB_FRONT_PERIOD, fy = sy(480.f);
    float x0 = fxs; while (x0 > 0) x0 -= per;
    for (float x = x0; x < SW; x += per) quadUV(tFront, x, fy, x + AB_FRONT_W, fy + AB_FRONT_H, 0, 0, AB_FRONT_W, AB_FRONT_H);
}
// cartel de fin de nivel: devuelve 1 = continuar, 2 = reintentar (por clic), 0 = nada
static const float END_X1 = 150, END_Y1 = 96, END_X2 = 490, END_Y2 = 340;
static void drawEnd(const Game& g, bool classic) {
    float k = g.phaseT < 0.4f ? g.phaseT / 0.4f : 1.f;
    rect(0, 0, SW, SH, rgba(0, 0, 0, (int)(0x50 * k)));
    rect(END_X1, END_Y1, END_X2, END_Y2, rgba(10, 20, 50, (int)(0x68 * k)));
    text(g.phase == PH_WIN ? "NIVEL COMPLETADO" : "NIVEL FALLIDO", 320, 118, 1.5f, true);
    if (g.phase == PH_WIN) for (int i = 0; i < 3; i++) glyph(i < g.stars ? 95 : 96, 320 - 3 * 40 / 2.f + i * 40.f, 170, 1.8f);
    text(classic ? "CONTINUAR" : "X: CONTINUAR", 320, 262, 1.1f, true); text(classic ? "REINTENTAR" : "TRIANGULO: REINTENTAR", 320, 296, 1.1f, true);
}

// ---------------------------------------------------------------- pantallas
enum Screen { S_NAME, S_TITLE, S_LEVELS, S_LIST, S_OPTIONS, S_CHAT, S_GAME };
static const float LIST_X0 = 150.f, LIST_DX = 100.f, LIST_Y0 = 95.f, LIST_DY = 88.f;      // centros de los botones de la lista (5 x 4)
static const float PLAY_CX = 335.f, PLAY_CY = 290.f, PLAY_R = 75.f;                       // boton "jugar" del titulo (dibujado en la imagen)
static const float GEAR_CX = 600.f, GEAR_CY = 392.f, GEAR_R = 36.f;                       // ruedita de opciones (dibujada en la imagen)
static const float DISK_CX = 596.f, DISK_CY = 42.f, DISK_R = 26.f;                        // disquete (guardar)
static const float BACK_CX = 66.f, BACK_CY = 383.f, BACK_R = 32.f;                        // boton naranja de volver
static const float CHAT_CX = 46.f, CHAT_CY = 62.f, CHAT_R = 28.f;                         // boton redondo del chat (arriba a la izquierda)
static bool levelOpen(int i) { return i < NUM_LEVELS && (i == 0 || sv.stars[i - 1] > 0); }

// ---- pantalla del nombre: teclado en pantalla
static char nameBuf[16]; static int nameLen = 0; static bool lower = false; static int kRow = 0, kCol = 0;
static const char* KROWS[4] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789.-_'" };
static const float KX0 = 100.f, KY0 = 168.f, KW = 44.f, KH = 38.f;
static void keyCenter(int r, int c, float& x, float& y) {
    if (r < 4) { x = KX0 + c * KW + KW / 2; y = KY0 + r * KH + KH / 2; }
    else { x = KX0 + c * 110.f + 55.f; y = KY0 + 4 * KH + 6 + KH / 2; }                      // fila de teclas especiales (4 teclas anchas)
}
static char keyChar(int r, int c) { char ch = KROWS[r][c]; if (lower && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32); return ch; }
static void nameAdd(char ch) { if (nameLen < 12 && ch >= 32 && ch <= 126) { nameBuf[nameLen++] = ch; nameBuf[nameLen] = 0; } }
static void nameDel() { if (nameLen > 0) nameBuf[--nameLen] = 0; }
static bool nameDone() {                                                                           // LISTO: el nombre queda en memoria (se guarda solo con el disquete)
    int a = 0; while (a < nameLen && nameBuf[a] == ' ') a++;
    if (a >= nameLen) return false;
    memset(sv.name, 0, sizeof(sv.name)); snprintf(sv.name, sizeof(sv.name), "%s", nameBuf + a); dirty = true; return true;
}
static const char* SPECIAL[4] = { "Aa", "ESPACIO", "BORRAR", "LISTO" };
static void pressKey(int r, int c, bool& done) {
    if (r < 4) nameAdd(keyChar(r, c));
    else if (c == 0) lower = !lower;
    else if (c == 1) nameAdd(' ');
    else if (c == 2) nameDel();
    else done = nameDone();
}
static void drawName(int hr, int hc, bool classic) {
    text("ESCRIBI TU NOMBRE", 320, 60, 1.5f, true);
    rect(150, 104, 490, 148, rgba(10, 20, 50, 0x70));
    text(nameBuf, 160, 112, 1.3f); float cw = textW(nameBuf, 1.3f); rect(160 + cw + 2, 138, 160 + cw + 16, 141, WHITE);
    for (int r = 0; r < 5; r++) for (int c = 0; c < (r < 4 ? 10 : 4); c++) {
        float cx, cy; keyCenter(r, c, cx, cy); float w = (r < 4 ? KW : 110.f) - 4, h = KH - 4; bool sel = (r == hr && c == hc);
        rect(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, sel ? rgba(255, 190, 40, 0x90) : rgba(10, 20, 50, 0x70));
        char t[12]; if (r < 4) { t[0] = keyChar(r, c); t[1] = 0; } else snprintf(t, sizeof(t), "%s", SPECIAL[c]);
        text(t, cx, cy - 10, r < 4 ? 1.f : 0.9f, true);
    }
    text(classic ? "CLIC: ELEGIR   O: BORRAR   START: LISTO" : "X: ELEGIR   O: BORRAR   START: LISTO", 320, 392, 0.8f, true);
}

// ---- pregunta Si / No (disquete)
static int dlg = 0, dlgSel = 0;                                                               // 0 ninguna, 1 crear partida nueva, 2 guardar
static const float DB_Y1 = 238.f, DB_Y2 = 276.f;
static void drawDialog(bool classic, float mx, float my) {
    rect(0, 0, SW, SH, rgba(0, 0, 0, 0x50)); rect(130, 150, 510, 300, rgba(10, 20, 50, 0x78));
    if (dlg == 1) { text("CREAR UNA PARTIDA NUEVA", 320, 168, 1.2f, true); text("EN LA MEMORY CARD?", 320, 196, 1.2f, true); }
    else { text("GUARDAR EL PROGRESO", 320, 168, 1.2f, true); text("EN LA MEMORY CARD?", 320, 196, 1.2f, true); }
    bool hSi = classic ? inRect(mx, my, 190, DB_Y1, 300, DB_Y2) : dlgSel == 0, hNo = classic ? inRect(mx, my, 340, DB_Y1, 450, DB_Y2) : dlgSel == 1;
    rect(190, DB_Y1, 300, DB_Y2, hSi ? rgba(255, 190, 40, 0x90) : rgba(60, 80, 120, 0x80)); text("SI", 245, DB_Y1 + 6, 1.2f, true);
    rect(340, DB_Y1, 450, DB_Y2, hNo ? rgba(255, 190, 40, 0x90) : rgba(60, 80, 120, 0x80)); text("NO", 395, DB_Y1 + 6, 1.2f, true);
}
static void openDisk() {                                                                      // toca el disquete
    mcOK = cardPresent();
    if (!mcOK) { toast("NO HAY MEMORY CARD"); return; }
    hasCardSave = hasCardSave || false; dlg = hasCardSave ? 2 : 1; dlgSel = 0;
}
static void answerDialog(bool yes) {
    int kind = dlg; dlg = 0;
    if (!yes) return;
    if (saveWrite()) { hasCardSave = true; dirty = false; toast(kind == 1 ? "PARTIDA CREADA Y GUARDADA" : "PROGRESO GUARDADO"); }
    else toast("NO SE PUDO GUARDAR");
}


// ---- pantalla del chat online (todavia en desarrollo): aviso + cajas que se apilan como una obra
static void drawChat(float t) {
    rect(190, 396, 450, 404, rgba(20, 30, 50, 0xA0));                                       // suelo de la obra
    static const float SX[6] = { 275, 320, 365, 297.5f, 342.5f, 320 }, SY[6] = { 374, 374, 374, 330, 330, 286 };
    const float CYCLE = 6 * 0.8f + 2.2f; float tl = fmodf(t, CYCLE);
    for (int k = 0; k < 6; k++) {
        float dtk = tl - 0.8f * k; if (dtk < 0) continue;
        float y;
        if (dtk < 0.45f) { float u = dtk / 0.45f; y = SY[k] - 170.f * (1.f - u * u); }
        else { float b = dtk - 0.45f; y = SY[k] - 9.f * expf(-b * 9.f) * fabsf(sinf(b * 16.f)); }
        spr(SPR_WOOD_BOX_B, 0, SX[k], y, 0);
    }
    float hop = fabsf(sinf(t * 4.5f)) * 5.f;                                                  // dos cerditos constructores martillando a los costados
    spr(SPR_PIG_BUILDER, 0, 205, 396 - hop, -6.f + 9.f * sinf(t * 9.f), 1.f, 1.f);
    spr(SPR_PIG_BUILDER, 0, 435, 396 - fabsf(sinf(t * 4.5f + 1.1f)) * 5.f, 6.f - 9.f * sinf(t * 9.f + 1.7f), 1.f, -1.f);
    rect(50, 36, 590, 176, rgba(10, 20, 50, 0x78));
    text("CHAT ONLINE", 320, 46, 1.6f, true);
    text("ESTE NUEVO CHAT ONLINE ESTA SIENDO", 320, 90, 0.95f, true);
    text("DESARROLLADO. COMPRUEBA SI HAY UNA", 320, 112, 0.95f, true);
    text("NUEVA ACTUALIZACION.", 320, 134, 0.95f, true);
}

// ---- opciones
static const float OPT_X1 = 110.f, OPT_X2 = 530.f, OPT_Y0 = 100.f, OPT_DY = 56.f, OPT_H = 44.f;
static void drawOptions(int sel, int hoverRow, bool classic, bool okUsb, bool okMouse, bool haveMouse, int nMouse, bool okKbd, bool haveKbd, const Pad& pad) {
    text("OPCIONES", 320, 30, 1.7f, true);
    const char* label[3] = { "SONIDO", "MUSICA", "MODO" };
    for (int i = 0; i < 3; i++) {
        float y = OPT_Y0 + i * OPT_DY; rect(OPT_X1, y, OPT_X2, y + OPT_H, (classic ? i == hoverRow : i == sel) ? rgba(255, 190, 40, 0x80) : rgba(10, 20, 50, 0x70));
        text(label[i], OPT_X1 + 14, y + 10, 1.2f);
        const char* v = i < 2 ? (sv.opts[i] ? "SI" : "NO") : (sv.opts[2] ? "CLASICO (MANITO)" : "CONSOLA (MANDO)");
        text(v, OPT_X2 - 14 - textW(v, 1.2f), y + 10, 1.2f);
    }
    char l1[64], l2[64], l3[64], l4[80], l5[80];
    snprintf(l1, sizeof(l1), "USB: %s", okUsb ? "CARGADO" : "NO CARGO");
    snprintf(l2, sizeof(l2), "MOUSE: %s", !okMouse ? "MODULO NO CARGO" : (!haveMouse ? "NO INICIO" : (nMouse > 0 ? "DETECTADO" : "NO DETECTADO")));
    snprintf(l3, sizeof(l3), "TECLADO: %s", !okKbd ? "MODULO NO CARGO" : (haveKbd ? "LISTO" : "NO INICIO"));
    snprintf(l4, sizeof(l4), "PALANCA: %d %d   CRUCETA: %d %d", (int)(pad.lx * 100), (int)(pad.ly * 100), (int)pad.dx, (int)pad.dy);
    snprintf(l5, sizeof(l5), "MODO: %s   MANITA: %d %d", classic ? "CLASICO" : "CONSOLA", (int)mouse.x, (int)mouse.y);
    rect(110, 262, 530, 372, rgba(10, 20, 50, 0x60)); text("DIAGNOSTICO", 320, 264, 0.8f, true);
    text(l1, 124, 282, 0.8f); text(l2, 124, 298, 0.8f); text(l3, 124, 314, 0.8f); text(l4, 124, 330, 0.8f); text(l5, 124, 346, 0.8f);
    text(classic ? "CLIC: CAMBIAR   O: VOLVER" : "ARRIBA/ABAJO: ELEGIR   X: CAMBIAR   O: VOLVER", 320, 386, 0.75f, true);
}

int main(int, char**) {
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL); SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL); SifLoadModule("rom0:MCSERV", 0, NULL);
    // modulos USB (mouse y teclado). Si alguno no carga, no se llama a su biblioteca (esperaria para siempre)
    int ret = 0;
    int idUsb = SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret); bool okUsb = (idUsb >= 0 && ret != 1);
    int idKbd = okUsb ? SifExecModuleBuffer(ps2kbd_irx, size_ps2kbd_irx, 0, NULL, &ret) : -1; bool okKbd = (idKbd >= 0 && ret != 1);
    int idMouse = okUsb ? SifExecModuleBuffer(ps2mouse_irx, size_ps2mouse_irx, 0, NULL, &ret) : -1; bool okMouse = (idMouse >= 0 && ret != 1);
    padInit(0); padPortOpen(0, 0, padBuf);
    bool haveMouse = okMouse && (PS2MouseInit() >= 0), haveKbd = okKbd && (PS2KbdInit() >= 0);
    if (haveMouse) PS2MouseSetReadMode(PS2MOUSE_READMODE_DIFF);
    if (haveKbd) { PS2KbdSetReadmode(PS2KBD_READMODE_NORMAL); PS2KbdSetBlockingMode(PS2KBD_NONBLOCKING); }
    saveInit(); hasCardSave = saveLoad();                       // si hay una partida guardada se carga sola; NO se guarda nada solo
    gs = gsKit_init_global(); gs->PrimAlphaEnable = GS_SETTING_ON; gs->ZBuffering = GS_SETTING_OFF; gs->DoubleBuffering = GS_SETTING_ON;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs); gsKit_mode_switch(gs, GS_ONESHOT); gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    kx = gs->Width / SW; ky = gs->Height / SH;
    const float dt = (gs->Mode == GS_MODE_PAL) ? (1.f / 50.f) : (1.f / 60.f);
    // memoria de video: [atlas][fuente] fijos + un bloque compartido (titulo / selector / fondo / escenario del juego)
    u32 oAtlas = 0, oFont = oAtlas + asz(AB_ATLAS_W, AB_ATLAS_H, GS_PSM_CT32), oTrans = oFont + asz(FONT_W, FONT_H, GS_PSM_CT32);
    u32 oBack = oTrans, oMid = oBack + asz(512, 256, GS_PSM_CT16), oFront = oMid + asz(512, 128, GS_PSM_CT16);
    u32 szGame = (oFront + asz(AB_FRONT_W, AB_FRONT_H, GS_PSM_CT32)) - oTrans, szScr = asz(640, 448, GS_PSM_CT16);
    poolBase = gsKit_vram_alloc(gs, oTrans + (szGame > szScr ? szGame : szScr), GSKIT_ALLOC_USERBUFFER); transBase = poolBase + oTrans;
    mkTex(tAtlas, ab_atlas, AB_ATLAS_W, AB_ATLAS_H, GS_PSM_CT32, poolBase + oAtlas); mkTex(tFont, ab_font, FONT_W, FONT_H, GS_PSM_CT32, poolBase + oFont);
    mkTex(tBack, ab_back, 512, 256, GS_PSM_CT16, poolBase + oBack); mkTex(tMid, ab_mid, 512, 128, GS_PSM_CT16, poolBase + oMid);
    mkTex(tFront, ab_front, AB_FRONT_W, AB_FRONT_H, GS_PSM_CT32, poolBase + oFront);
    mkTex(tTitle, ab_title, 640, 448, GS_PSM_CT16, transBase); mkTex(tLevels, ab_levels, 640, 448, GS_PSM_CT16, transBase); mkTex(tBg, ab_bg, 640, 448, GS_PSM_CT16, transBase);
    gsKit_texture_upload(gs, &tAtlas); gsKit_texture_upload(gs, &tFont);
    static Game game; Pad pad; float acc = 0; int curLevel = 0; bool dragging = false, panning = false, winRec = false; float panAcc = 0; int listSel = 0, optSel = 0, nMouse = 0;
    Screen screen = S_NAME;
    if (hasCardSave && sv.name[0] != 0) { screen = S_TITLE; snprintf(nameBuf, sizeof(nameBuf), "%s", sv.name); nameBuf[12] = 0; nameLen = (int)strlen(nameBuf); }
    for (;;) {
        readPad(pad); bool classic = sv.opts[2] != 0;
        static int enumT = 0; if (haveMouse && (enumT++ % 30) == 0) nMouse = (int)PS2MouseEnum();
        readMouse(haveMouse && nMouse > 0, classic, pad); if (haveKbd) readKeys();
        Pad nav = pad;                                              // el modo clasico usa la palanca para mover la manito, no para navegar
        if (classic) { nav.lx = nav.ly = nav.dx = nav.dy = 0; nav.edge &= ~(unsigned)PAD_CROSS; }
        bool click = mouse.released;                                // clic = soltar el boton (mouse o X en modo clasico)
        float mxp = mouse.x, myp = mouse.y;
        if (toastT > 0) toastT -= dt;
        gsKit_clear(gs, rgba(0x20, 0x40, 0x60, 0x80));
        bool menuPointer = true;                                    // la manito usa el dedo en los menus y la mano en el juego
        const bool dlgActive = (dlg != 0);                          // la pregunta estaba abierta al empezar el cuadro: este cuadro no toca nada mas
        if (dlg) {                                                  // pregunta Si/No: tiene prioridad sobre todo
            static int repD = 0; float ax = nav.dx != 0 ? nav.dx : nav.lx;
            if (fabsf(ax) > 0.5f && repD == 0) { dlgSel = 1 - dlgSel; repD = 12; } if (fabsf(ax) <= 0.5f) repD = 0; else if (repD > 0) repD--;
            bool yes = false, no = false;
            if (nav.edge & PAD_CROSS) { if (dlgSel == 0) yes = true; else no = true; }
            if (pad.edge & (PAD_CIRCLE | PAD_TRIANGLE)) no = true;
            if (click && inRect(mxp, myp, 190, DB_Y1, 300, DB_Y2)) yes = true;
            if (click && inRect(mxp, myp, 340, DB_Y1, 450, DB_Y2)) no = true;
            if (yes) answerDialog(true); else if (no) answerDialog(false);
        }
        if (screen == S_NAME) {
            useSet(SET_BG); quadUV(tBg, 0, 0, SW, SH, 0, 0, 640, 448);
            for (int i = 0; i < keyN; i++) {                         // teclado fisico
                char c = keyQ[i]; bool d = false;
                if (c == 8 || c == 127) nameDel();
                else if (c == 10 || c == 13) { d = nameDone(); if (d) screen = S_TITLE; }
                else nameAdd(c);
            }
            static int rep = 0; int mvx = 0, mvy = 0;
            float ax = nav.dx != 0 ? nav.dx : nav.lx, ay = nav.dy != 0 ? nav.dy : nav.ly;
            if (fabsf(ax) > 0.5f) mvx = ax > 0 ? 1 : -1;
            if (fabsf(ay) > 0.5f) mvy = ay > 0 ? 1 : -1;
            if ((mvx || mvy) && rep == 0) {
                rep = 10; kCol += mvx; kRow += mvy;
                if (kRow < 0) kRow = 4;
                if (kRow > 4) kRow = 0;
                int mc_ = kRow < 4 ? 10 : 4;
                if (kCol < 0) kCol = mc_ - 1;
                if (kCol >= mc_) kCol = 0;
            }
            if (!mvx && !mvy) rep = 0; else if (rep > 0) rep--;
            if (kRow == 4 && kCol > 3) kCol = 3;
            int hr = classic ? -1 : kRow, hc = classic ? -1 : kCol;
            for (int r = 0; r < 5; r++) for (int c = 0; c < (r < 4 ? 10 : 4); c++) {
                float cx, cy; keyCenter(r, c, cx, cy); float w = (r < 4 ? KW : 110.f) / 2, h = KH / 2;
                if (mouse.active && !dlgActive && inRect(mxp, myp, cx - w, cy - h, cx + w, cy + h)) { hr = r; hc = c; if (click) { kRow = r; kCol = c; bool d = false; pressKey(r, c, d); if (d) screen = S_TITLE; } }
            }
            if (!dlgActive && (nav.edge & PAD_CROSS)) { bool d = false; pressKey(kRow, kCol, d); if (d) screen = S_TITLE; }
            if (pad.edge & PAD_CIRCLE) nameDel();
            if (pad.edge & PAD_START) { if (nameDone()) screen = S_TITLE; }
            drawName(hr, hc, classic);
        } else if (screen == S_TITLE) {
            useSet(SET_TITLE); quadUV(tTitle, 0, 0, SW, SH, 0, 0, 640, 448);
            char who[40]; snprintf(who, sizeof(who), "JUGADOR: %s", sv.name); text(who, 10, 6, 0.9f);
            spr(SPR_DISK_ICON, 0, DISK_CX, DISK_CY, 0); spr(SPR_CHAT_ICON, 0, CHAT_CX, CHAT_CY, 0);
            if (!classic) text("X: JUGAR   TRIANGULO: OPCIONES   CUADRADO: GUARDAR   O: CHAT", 320, 424, 0.62f, true);
            if (!dlgActive) {
                if ((nav.edge & (PAD_CROSS | PAD_START)) || (click && inCircle(mxp, myp, PLAY_CX, PLAY_CY, PLAY_R))) screen = S_LEVELS;
                else if ((pad.edge & PAD_TRIANGLE) || (click && inCircle(mxp, myp, GEAR_CX, GEAR_CY, GEAR_R))) { screen = S_OPTIONS; optSel = 0; }
                else if ((pad.edge & PAD_SQUARE) || (click && inCircle(mxp, myp, DISK_CX, DISK_CY, DISK_R))) openDisk();
                else if ((pad.edge & PAD_CIRCLE) || (click && inCircle(mxp, myp, CHAT_CX, CHAT_CY, CHAT_R))) { screen = S_CHAT; chatT = 0; }
            }
        } else if (screen == S_LEVELS) {
            useSet(SET_LEVELS); quadUV(tLevels, 0, 0, SW, SH, 0, 0, 640, 448);
            if ((nav.edge & PAD_CROSS) || (click && inRect(mxp, myp, AB_CARD_X1, AB_CARD_Y1, AB_CARD_X2, AB_CARD_Y2))) screen = S_LIST;
            else if ((pad.edge & (PAD_CIRCLE | PAD_TRIANGLE)) || (click && inCircle(mxp, myp, BACK_CX, BACK_CY, BACK_R))) screen = S_TITLE;
        } else if (screen == S_CHAT) {
            useSet(SET_BG); quadUV(tBg, 0, 0, SW, SH, 0, 0, 640, 448);
            chatT += dt; drawChat(chatT); spr(SPR_BACK_BTN, 0, BACK_CX, BACK_CY, 0);
            if ((pad.edge & (PAD_CIRCLE | PAD_TRIANGLE)) || (click && inCircle(mxp, myp, BACK_CX, BACK_CY, BACK_R))) screen = S_TITLE;
        } else if (screen == S_OPTIONS) {
            useSet(SET_BG); quadUV(tBg, 0, 0, SW, SH, 0, 0, 640, 448);
            static int repO = 0; float ay = nav.dy != 0 ? nav.dy : nav.ly;
            if (fabsf(ay) > 0.5f && repO == 0) { optSel = (optSel + (ay > 0 ? 1 : 2)) % 3; repO = 10; } if (fabsf(ay) <= 0.5f) repO = 0; else if (repO > 0) repO--;
            int toggle = -1; if (nav.edge & PAD_CROSS) toggle = optSel;
            for (int i = 0; i < 3; i++) if (click && inRect(mxp, myp, OPT_X1, OPT_Y0 + i * OPT_DY, OPT_X2, OPT_Y0 + i * OPT_DY + OPT_H)) { optSel = i; toggle = i; }
            if (toggle >= 0) { sv.opts[toggle] = sv.opts[toggle] ? 0 : 1; dirty = true; }
            int hoverRow = -1;
            for (int i = 0; i < 3; i++) if (inRect(mxp, myp, OPT_X1, OPT_Y0 + i * OPT_DY, OPT_X2, OPT_Y0 + i * OPT_DY + OPT_H)) hoverRow = i;
            drawOptions(optSel, hoverRow, classic, okUsb, okMouse, haveMouse, nMouse, okKbd, haveKbd, pad);
            spr(SPR_BACK_BTN, 0, BACK_CX, BACK_CY, 0);
            if ((pad.edge & (PAD_CIRCLE | PAD_TRIANGLE)) || (click && inCircle(mxp, myp, BACK_CX, BACK_CY, BACK_R))) screen = S_TITLE;
        } else if (screen == S_LIST) {
            useSet(SET_BG); quadUV(tBg, 0, 0, SW, SH, 0, 0, 640, 448);
            text("SMUGGLER'S DEN", 320, 22, 1.6f, true);
            static int rep2 = 0; int mvx = 0, mvy = 0; float ax = nav.dx != 0 ? nav.dx : nav.lx, ay = nav.dy != 0 ? nav.dy : nav.ly;
            if (fabsf(ax) > 0.5f) mvx = ax > 0 ? 1 : -1;
            if (fabsf(ay) > 0.5f) mvy = ay > 0 ? 1 : -1;
            if ((mvx || mvy) && rep2 == 0) {
                rep2 = 10; int c = listSel % 5 + mvx, r = listSel / 5 + mvy;
                if (c < 0) c = 4;
                if (c > 4) c = 0;
                if (r < 0) r = 3;
                if (r > 3) r = 0;
                listSel = r * 5 + c;
            }
            if (!mvx && !mvy) rep2 = 0; else if (rep2 > 0) rep2--;
            int hover = -1;
            const SprFrame& bf = SPR_TAB[SPR_LIST_BTN][0]; float hw = bf.w / 2.f, hh = bf.h / 2.f;
            for (int i = 0; i < 20; i++) {
                float cx = LIST_X0 + (i % 5) * LIST_DX, cy = LIST_Y0 + (i / 5) * LIST_DY;
                if (mouse.active && inRect(mxp, myp, cx - hw, cy - hh, cx + hw, cy + hh)) { hover = i; if (click) listSel = i; }
            }
            int pick = -1;
            if (nav.edge & PAD_CROSS) pick = listSel;
            if (hover >= 0 && click) pick = hover;
            for (int i = 0; i < 20; i++) {
                float cx = LIST_X0 + (i % 5) * LIST_DX, cy = LIST_Y0 + (i / 5) * LIST_DY; bool open = levelOpen(i); bool foc = (i == listSel && !classic && !mouse.active) || i == hover;
                float s = foc ? 1.12f : 1.f;
                if (open) {
                    spr(SPR_LIST_BTN, 0, cx, cy, 0, s); char n[4]; snprintf(n, sizeof(n), "%d", i + 1); text(n, cx, cy - 22 * s, 1.5f * s, true);
                    for (int st = 0; st < 3; st++) if (st < sv.stars[i]) spr(SPR_STAR_GOLD, 0, cx + (st - 1) * 21.f * s, cy + 21.5f * s, 0, s);
                } else spr(SPR_LIST_LOCK, 0, cx, cy, 0, s);
            }
            spr(SPR_BACK_BTN, 0, BACK_CX, BACK_CY, 0);
            if (pick >= 0 && levelOpen(pick)) { curLevel = pick; screen = S_GAME; useSet(SET_GAME); game.load(curLevel); acc = 0; dragging = panning = false; winRec = false; }
            else if ((pad.edge & (PAD_CIRCLE | PAD_TRIANGLE)) || (click && inCircle(mxp, myp, BACK_CX, BACK_CY, BACK_R))) screen = S_LEVELS;
        } else {
            useSet(SET_GAME); menuPointer = false;
            GInput in; in.aimX = nav.lx; in.aimY = nav.ly;
            if (in.aimX == 0 && in.aimY == 0) { in.aimX = nav.dx; in.aimY = nav.dy; }
            in.pan = pad.rx;
            if (pad.btn & PAD_L1) in.pan = -1;
            if (pad.btn & PAD_R1) in.pan = 1;
            bool fire = (nav.edge & PAD_CROSS) != 0;
            bool tap = fire || mouse.pressed;                       // toque en el aire: habilidad del pajaro (azul = se divide)
            // mouse / manita: apretar sobre el pajaro y arrastrar hacia atras, soltar para lanzar; arrastrar sobre un lugar vacio mueve la camara
            float stX = mxp / SC + game.cx, stY = (myp - OY) / SC;
            if (game.phase == PH_PLAY) {
                if (mouse.pressed) {
                    if (game.aimReady() && hypotf(stX - game.pocket[0], stY - game.pocket[1]) < 55.f) dragging = true; else panning = true;
                }
                if (dragging) { in.mouseDrag = true; in.mx = stX; in.my = stY; if (mouse.released) { fire = true; dragging = false; } else if (!mouse.down) dragging = false; }
                if (panning) { if (mouse.down) panAcc += -mouse.dx / SC; else panning = false; }
            } else { dragging = panning = false; }
            acc += dt;
            while (acc >= TICK) { in.fire = fire; fire = false; in.tap = tap; tap = false; in.panDx = panAcc; panAcc = 0; game.tick(in); acc -= TICK; if (!dragging) in.mouseDrag = false; }
            drawLevel(game);
            if (game.phase != PH_PLAY) {
                drawEnd(game, classic);
                if (game.phase == PH_WIN && !winRec) {                      // las estrellas quedan en memoria apenas se gana (se escriben en la tarjeta solo con el disquete)
                    winRec = true; if (game.stars > sv.stars[curLevel]) { sv.stars[curLevel] = (unsigned char)game.stars; dirty = true; }
                }
                bool cont = false, retry = false;
                if (game.phaseT > 0.6f) {
                    if (nav.edge & PAD_CROSS) cont = true;
                    if (pad.edge & PAD_TRIANGLE) retry = true;
                    if (click && inRect(mxp, myp, 150, 252, 490, 282)) cont = true;
                    if (click && inRect(mxp, myp, 150, 286, 490, 316)) retry = true;
                }
                if (cont || retry) {                                  // las estrellas quedan en memoria; solo se escriben en la memory card con el disquete
                    if (game.phase == PH_WIN && game.stars > sv.stars[curLevel]) { sv.stars[curLevel] = (unsigned char)game.stars; dirty = true; }
                    if (cont) { screen = S_LIST; if (curLevel + 1 < NUM_LEVELS && game.phase == PH_WIN) listSel = curLevel + 1; }
                    else { game.load(curLevel); acc = 0; winRec = false; }
                }
            } else if (pad.edge & PAD_START) screen = S_LIST;
        }
        if (dlg) drawDialog(classic, mxp, myp);
        if (toastT > 0) { float w = textW(toastTxt, 1.1f) + 30; rect(320 - w / 2, 392, 320 + w / 2, 424, rgba(10, 20, 50, 0x90)); text(toastTxt, 320, 396, 1.1f, true); }
        if (mouse.active) {                                                         // manita original: dedo en los menus, mano abierta/cerrada en el juego
            int fr = menuPointer ? (mouse.down ? 3 : 2) : (mouse.down ? 1 : 0);
            spr(SPR_MOUSE_HANDS, fr, mouse.x, mouse.y, 0);
        }
        gsKit_queue_exec(gs); gsKit_sync_flip(gs);
    }
    return 0;
}
