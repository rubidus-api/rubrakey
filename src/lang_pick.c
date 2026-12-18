// lang_pick.c — RFC-0027 P2. 판단만 한다 — 시험이 돈다(T098).
#include "lang_pick.h"
#include "comp_state.h"
#include "profile_langs.h"

int LangPick_Layout(const LangPickItem *items, int n, int lang, const wchar_t *remembered) {
    if (!items || n <= 0) return -1;
    if (remembered && remembered[0]) {
        for (int i = 0; i < n; ++i)
            if (items[i].enabled && items[i].name && wcscmp(items[i].name, remembered) == 0) return i;
    }
    if (lang != PROFILE_LANG_EN) return -1;
    for (int i = 0; i < n; ++i)
        if (items[i].enabled && items[i].type == 0 /*PASSTHROUGH = 쿼티*/) return i;
    for (int i = 0; i < n; ++i)
        if (items[i].enabled && !CompState_IsHangulType(items[i].type)) return i;
    return -1;
}

void ModTap_Down(ModTap *t, unsigned vk, unsigned watch) {
    if (!t) return;
    if (vk == watch) { if (!t->armed) t->armed = true; }   // 처음 누름 또는 자동 반복
    else t->armed = false;                                 // 다른 키 — 조합(Ctrl+C 등)이다
}

bool ModTap_Up(ModTap *t, unsigned vk, unsigned watch) {
    if (!t) return false;
    if (vk != watch) return false;
    bool tap = t->armed;
    t->armed = false;
    return tap;
}

bool ModTap_Peek(const ModTap *t, unsigned vk, unsigned watch) {
    return t && watch && vk == watch && t->armed;
}

bool ModTap_IsLoneModifier(unsigned vk) {
    return vk >= 0xA0u && vk <= 0xA5u;   // VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU
}
