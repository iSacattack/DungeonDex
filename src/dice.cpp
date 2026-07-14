#include "config.h"
#include "dice.h"
#include "charscreens.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265f
#endif

static constexpr char KEY_UP   = ';';
static constexpr char KEY_DOWN = '.';

// ── Die type table ─────────────────────────────────────────────────────────────

// True gold, independent of theme — C_GOLD is the mutable theme accent color
// (e.g. green for Thornwood) and must not be used for crit-success feedback.
static constexpr uint16_t CRIT_GOLD = 0xFEA0;

static constexpr int DIE_COUNT = 7;
static const char* const DIE_LABELS[] = { "d4","d6","d8","d10","d12","d20","d100" };
static const int          DIE_SIDES[] = {  4,   6,   8,   10,   12,   20,   100  };

// ── Sound helpers ──────────────────────────────────────────────────────────────

static void rattleTick() {
    if (diceSoundEnabled) M5Cardputer.Speaker.tone(200 + random(0, 600), 18);
}

static void resultChime() {
    if (!diceSoundEnabled) return;
    playTone(523, 60); delay(65);
    playTone(659, 60); delay(65);
    playTone(784, 90);
}

// Victory fanfare on a natural 20 — rising major arpeggio with a held top note.
// Replaces the normal chime on crits (checks diceSoundEnabled).
static void critSuccessSound() {
    if (!diceSoundEnabled) return;
    playTone(523, 90);   delay(100);  // C5
    playTone(659, 90);   delay(100);  // E5
    playTone(784, 90);   delay(100);  // G5
    playTone(1047, 180); delay(190);  // C6
    playTone(1319, 280);              // E6 flourish
}

// Doom descent on a natural 1 — falling minor line into a low groan.
static void critFailSound() {
    if (!diceSoundEnabled) return;
    playTone(392, 150); delay(160);   // G4
    playTone(311, 150); delay(160);   // Eb4
    playTone(262, 150); delay(160);   // C4
    playTone(139, 400);               // C#3 groan
}

// ── Polyhedral shape drawing ───────────────────────────────────────────────────
// All vertices are in normalized space (radius ≈ 1.0).
// `angle` rotates the whole shape; `scale` maps to pixels.

static void shapeLine(float ax, float ay, float bx, float by,
                      float cx, float cy, float angle, float scale, uint16_t col) {
    float s = sinf(angle), c = cosf(angle);
    int x0 = (int)(cx + (c*ax - s*ay) * scale);
    int y0 = (int)(cy + (s*ax + c*ay) * scale);
    int x1 = (int)(cx + (c*bx - s*by) * scale);
    int y1 = (int)(cy + (s*bx + c*by) * scale);
    M5Cardputer.Display.drawLine(x0, y0, x1, y1, col);
}

// Shared 3D projection: fixed 25° X-tilt + Y-spin from angle.
// Writes screen coords into sx/sy. n = vertex count.
static void project3D(const float (*V)[3], int n, float cx, float cy,
                      float angle, float scale, int* sx, int* sy) {
    const float CXA=0.9063f, SXA=0.4226f;
    float cya=cosf(angle), sya=sinf(angle);
    for (int i=0; i<n; i++) {
        float x=V[i][0], y=V[i][1], z=V[i][2];
        float y2=y*CXA-z*SXA, z2=y*SXA+z*CXA;
        sx[i]=(int)(cx+(x*cya+z2*sya)*scale);
        sy[i]=(int)(cy-y2*scale);
    }
}
static void drawEdges(const int8_t (*E)[2], int ne, const int* sx, const int* sy, uint16_t col) {
    for (int e=0; e<ne; e++)
        M5Cardputer.Display.drawLine(sx[E[e][0]],sy[E[e][0]],sx[E[e][1]],sy[E[e][1]],col);
}

