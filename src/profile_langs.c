// profile_langs.c — 등록할 언어 정하기 (RFC-0027). Windows API 없이 돈다.
#include "profile_langs.h"
#include <wchar.h>
#include <wctype.h>

const ProfileLang g_profileLangs[PROFILE_LANG_COUNT] = {
    { L"ko", 0x0412 },   // 한국어 — 처음부터의 프로필
    { L"en", 0x0409 },   // English (United States)
};

static bool SameCode(const wchar_t *a, const wchar_t *b) {
    for (; *a && *b; ++a, ++b)
        if (towlower((wint_t)*a) != towlower((wint_t)*b)) return false;
    return *a == *b;
}

int ProfileLangs_Index(const wchar_t *code) {
    if (!code) return -1;
    for (int i = 0; i < PROFILE_LANG_COUNT; ++i)
        if (SameCode(code, g_profileLangs[i].code)) return i;
    return -1;
}

int ProfileLangs_IndexOfLangId(unsigned short langid) {
    for (int i = 0; i < PROFILE_LANG_COUNT; ++i)
        if (g_profileLangs[i].langid == langid) return i;
    return -1;
}

unsigned ProfileLangs_Mask(const wchar_t *const *names, const unsigned *values, size_t n) {
    unsigned mask = 0;
    for (size_t i = 0; i < n; ++i) {
        int at = ProfileLangs_Index(names ? names[i] : NULL);
        if (at >= 0 && values && values[i] != 0) mask |= 1u << at;
    }
    return mask ? mask : 1u << PROFILE_LANG_KO;
}
