// icon_resample.c — 선형광 면적(픽셀 겹침) 리샘플러 (링잉·음수 가중치 없음).
//   · 선형광(감마 보정)에서 섞는다 — 글자와 바탕이 sRGB 값으로 섞이면 획이 가늘어 보인다.
//   · 알파는 미리곱해서 섞는다(네 모서리의 투명 점이 번지지 않는다), 모든 가중치는 양수이고 합이 1 이다.
//   · 결과는 아이콘 DIB 용 미리곱 BGRA.
#include "icon_resample.h"
#include <math.h>

static double ToLinear(unsigned v) {
    double c = v / 255.0;
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}
static unsigned ToSrgb(double l) {
    if (l <= 0) return 0;
    if (l >= 1) return 255;
    double c = l <= 0.0031308 ? l * 12.92 : 1.055 * pow(l, 1.0 / 2.4) - 0.055;
    int v = (int)(c * 255.0 + 0.5);
    return (unsigned)(v < 0 ? 0 : v > 255 ? 255 : v);
}

#define MAXN 32      // 원본 최대
#define MAXM 64      // 목표 최대 (400% 트레이)
// 목표 한 칸이 원본의 어느 점들에서 얼마씩 겹치는가 (1/m 단위 정수 좌표: 음수 가중치 없음)
static int Weights(int n, int m, int o, int idx[MAXN], double w[MAXN]) {
    int a0 = o * n, a1 = (o + 1) * n;
    int i0 = a0 / m, i1 = (a1 - 1) / m;
    if (i0 < 0) i0 = 0;
    if (i1 >= n) i1 = n - 1;
    int k = 0;
    for (int i = i0; i <= i1; i++) {
        int lo = a0 > i * m ? a0 : i * m;
        int hi = a1 < (i + 1) * m ? a1 : (i + 1) * m;
        if (hi > lo) {
            idx[k] = i;
            w[k++] = (double)(hi - lo) / (double)n;
        }
    }
    return k;
}

void IconResample(const unsigned *src, int n, unsigned *dst, int m) {
    if (n < 1 || m < 1) return;
    if (n > MAXN || m > MAXM) {   // 범위 밖 크기는 가장 가까운 점 (스택을 아끼려는 안전장치)
        for (int y = 0; y < m; y++) for (int x = 0; x < m; x++) dst[y * m + x] = src[(y * n / m) * n + x * n / m];
        return;
    }
    static double lin[256];
    static int init;
    double pm[MAXN * MAXN][4];             // 선형광·미리곱 r g b a
    double tmp[MAXN * MAXM][4];            // 가로로 늘린 것 (n 행 x m 열)
    if (!init) { for (int i = 0; i < 256; i++) lin[i] = ToLinear((unsigned)i); init = 1; }
    for (int i = 0; i < n * n; i++) {
        unsigned p = src[i];
        double a = ((p >> 24) & 255) / 255.0;
        pm[i][0] = lin[(p >> 16) & 255] * a; pm[i][1] = lin[(p >> 8) & 255] * a; pm[i][2] = lin[p & 255] * a; pm[i][3] = a;
    }
    int idx[MAXN]; double w[MAXN];
    for (int ox = 0; ox < m; ox++) {
        int k = Weights(n, m, ox, idx, w);
        for (int y = 0; y < n; y++) {
            double acc[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < k; j++) for (int ch = 0; ch < 4; ch++) acc[ch] += w[j] * pm[y * n + idx[j]][ch];
            for (int ch = 0; ch < 4; ch++) tmp[y * m + ox][ch] = acc[ch];
        }
    }
    for (int oy = 0; oy < m; oy++) {
        int k = Weights(n, m, oy, idx, w);
        for (int ox = 0; ox < m; ox++) {
            double acc[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < k; j++) for (int ch = 0; ch < 4; ch++) acc[ch] += w[j] * tmp[idx[j] * m + ox][ch];
            double a = acc[3] < 0 ? 0 : acc[3] > 1 ? 1 : acc[3];
            unsigned r = 0, g = 0, b = 0, A = (unsigned)(a * 255.0 + 0.5);
            if (a > 1e-6) {
                r = ToSrgb(acc[0] / a); g = ToSrgb(acc[1] / a); b = ToSrgb(acc[2] / a);   // 비-미리곱 sRGB
                r = (r * A + 127) / 255; g = (g * A + 127) / 255; b = (b * A + 127) / 255; // 미리곱
            }
            dst[oy * m + ox] = (A << 24) | (r << 16) | (g << 8) | b;
        }
    }
}