static void drawDieShape(int idx, float cx, float cy, float angle, float scale, uint16_t col) {
    switch (idx) {
    case 0: { // d4 — tetrahedron (4V, 6E)
        static const float V[4][3] = {
            {0,1.f,0}, {0.9428f,-0.3333f,0},
            {-0.4714f,-0.3333f,0.8165f}, {-0.4714f,-0.3333f,-0.8165f}
        };
        static const int8_t E[6][2] = {{0,1},{0,2},{0,3},{1,2},{1,3},{2,3}};
        int sx[4], sy[4];
        project3D(V,4,cx,cy,angle,scale,sx,sy);
        drawEdges(E,6,sx,sy,col);
        break;
    }
    case 1: { // d6 — cube (8V, 12E); 45° Y-offset at rest shows 3-face corner view
        const float S=0.5774f;
        static const float V[8][3] = {
            {-S,-S,-S},{+S,-S,-S},{+S,+S,-S},{-S,+S,-S},
            {-S,-S,+S},{+S,-S,+S},{+S,+S,+S},{-S,+S,+S}
        };
        static const int8_t E[12][2] = {
            {0,1},{1,2},{2,3},{3,0},
            {4,5},{5,6},{6,7},{7,4},
            {0,4},{1,5},{2,6},{3,7}
        };
        int sx[8], sy[8];
        project3D(V,8,cx,cy,angle+0.7854f,scale,sx,sy);
        drawEdges(E,12,sx,sy,col);
        break;
    }
    case 2: { // d8 — octahedron (6V, 12E)
        // Equatorial ring baked at 45° so all 4 vertices project as a rectangle:
        // (±√2/2, 0, ±√2/2) → two at y=-0.299, two at y=+0.299, all at ±0.707 in x.
        static const float V[6][3] = {
            {0,1,0},
            { 0.7071f,0, 0.7071f},{-0.7071f,0, 0.7071f},
            {-0.7071f,0,-0.7071f},{ 0.7071f,0,-0.7071f},
            {0,-1,0}
        };
        static const int8_t E[12][2] = {
            {0,1},{0,2},{0,3},{0,4},
            {5,1},{5,2},{5,3},{5,4},
            {1,2},{2,3},{3,4},{4,1}
        };
        int sx[6], sy[6];
        project3D(V,6,cx,cy,angle,scale,sx,sy);
        drawEdges(E,12,sx,sy,col);
        break;
    }
    case 3: { // d10 — pentagonal trapezohedron (12V, 20E) with backface culling
        // v0=top, v1-5=upper ring (54°+i*72°), v6-10=lower ring (90°+i*72°), v11=bottom
        // Poles at ±0.85 (not ±1.0) and ring r=0.82 keep proportions compact and
        // less pointy, matching real d10 photos rather than an elongated spindle.
        float V[12][3];
        V[0][0]=0; V[0][1]=0.85f; V[0][2]=0;
        V[11][0]=0; V[11][1]=-0.85f; V[11][2]=0;
        for (int i=0; i<5; i++) {
            float au=0.9425f+i*1.25664f, ad=1.5708f+i*1.25664f;
            V[1+i][0]=0.82f*cosf(au); V[1+i][1]=0.42f;  V[1+i][2]=0.82f*sinf(au);
            V[6+i][0]=0.82f*cosf(ad); V[6+i][1]=-0.42f; V[6+i][2]=0.82f*sinf(ad);
        }
        // Project + compute view-space Z per vertex (independent of winding order)
        const float CXA=0.9063f, SXA=0.4226f;
        float cya=cosf(angle), sya=sinf(angle);
        int sx[12], sy[12];
        float zv[12];
        for (int i=0; i<12; i++) {
            float x=V[i][0], y=V[i][1], z=V[i][2];
            float y2=y*CXA-z*SXA, z2=y*SXA+z*CXA;
            sx[i]=(int)(cx+(x*cya+z2*sya)*scale);
            sy[i]=(int)(cy-y2*scale);
            zv[i]=-x*sya+z2*cya; // view-space depth; positive = toward viewer
        }
        // 10 kite faces; front-facing when sum of vertex view-Zs > 0 (centroid toward viewer)
        static const int8_t F[10][4] = {
            {0,1,6,2},{0,2,7,3},{0,3,8,4},{0,4,9,5},{0,5,10,1},
            {11,6,2,7},{11,7,3,8},{11,8,4,9},{11,9,5,10},{11,10,1,6}
        };
        bool fvis[10];
        for (int f=0; f<10; f++)
            fvis[f]=(zv[F[f][0]]+zv[F[f][1]]+zv[F[f][2]]+zv[F[f][3]])>0.f;
        // 20 edges, each adjacent to exactly 2 faces; draw if either face is front-facing
        static const int8_t E[20][2] = {
            {0,1},{0,2},{0,3},{0,4},{0,5},
            {1,6},{2,7},{3,8},{4,9},{5,10},
            {6,2},{7,3},{8,4},{9,5},{10,1},
            {11,6},{11,7},{11,8},{11,9},{11,10}
        };
        static const int8_t EF[20][2] = {
            {0,4},{0,1},{1,2},{2,3},{3,4},
            {0,9},{1,5},{2,6},{3,7},{4,8},
            {0,5},{1,6},{2,7},{3,8},{4,9},
            {5,9},{5,6},{6,7},{7,8},{8,9}
        };
        for (int e=0; e<20; e++)
            if (fvis[EF[e][0]]||fvis[EF[e][1]])
                M5Cardputer.Display.drawLine(sx[E[e][0]],sy[E[e][0]],
                                             sx[E[e][1]],sy[E[e][1]],col);
        break;
    }
    case 4: { // d12 — dodecahedron (20V, 30E)
        // Vertices: 8 cube corners (±S each) + 4×3 "long-axis" vertices (A=1/φ√3, B=φ/√3)
        const float S=0.5774f, A=0.3568f, B=0.9342f;
        static const float V[20][3] = {
            {-S,-S,-S},{+S,-S,-S},{+S,+S,-S},{-S,+S,-S}, // 0-3 back cube
            {-S,-S,+S},{+S,-S,+S},{+S,+S,+S},{-S,+S,+S}, // 4-7 front cube
            {0,-A,-B},{0,+A,-B},{0,+A,+B},{0,-A,+B},      // 8-11 B-group
            {-A,-B,0},{+A,-B,0},{+A,+B,0},{-A,+B,0},      // 12-15 C-group
            {-B,0,-A},{+B,0,-A},{+B,0,+A},{-B,0,+A}        // 16-19 D-group
        };
        static const int8_t E[30][2] = {
            {8,0},{8,1},{8,9},{9,2},{9,3},              // B-group back
            {10,6},{10,7},{10,11},{11,4},{11,5},         // B-group front
            {16,0},{16,3},{16,19},{17,1},{17,2},{17,18}, // D-group left/right
            {18,5},{18,6},{19,4},{19,7},
            {12,0},{12,4},{12,13},{13,1},{13,5},         // C-group bottom
            {14,2},{14,6},{14,15},{15,3},{15,7}          // C-group top
        };
        int sx[20], sy[20];
        project3D(V,20,cx,cy,angle+0.5236f,scale,sx,sy);
        drawEdges(E,30,sx,sy,col);
        break;
    }
    case 5: { // d20 — true 3D icosahedron wireframe, orthographic projection
        // 12 vertices: [0]=top pole, [1-5]=upper ring, [6-10]=lower ring, [11]=bottom pole
        const float tp = 0.4472f;   // 1/sqrt(5)
        const float tr = 0.8944f;   // 2/sqrt(5)
        float vx[12], vy[12], vz[12];
        vx[0]=0; vy[0]=1.f; vz[0]=0;
        vx[11]=0; vy[11]=-1.f; vz[11]=0;
        for (int i = 0; i < 5; i++) {
            float au = i * 1.25664f;             // i*72 deg in radians
            float ad = 0.62832f + i * 1.25664f;  // 36 deg offset + i*72
            vx[1+i]=tr*cosf(au); vy[1+i]= tp; vz[1+i]=tr*sinf(au);
            vx[6+i]=tr*cosf(ad); vy[6+i]=-tp; vz[6+i]=tr*sinf(ad);
        }
        // Fixed 25 deg X-tilt so 3D depth is always visible; Y-spin from angle
        const float cxa=0.9063f, sxa=0.4226f;
        float cya=cosf(angle), sya=sinf(angle);
        int sx[12], sy[12];
        for (int i = 0; i < 12; i++) {
            float x=vx[i], y=vy[i], z=vz[i];
            float y2 = y*cxa - z*sxa;
            float z2 = y*sxa + z*cxa;
            float x3 = x*cya + z2*sya;
            float y3 = y2;
            sx[i] = (int)(cx + x3*scale);
            sy[i] = (int)(cy - y3*scale);
        }
        // 30 edges
        static const int8_t E[30][2] = {
            {0,1},{0,2},{0,3},{0,4},{0,5},
            {1,2},{2,3},{3,4},{4,5},{5,1},
            {1,6},{1,10},{2,6},{2,7},{3,7},{3,8},{4,8},{4,9},{5,9},{5,10},
            {6,7},{7,8},{8,9},{9,10},{10,6},
            {11,6},{11,7},{11,8},{11,9},{11,10}
        };
        for (int e = 0; e < 30; e++)
            M5Cardputer.Display.drawLine(sx[E[e][0]], sy[E[e][0]], sx[E[e][1]], sy[E[e][1]], col);
        break;
    }
    case 6: { // d100 — outer circle + inner ring + 8 spokes between them
        int segs = 16;
        float ri = 0.55f;
        for (int i = 0; i < segs; i++) {
            float a0 = i     * 2.f * (float)M_PI / segs;
            float a1 = (i+1) * 2.f * (float)M_PI / segs;
            shapeLine(cosf(a0),sinf(a0), cosf(a1),sinf(a1), cx,cy,angle,scale,col);
            shapeLine(ri*cosf(a0),ri*sinf(a0), ri*cosf(a1),ri*sinf(a1), cx,cy,angle,scale,col);
        }
        // 8 spokes connecting inner ring to outer circle
        for (int i = 0; i < 8; i++) {
            float a = i * 2.f * (float)M_PI / 8.f;
            shapeLine(ri*cosf(a),ri*sinf(a), cosf(a),sinf(a), cx,cy,angle,scale,col);
        }
        break;
    }
    }
}

