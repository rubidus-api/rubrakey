// layout_icon_style.c — 자판마다 다른 아이콘 글자·색 (layout_icon_style.h).
#include "layout_icon_style.h"
#include <string.h>

// 실리는 자판: 아래 줄 글자색(Rubra 바탕에서 읽히도록 Lighten 이 밝게 맞춘다). 같은 자판의 내장판과 파일판은 색을 나눈다.
static const struct { const wchar_t *abbrev; unsigned rgb; } kKnown[] = {
    { L"KO2S", 0xD6F0FFu }, { L"KO2B", 0xD6F0FFu },   // 두벌식 — 맑은 하늘
    { L"KO3F", 0xBDF7C8u }, { L"KO3B", 0xBDF7C8u },   // 세벌식 최종 — 민트
    { L"KO39", 0x99F6E4u },                           // 세벌식 390 — 아쿠아
    { L"KO11", 0xE2F7A1u },                           // 세벌식 3-2011 — 라임 크림
    { L"KO12", 0xC7D2FEu },                           // 세벌식 3-2012 — 연남색
    { L"KOSA", 0xFED7AAu },                           // 순아래 — 살구
    { L"KO1H", 0xE9D5FFu },                           // 한 손 — 라벤더
    { L"KOEX", 0xFDE68Au },                           // 예제 한글 — 샌드 골드
    { L"ENQW", 0xF3F4F6u },                           // QWERTY — 은백색
    { L"ENDV", 0xFECACAu }, { L"ENDX", 0xFECACAu },   // Dvorak — 코랄 블러시
    { L"ENAR", 0xFEF08Au },                           // ARTSEY — 연레몬
    { L"ZHSP", 0xFDE047u },                           // 중국어 간체 — 황금
    { L"ZHTP", 0xFDBA74u },                           // 중국어 번체 — 밝은 주황
    { L"JARO", 0xF9A8D4u },                           // 일본어 — 벚꽃 분홍
};
// 모르는 자판(사용자 자판)에 쓸 밝은 색
static const unsigned kSpare[] = { 0xC4F1BEu, 0xA5F3FCu, 0xDDD6FEu, 0xFDE68Au, 0xFECDD3u, 0xBBF7D0u, 0xBFDBFEu, 0xFED7AAu };

int LayoutIcon_KnownCount(void) { return (int)(sizeof kKnown / sizeof kKnown[0]); }
const wchar_t *LayoutIcon_KnownAbbrev(int i) { return (i >= 0 && i < LayoutIcon_KnownCount()) ? kKnown[i].abbrev : L""; }

// 점 글꼴에 있는 글자(A-Z 0-9 -)만 쓴다: 소문자는 대문자로, 나머지는 '?'.
static wchar_t Glyph(wchar_t c) {
    if (c >= L'a' && c <= L'z') return (wchar_t)(c - 32);
    return ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-') ? c : L'?';
}

// 언어마다 글자색 (Rubra #9B1B30 바탕 위; Lighten 이 대비를 맞춘다). 모르는 언어는 abbrev 앞 두 글자로 고른다.
static const struct { const wchar_t *lang; unsigned rgb; } kLang[] = {
    { L"KO", 0xFFFFFFu },   // 한국어 — 순백색 (Rubra 기본 흰 글씨)
    { L"EN", 0xBAE6FDu },   // 영어 — 하늘색
    { L"CN", 0xFDE047u },   // 중국어 — 황금색
    { L"JP", 0xFBCFE8u },   // 일본어 — 연분홍
};

// 바탕(LI_BACKGROUND_RGB, #9B1B30)과의 대비가 충분하도록 색을 밝게 한다 (감마 2 근사 휘도: 대비 = (L + 0.05) / (Lbg + 0.05) ≥ 4.5 ⇔ L ≥ LI_MIN_CONTRAST_LUM).
static unsigned Lighten(unsigned rgb) {
    unsigned c[3] = { (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF };
    for (int tries = 0; tries < 40; tries++) {
        double r = c[0] / 255.0, g = c[1] / 255.0, b = c[2] / 255.0;
        if (0.2126 * r * r + 0.7152 * g * g + 0.0722 * b * b >= LI_MIN_CONTRAST_LUM) break;
        for (int k = 0; k < 3; k++) c[k] = 255 - (255 - c[k]) * 90 / 100;
    }
    return (c[0] << 16) | (c[1] << 8) | c[2];
}

bool LayoutIcon_Style(const wchar_t *abbrev, LayoutIconStyle *out) {
    memset(out, 0, sizeof *out);
    const wchar_t *a = abbrev && abbrev[0] ? abbrev : L"?";
    if (!wcscmp(a, L"--")) {   // 무간섭(직접 입력) 모드
        wcscpy(out->top, L"--"); wcscpy(out->bottom, L"--"); out->rgb = out->langRgb = Lighten(0xCCCCCCu);
        return true;
    }
    size_t n = wcslen(a);
    // 위 줄: 언어 — 앞 두 글자 (ZH → CN, JA → JP). 한 글자뿐이면 그 글자 하나.
    if (n >= 2 && !wcsncmp(a, L"ZH", 2)) wcscpy(out->top, L"CN");
    else if (n >= 2 && !wcsncmp(a, L"JA", 2)) wcscpy(out->top, L"JP");
    else { out->top[0] = Glyph(a[0]); if (n >= 2) out->top[1] = Glyph(a[1]); }
    // 아래 줄: 자판 — 뒤 두 글자. 네 글자 미만이면 있는 만큼(두 글자 이하는 위와 같은 글자를 쓰지 않도록 뒤쪽).
    if (n >= 4) { out->bottom[0] = Glyph(a[2]); out->bottom[1] = Glyph(a[3]); }
    else if (n == 3) { out->bottom[0] = Glyph(a[1]); out->bottom[1] = Glyph(a[2]); }
    else if (n == 2) { out->bottom[0] = Glyph(a[0]); out->bottom[1] = Glyph(a[1]); }
    else { out->bottom[0] = Glyph(a[0]); }
    out->langRgb = 0;
    for (size_t i = 0; i < sizeof kLang / sizeof kLang[0]; i++)
        if (!wcscmp(out->top, kLang[i].lang)) out->langRgb = Lighten(kLang[i].rgb);
    if (!out->langRgb) {   // 모르는 언어: 위 두 글자로 색을 고른다
        unsigned hl = 2166136261u;
        for (const wchar_t *p = out->top; *p; p++) hl = (hl ^ (unsigned)*p) * 16777619u;
        out->langRgb = Lighten(kSpare[(hl >> 3) % (sizeof kSpare / sizeof kSpare[0])]);
    }
    for (int i = 0; i < LayoutIcon_KnownCount(); i++)
        if (!wcscmp(a, kKnown[i].abbrev)) { out->rgb = Lighten(kKnown[i].rgb); return true; }
    // 모르는 자판: abbrev 로 색을 고른다(같은 abbrev 는 늘 같은 색)
    unsigned h = 2166136261u;
    for (const wchar_t *p = a; *p; p++) h = (h ^ (unsigned)*p) * 16777619u;
    out->rgb = Lighten(kSpare[h % (sizeof kSpare / sizeof kSpare[0])]);
    return true;
}