// ── Home screen ────────────────────────────────────────────────────────────────

static void drawDiceHome(int sel) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    // Header
    const char* title = "DICE ROLLER";
    if (isColorSpray()) {
        drawRainbowString((DISP_W-(int)strlen(title)*12)/2, 6, title, 2);
        drawRainbowLine(0, 28, DISP_W-1);
    } else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(2);
        M5Cardputer.Display.drawString(title, (DISP_W-(int)strlen(title)*12)/2, 6);
        M5Cardputer.Display.drawLine(0, 28, DISP_W, 28, C_GOLD);
    }

    // Die selector row
    int slotW = DISP_W / DIE_COUNT;
    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < DIE_COUNT; i++) {
        int labelW = (int)strlen(DIE_LABELS[i]) * 6;
        int sx = i * slotW + (slotW - labelW) / 2;
        bool s = (i == sel);
        M5Cardputer.Display.setTextColor(s ? C_GOLD : C_HINT, C_BG);
        M5Cardputer.Display.drawString(DIE_LABELS[i], sx, 34);
        if (s) {
            M5Cardputer.Display.drawLine(i*slotW+2, 44, (i+1)*slotW-2, 44, C_GOLD);
        }
    }

    // Shape preview (static, centered in remaining space)
    drawDieShape(sel, 120, 82, 0.f, 28.f, C_GOLD);

    // Footer
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    drawHintText(2, 122, AR_LR "=die  a=adv  d=dis  m=multi  opt=back");
}

// ── Single die roll animation + result ────────────────────────────────────────

static void drawRollFrame(int dieIdx, int value, float angle, float scale, uint16_t numCol) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    // Die label (top center)
    const char* lbl = DIE_LABELS[dieIdx];
    if (isColorSpray()) drawRainbowString((DISP_W-(int)strlen(lbl)*12)/2, 5, lbl, 2);
    else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(2);
        M5Cardputer.Display.drawString(lbl, (DISP_W-(int)strlen(lbl)*12)/2, 5);
    }

    // Die shape
    drawDieShape(dieIdx, 120, 76, angle, scale, C_GOLD);

    // Number centered inside shape
    char buf[5]; snprintf(buf, sizeof(buf), "%d", value);
    uint8_t sz = (value >= 100) ? 3 : 4;
    int tw = (int)strlen(buf) * 6 * sz;
    int th = 8 * sz;
    M5Cardputer.Display.setTextColor(numCol, C_BG);
    M5Cardputer.Display.setTextSize(sz);
    M5Cardputer.Display.drawString(buf, (DISP_W - tw) / 2, 76 - th/2);
}

// ── Crit animations (pure vector, matching the wireframe dice aesthetic) ────────

static void critTitle(const char* msg, uint16_t col) {
    int tw = (int)strlen(msg) * 6;
    if (isColorSpray()) drawRainbowString((DISP_W - tw) / 2, 8, msg, 1);
    else {
        M5Cardputer.Display.setTextColor(col, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString(msg, (DISP_W - tw) / 2, 8);
    }
}

// One sword: cross = blade intersection point, (ux,uy) = unit dir toward the tip.
static void drawSword(float cx, float cy, float ux, float uy,
                      uint16_t blade, uint16_t fitting) {
    const float L = 52.f, H = 24.f, G = 15.f, gh = 11.f, bw = 3.f;
    float px = -uy, py = ux;                      // perpendicular
    float tipx = cx + ux * L,  tipy = cy + uy * L;
    float gx   = cx - ux * G,  gy   = cy - uy * G; // guard centre
    float pmx  = cx - ux * H,  pmy  = cy - uy * H; // pommel
    // Tapered blade
    M5Cardputer.Display.fillTriangle((int)tipx, (int)tipy,
        (int)(gx + px*bw), (int)(gy + py*bw),
        (int)(gx - px*bw), (int)(gy - py*bw), blade);
    M5Cardputer.Display.drawLine((int)gx, (int)gy, (int)tipx, (int)tipy, TFT_WHITE);
    // Crossguard (2px thick)
    M5Cardputer.Display.drawLine((int)(gx + px*gh), (int)(gy + py*gh),
                                 (int)(gx - px*gh), (int)(gy - py*gh), fitting);
    M5Cardputer.Display.drawLine((int)(gx + px*gh), (int)(gy + py*gh - 1),
                                 (int)(gx - px*gh), (int)(gy - py*gh - 1), fitting);
    // Grip + pommel
    M5Cardputer.Display.drawLine((int)gx, (int)gy, (int)pmx, (int)pmy, fitting);
    M5Cardputer.Display.fillCircle((int)pmx, (int)pmy, 2, fitting);
}

static void drawSpark(float cx, float cy, float radius, int seed) {
    for (int i = 0; i < 12; i++) {
        float a = i * 0.5236f;                    // 30° steps
        float r = radius * (0.5f + 0.5f * (((i * 37 + seed) % 10) / 10.f));
        uint16_t c = (i & 1) ? CRIT_GOLD : TFT_WHITE;
        M5Cardputer.Display.drawLine((int)cx, (int)cy,
            (int)(cx + cosf(a) * r), (int)(cy + sinf(a) * r), c);
    }
    M5Cardputer.Display.fillCircle((int)cx, (int)cy, 3, TFT_WHITE);
}

static void critSuccessAnim() {
    const char* msg = "CRITICAL SUCCESS!";
    const float cx = 120.f, cy = 74.f;
    const uint16_t SILVER = 0xC618;
    // Tip directions: A up-right, B up-left
    const float aux = 0.7071f, auy = -0.7071f;
    const float bux = -0.7071f, buy = -0.7071f;

    // Phase 1 — swords sweep in from the lower corners
    for (int f = 0; f < 8; f++) {
        float p  = (f + 1) / 8.f;
        float o  = (1.f - p) * 75.f;              // offset back along -tip dir
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, CRIT_GOLD);
        drawSword(cx - aux*o, cy - auy*o, aux, auy, SILVER, CRIT_GOLD);
        drawSword(cx - bux*o, cy - buy*o, bux, buy, SILVER, CRIT_GOLD);
        delay(42);
    }
    // Phase 2 — clash: spark burst + screen shake
    for (int f = 0; f < 4; f++) {
        int sh = (f & 1) ? 3 : -3;
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, CRIT_GOLD);
        drawSword(cx + sh, cy, aux, auy, SILVER, CRIT_GOLD);
        drawSword(cx + sh, cy, bux, buy, SILVER, CRIT_GOLD);
        drawSpark(cx + sh, cy, 18.f + f*6, f*97 + 3);
        delay(70);
    }
    // Phase 3 — glint travels up blade A
    for (int f = 0; f < 3; f++) {
        float g = (f + 1) / 3.f;
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, CRIT_GOLD);
        drawSword(cx, cy, aux, auy, SILVER, CRIT_GOLD);
        drawSword(cx, cy, bux, buy, SILVER, CRIT_GOLD);
        M5Cardputer.Display.fillCircle((int)(cx + aux*52*g), (int)(cy + auy*52*g),
                                       2, TFT_WHITE);
        delay(110);
    }
}

// Scythe drawn behind the figure (called before the cloak so the robe overlaps
// the middle of the shaft). Blade curves out above the right shoulder.
static void drawScythe(int cx, int cy) {
    const uint16_t WOOD  = 0x6A25; // dark wood snath
    const uint16_t STEEL = 0xC618; // blade

    // Snath (pole) — thick quad from lower-left butt to upper-right head
    float bx = cx-34, by = cy+54, tx = cx+22, ty = cy-30;
    float dx = tx-bx, dy = ty-by, L = sqrtf(dx*dx + dy*dy);
    float px = -dy/L*2.2f, py = dx/L*2.2f;
    M5Cardputer.Display.fillTriangle((int)(bx+px),(int)(by+py),
        (int)(bx-px),(int)(by-py), (int)(tx+px),(int)(ty+py), WOOD);
    M5Cardputer.Display.fillTriangle((int)(bx-px),(int)(by-py),
        (int)(tx-px),(int)(ty-py), (int)(tx+px),(int)(ty+py), WOOD);

    // Curved blade — crescent sweeping off to the right side (not over the head)
    static const int8_t O[6][2] = {{22,-30},{28,-37},{37,-40},{45,-38},{51,-32},{54,-25}};
    static const int8_t I[6][2] = {{24,-24},{29,-31},{37,-33},{44,-32},{50,-28},{54,-25}};
    for (int i = 0; i < 5; i++) {
        M5Cardputer.Display.fillTriangle(cx+O[i][0],cy+O[i][1],
            cx+O[i+1][0],cy+O[i+1][1], cx+I[i][0],cy+I[i][1], STEEL);
        M5Cardputer.Display.fillTriangle(cx+I[i][0],cy+I[i][1],
            cx+I[i+1][0],cy+I[i+1][1], cx+O[i+1][0],cy+O[i+1][1], STEEL);
    }
    // Sharp outer edge highlight
    for (int i = 0; i < 5; i++)
        M5Cardputer.Display.drawLine(cx+O[i][0],cy+O[i][1],
            cx+O[i+1][0],cy+O[i+1][1], TFT_WHITE);
}

static void drawSkull(int cx, int cy, uint16_t eyeCol) {
    const uint16_t BONE   = 0xFFDC; // warm ivory
    const uint16_t CLOAK  = 0x39C7; // dark grey robe
    const uint16_t CLEDGE = 0x528A; // lighter rim highlight
    const uint16_t FOLD   = 0x2124; // darker robe folds

    drawScythe(cx, cy);             // behind the figure

    // ── Hooded cloak (drawn first, behind the skull) ──
    // Draped robe body: flared shoulders + filled torso
    M5Cardputer.Display.fillTriangle(cx-28, cy+8, cx-48, cy+50, cx-12, cy+50, CLOAK);
    M5Cardputer.Display.fillTriangle(cx+28, cy+8, cx+48, cy+50, cx+12, cy+50, CLOAK);
    M5Cardputer.Display.fillRect(cx-28, cy+8, 56, 42, CLOAK);
    // Robe folds
    M5Cardputer.Display.drawLine(cx-7, cy+26, cx-11, cy+50, FOLD);
    M5Cardputer.Display.drawLine(cx+7, cy+26, cx+11, cy+50, FOLD);
    // Hood dome, slightly peaked at the top
    M5Cardputer.Display.fillEllipse(cx, cy-6, 32, 30, CLOAK);
    M5Cardputer.Display.fillTriangle(cx-15, cy-26, cx+15, cy-26, cx, cy-42, CLOAK);
    M5Cardputer.Display.drawEllipse(cx, cy-6, 32, 30, CLEDGE); // rim highlight

    // Recessed face opening (shadow) the skull peers out of
    M5Cardputer.Display.fillEllipse(cx, cy+1, 20, 25, C_BG);

    // ── Skull (ivory) set back inside the hood ──
    M5Cardputer.Display.fillEllipse(cx, cy-4, 18, 17, BONE);   // cranium
    M5Cardputer.Display.fillEllipse(cx, cy+12, 11, 10, BONE);  // jaw
    // Eye sockets + glow
    M5Cardputer.Display.fillEllipse(cx-8, cy-4, 6, 7, C_BG);
    M5Cardputer.Display.fillEllipse(cx+8, cy-4, 6, 7, C_BG);
    M5Cardputer.Display.fillCircle(cx-8, cy-3, 4, eyeCol);
    M5Cardputer.Display.fillCircle(cx+8, cy-3, 4, eyeCol);
    // Nose (inverted triangle cut out of bone)
    M5Cardputer.Display.fillTriangle(cx-2, cy+4, cx+2, cy+4, cx, cy+10, C_BG);
    // Teeth: dark mouth band + ivory separators
    M5Cardputer.Display.fillRect(cx-9, cy+12, 18, 7, C_BG);
    for (int i = 0; i < 4; i++)
        M5Cardputer.Display.fillRect(cx-8 + i*5, cy+12, 3, 7, BONE);
}

static void critFailAnim() {
    const char* msg = "CRITICAL FAILURE!";
    const int baseX = 120, baseY = 70;
    // Crack polylines (relative to skull centre), revealed over phase 3 —
    // sized to the smaller skull peering from the hood
    static const int8_t crk1[5][2] = {{-2,-19},{-5,-9},{1,-1},{-5,7},{-2,15}};
    static const int8_t crk2[4][2] = {{13,-9},{7,-2},{12,5},{8,12}};

    // Phase 1 — skull rises into view from below
    for (int f = 0; f < 6; f++) {
        float p  = (f + 1) / 6.f;
        int   cy = (int)(112 - 42 * p);
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, TFT_RED);
        drawSkull(baseX, cy, C_BG);               // empty sockets while rising
        delay(55);
    }
    // Phase 2 — shake + eyes flash red
    for (int f = 0; f < 6; f++) {
        int dx = random(-3, 4), dy = random(-2, 3);
        uint16_t eye = (f & 1) ? TFT_RED : 0x4000; // bright / dim red
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, TFT_RED);
        drawSkull(baseX + dx, baseY + dy, eye);
        delay(70);
    }
    // Phase 3 — cracks crawl across the skull (eyes stay lit, slight shake)
    for (int f = 0; f < 4; f++) {
        int dx = random(-1, 2);
        int reveal = f + 2;                        // segments shown
        M5Cardputer.Display.fillScreen(C_BG);
        critTitle(msg, TFT_RED);
        drawSkull(baseX + dx, baseY, TFT_RED);
        for (int i = 0; i < reveal && i < 4; i++) {
            M5Cardputer.Display.drawLine(baseX+dx+crk1[i][0], baseY+crk1[i][1],
                baseX+dx+crk1[i+1][0], baseY+crk1[i+1][1], C_BG);
            M5Cardputer.Display.drawLine(baseX+dx+crk1[i][0]+1, baseY+crk1[i][1],
                baseX+dx+crk1[i+1][0]+1, baseY+crk1[i+1][1], C_BG);
        }
        for (int i = 0; i < reveal && i < 3; i++) {
            M5Cardputer.Display.drawLine(baseX+dx+crk2[i][0], baseY+crk2[i][1],
                baseX+dx+crk2[i+1][0], baseY+crk2[i+1][1], C_BG);
            M5Cardputer.Display.drawLine(baseX+dx+crk2[i][0]+1, baseY+crk2[i][1],
                baseX+dx+crk2[i+1][0]+1, baseY+crk2[i+1][1], C_BG);
        }
        delay(120);
    }
}

static void critAnimation(bool success) {
    if (success) { critSuccessSound(); critSuccessAnim(); }
    else         { critFailSound();    critFailAnim();    }
}

int rollAnimation(int dieIdx, int forceResult, bool showHints) {
    const unsigned long dur = 700;
    unsigned long start = millis();
    float angle = 0.f;
    int frameMs = 50;
    const float scale = 36.f;

    while (millis() - start < dur) {
        rattleTick();
        float wobble = scale * (0.88f + 0.12f * sinf(angle * 0.8f));
        drawRollFrame(dieIdx, random(1, DIE_SIDES[dieIdx]+1), angle, wobble, C_TEXT);
        angle += 0.38f;
        long rem = (long)(dur - (millis()-start));
        if (rem < 200) frameMs = 80;
        if (rem < 80)  frameMs = 140;
        delay(frameMs);
    }

    int result = (forceResult >= 1 && forceResult <= DIE_SIDES[dieIdx])
                 ? forceResult
                 : random(1, DIE_SIDES[dieIdx]+1);
    bool natTwenty = (dieIdx == 5 && result == 20);
    bool natOne    = (dieIdx == 5 && result == 1);
    uint16_t numCol = natTwenty ? CRIT_GOLD : natOne ? TFT_RED : C_TEXT;

    // On a crit, show the settled die first so the player registers the
    // number, then play the crit animation (with its victory/doom sound in
    // place of the normal chime), then redraw the final frame.
    if (natTwenty || natOne) {
        drawRollFrame(dieIdx, result, 0.f, scale, numCol);
        delay(700);
        critAnimation(natTwenty);
    } else {
        resultChime();
    }

    drawRollFrame(dieIdx, result, 0.f, scale, numCol);

    if (natTwenty || natOne) {
        const char* msg = natTwenty ? "CRITICAL SUCCESS!" : "CRITICAL FAILURE!";
        uint16_t msgCol = natTwenty ? CRIT_GOLD : TFT_RED;
        int tw = (int)strlen(msg) * 6;
        if (isColorSpray()) drawRainbowString((DISP_W - tw) / 2, 24, msg, 1);
        else {
            M5Cardputer.Display.setTextColor(msgCol, C_BG);
            M5Cardputer.Display.setTextSize(1);
            M5Cardputer.Display.drawString(msg, (DISP_W - tw) / 2, 24);
        }
    }

    if (showHints) {   // dice-page footer; callers with their own result screen pass false
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.setTextSize(1);
        drawHintText(2, 122, "enter=reroll   " AR_LR "=change die   opt=menu");
    }
    return result;
}

// ── 4d6-drop-lowest ability roller (character wizard) ───────────────────────────
// Draws four small tumbling cubes with their face values, the running list of
// scores already rolled, and the current sum. `dropIdx` dims the dropped die
// (-1 while still tumbling). `slot`/`pool` show progress across the six scores.
static void drawFourDiceFrame(const int dice[4], float angle, int dropIdx,
                              int slot, const int* pool, int poolCount) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    const char* title = "ROLL 4d6 (drop lowest)";
    if (isColorSpray()) drawRainbowString((DISP_W-(int)strlen(title)*6)/2, 4, title, 1);
    else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString(title, (DISP_W-(int)strlen(title)*6)/2, 4);
    }

    static const int CX[4] = { 45, 95, 145, 195 };
    int sum = 0;
    for (int i = 0; i < 4; i++) {
        bool dropped = (i == dropIdx);
        uint16_t col = dropped ? C_HINT : C_GOLD;
        drawDieShape(1, (float)CX[i], 52.f, angle, 15.f, col);
        // face value under each die
        char v[4]; snprintf(v, sizeof(v), "%d", dice[i]);
        M5Cardputer.Display.setTextSize(2);
        M5Cardputer.Display.setTextColor(dropped ? C_HINT : C_TEXT, C_BG);
        M5Cardputer.Display.drawString(v, CX[i] - (int)strlen(v) * 6, 76);
        if (!dropped) sum += dice[i];
    }

    // Current sum (only meaningful once settled, i.e. dropIdx >= 0)
    if (dropIdx >= 0) {
        char s[8]; snprintf(s, sizeof(s), "= %d", sum);
        M5Cardputer.Display.setTextSize(3);
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.drawString(s, (DISP_W - (int)strlen(s) * 18) / 2, 96);
    }

    // Progress strip: scores rolled so far
    char strip[48] = "got:";
    for (int i = 0; i < poolCount; i++) {
        char t[6]; snprintf(t, sizeof(t), " %d", pool[i]);
        strncat(strip, t, sizeof(strip) - strlen(strip) - 1);
    }
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.drawString(strip, 4, 122);
}

void rollAbilityPool(int pool[6]) {
    int count = 0;
    for (int slot = 0; slot < 6; slot++) {
        int dice[4] = { 1, 1, 1, 1 };
        // Tumble: random faces each frame while the cubes spin.
        unsigned long start = millis();
        float angle = 0.f;
        int frameMs = 55;
        while (millis() - start < 600) {
            rattleTick();
            for (int i = 0; i < 4; i++) dice[i] = random(1, 7);
            drawFourDiceFrame(dice, angle, -1, slot, pool, count);
            angle += 0.42f;
            long rem = (long)(600 - (millis() - start));
            if (rem < 150) frameMs = 90;
            delay(frameMs);
        }
        // Settle: final four faces, find the lowest to drop.
        int dropIdx = 0;
        for (int i = 0; i < 4; i++) {
            dice[i] = random(1, 7);
            if (dice[i] < dice[dropIdx]) dropIdx = i;
        }
        int sum = 0;
        for (int i = 0; i < 4; i++) if (i != dropIdx) sum += dice[i];
        pool[count++] = sum;
        drawFourDiceFrame(dice, 0.f, dropIdx, slot, pool, count);
        resultChime();
        delay(700);
    }
    // Sort descending for a tidy assignment screen.
    for (int a = 0; a < 5; a++)
        for (int b = a + 1; b < 6; b++)
            if (pool[b] > pool[a]) { int t = pool[a]; pool[a] = pool[b]; pool[b] = t; }
}

// ── Advantage / Disadvantage ───────────────────────────────────────────────────

static void drawAdvFrame(int a, int b, bool advantage, uint16_t numCol) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    const char* lbl = advantage ? "ADVANTAGE" : "DISADVANTAGE";
    if (isColorSpray()) drawRainbowString((DISP_W-(int)strlen(lbl)*6)/2, 4, lbl, 1);
    else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString(lbl, (DISP_W-(int)strlen(lbl)*6)/2, 4);
    }

    bool aKept = advantage ? (a >= b) : (a <= b);
    uint16_t colA = aKept ? numCol : C_HINT;
    uint16_t colB = aKept ? C_HINT  : numCol;

    // Two d20 shapes side by side
    drawDieShape(5, 65,  74, 0.f, 25.f, colA);
    drawDieShape(5, 175, 74, 0.f, 25.f, colB);

    char bufa[4], bufb[4];
    snprintf(bufa, sizeof(bufa), "%d", a);
    snprintf(bufb, sizeof(bufb), "%d", b);

    M5Cardputer.Display.setTextSize(3);
    M5Cardputer.Display.setTextColor(colA, C_BG);
    M5Cardputer.Display.drawString(bufa, 65  - (int)strlen(bufa)*9, 66);
    M5Cardputer.Display.setTextColor(colB, C_BG);
    M5Cardputer.Display.drawString(bufb, 175 - (int)strlen(bufb)*9, 66);
}

static void rollAdvAnimation(bool advantage) {
    const unsigned long dur = 700;
    unsigned long start = millis();
    int frameMs = 50;

    while (millis() - start < dur) {
        rattleTick();
        drawAdvFrame(random(1,21), random(1,21), advantage, C_TEXT);
        long rem = (long)(dur - (millis()-start));
        if (rem < 200) frameMs = 80;
        if (rem < 80)  frameMs = 140;
        delay(frameMs);
    }

    int a = random(1,21), b = random(1,21);
    drawAdvFrame(a, b, advantage, C_GOLD);
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("enter=reroll   opt=menu", 4, 122);
    resultChime();
}

// Adv/dis roll for skill/save checks (exported — see dice.h): same two-d20
// animation, but no footer text and it returns the KEPT die so the caller
// (rollCheckScreen in charscreens.cpp) can draw its own result screen.
int rollAdvCheck(bool advantage) {
    const unsigned long dur = 700;
    unsigned long start = millis();
    int frameMs = 50;

    while (millis() - start < dur) {
        rattleTick();
        drawAdvFrame(random(1,21), random(1,21), advantage, C_TEXT);
        long rem = (long)(dur - (millis()-start));
        if (rem < 200) frameMs = 80;
        if (rem < 80)  frameMs = 140;
        delay(frameMs);
    }

    int a = random(1,21), b = random(1,21);
    drawAdvFrame(a, b, advantage, C_GOLD);
    resultChime();
    delay(900);
    return advantage ? (a > b ? a : b) : (a < b ? a : b);
}

// ── Multi-die roller ───────────────────────────────────────────────────────────

static void drawMultiInput(int count, int dieIdx, int modifier) {
    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    const char* title = "MULTI-DIE";
    if (isColorSpray()) {
        drawRainbowString((DISP_W-(int)strlen(title)*12)/2, 6, title, 2);
        drawRainbowLine(0, 28, DISP_W-1);
    } else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(2);
        M5Cardputer.Display.drawString(title, (DISP_W-(int)strlen(title)*12)/2, 6);
        M5Cardputer.Display.drawLine(0, 28, DISP_W, 28, C_GOLD);
    }

    // Die shape preview (small, left side)
    drawDieShape(dieIdx, 38, 78, 0.f, 22.f, C_GOLD);

    // Formula — right side, size 3
    char buf[20];
    if (modifier == 0)      snprintf(buf, sizeof(buf), "%d%s", count, DIE_LABELS[dieIdx]);
    else if (modifier > 0)  snprintf(buf, sizeof(buf), "%d%s+%d", count, DIE_LABELS[dieIdx], modifier);
    else                    snprintf(buf, sizeof(buf), "%d%s%d",   count, DIE_LABELS[dieIdx], modifier);

    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(3);
    int bx = 72 + (160 - (int)strlen(buf)*18) / 2;
    if (bx < 72) bx = 72;
    M5Cardputer.Display.drawString(buf, bx, 60);

    // Key hints
    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    drawHintText(4, 106, AR_UD "=die   " AR_LR "=count   +/-=mod");
    M5Cardputer.Display.drawString("enter=roll              opt=back", 4, 116);
}

static void showMultiResult(int count, int dieIdx, int modifier, const int* rolls) {
    int cap   = (count > 20) ? 20 : count;
    int total = modifier;
    for (int i = 0; i < cap; i++) total += rolls[i];

    updateRainbowAccent();
    M5Cardputer.Display.fillScreen(C_BG);

    // Formula header
    char formula[24];
    if (modifier == 0)      snprintf(formula, sizeof(formula), "%dd%d", count, DIE_SIDES[dieIdx]);
    else if (modifier > 0)  snprintf(formula, sizeof(formula), "%dd%d+%d", count, DIE_SIDES[dieIdx], modifier);
    else                    snprintf(formula, sizeof(formula), "%dd%d%d",   count, DIE_SIDES[dieIdx], modifier);

    if (isColorSpray()) drawRainbowString(4, 3, formula, 1);
    else {
        M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
        M5Cardputer.Display.setTextSize(1);
        M5Cardputer.Display.drawString(formula, 4, 3);
    }

    // Individual rolls — up to 10 per row, 2 rows max
    M5Cardputer.Display.setTextSize(1);
    for (int i = 0; i < cap; i++) {
        int col = i % 10;
        int row = i / 10;
        int x = 4 + col * 22;
        int y = 17 + row * 12;
        char rb[5]; snprintf(rb, sizeof(rb), "%d", rolls[i]);
        M5Cardputer.Display.setTextColor(C_TEXT, C_BG);
        M5Cardputer.Display.drawString(rb, x, y);
        if (i < cap - 1) {
            M5Cardputer.Display.setTextColor(C_HINT, C_BG);
            M5Cardputer.Display.drawString(",", x + (int)strlen(rb)*6, y);
        }
    }
    if (count > 20) {
        M5Cardputer.Display.setTextColor(C_HINT, C_BG);
        M5Cardputer.Display.drawString("...", 4, 29);
    }

    // Total (big, below rolls)
    char totbuf[8]; snprintf(totbuf, sizeof(totbuf), "%d", total);
    uint8_t sz = (total >= 1000) ? 3 : (total >= 100 ? 4 : 5);
    int ty = (cap > 10) ? 50 : 38;
    M5Cardputer.Display.setTextColor(C_GOLD, C_BG);
    M5Cardputer.Display.setTextSize(sz);
    M5Cardputer.Display.drawString(totbuf, (DISP_W - (int)strlen(totbuf)*6*sz)/2, ty);

    M5Cardputer.Display.setTextColor(C_HINT, C_BG);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("enter=reroll   any key=back   opt=home", 2, 122);
}

static void multiDiePage(int& selDie) {
    drainKeyboard();
    int count = 1, modifier = 0;
    drawMultiInput(count, selDie, modifier);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) { playClick(); return; }

        if (st.enter) {
            playClick();
            int rolls[20];
            int cap = (count > 20) ? 20 : count;
            rollAnimation(selDie);
            for (int i = 0; i < cap; i++) rolls[i] = random(1, DIE_SIDES[selDie]+1);
            showMultiResult(count, selDie, modifier, rolls);
            drainKeyboard();

            // Result waiting loop: enter=reroll, opt=back to home, any=back to input
            while (true) {
                M5Cardputer.update();
                if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
                auto st2 = M5Cardputer.Keyboard.keysState();
                if (st2.opt) { playClick(); return; }
                playClick();
                if (st2.enter) {
                    rollAnimation(selDie);
                    for (int i = 0; i < cap; i++) rolls[i] = random(1, DIE_SIDES[selDie]+1);
                    showMultiResult(count, selDie, modifier, rolls);
                    drainKeyboard();
                } else {
                    break;
                }
            }
            drawMultiInput(count, selDie, modifier);
            continue;
        }

        bool changed = false;
        for (auto k : st.word) {
            if      (k == KEY_UP)                              { selDie = (selDie-1+DIE_COUNT)%DIE_COUNT; changed = true; }
            else if (k == KEY_DOWN)                            { selDie = (selDie+1)%DIE_COUNT;            changed = true; }
            else if (k == ',' && count > 1)                   { count--;                                   changed = true; }
            else if (k == '/' && count < 20)                  { count++;                                   changed = true; }
            else if ((k == '+' || k == '=') && modifier < 20) { modifier++;                                changed = true; }
            else if (k == '-' && modifier > -20)               { modifier--;                                changed = true; }
        }
        if (changed) { playClick(); drawMultiInput(count, selDie, modifier); }
    }
}

// ── Main dice page ─────────────────────────────────────────────────────────────

void dicePage() {
    drainKeyboard();
    int  selDie       = 5;     // default to d20
    bool resultUp     = false;
    bool lastWasAdv   = false;
    bool lastAdvType  = false;

    drawDiceHome(selDie);

    while (true) {
        M5Cardputer.update();
        if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) continue;
        auto st = M5Cardputer.Keyboard.keysState();

        if (st.opt) { playClick(); return; }

        if (st.enter) {
            playClick();
            if (resultUp && lastWasAdv) {
                rollAdvAnimation(lastAdvType);
            } else {
                rollAnimation(selDie);
                lastWasAdv = false;
            }
            resultUp = true;
            continue;
        }

        for (auto k : st.word) {
            if (k == ',') {
                playClick();
                selDie = (selDie - 1 + DIE_COUNT) % DIE_COUNT;
                resultUp = false;
                drawDiceHome(selDie);
            } else if (k == '/') {
                playClick();
                selDie = (selDie + 1) % DIE_COUNT;
                resultUp = false;
                drawDiceHome(selDie);
            } else if (k == 'a' || k == 'A') {
                playClick();
                rollAdvAnimation(true);
                lastWasAdv = true; lastAdvType = true;
                resultUp = true;
            } else if (k == 'd' || k == 'D') {
                playClick();
                rollAdvAnimation(false);
                lastWasAdv = true; lastAdvType = false;
                resultUp = true;
            } else if (k == 'm' || k == 'M') {
                playClick();
                multiDiePage(selDie);
                resultUp = false;
                drawDiceHome(selDie);
            }
        }
    }
}
