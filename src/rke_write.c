// rke_write.c — 표를 .rke 원본으로 적는다 (RFC-0026 P1b). 도구 쪽 전용(입력기 DLL 에는 없다).
//   어느 판의 원본이든 일단 표로 읽고(klay.c), 그 표를 .rke 로 적는다. 그래서 옛 판의 Extends·Include 도
//   풀린 채로 옮겨진다. 적은 것은 다시 읽어 같은 표인지 견준다(Rke_SameLayout) — 다르면 옮기지 않는다.
#include "rke_write.h"
#include "hangul_layout.h"
#include "chord_layout.h"
#include "seq_layout.h"
#include "fsm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const wchar_t *const kCho  = L"ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ";
static const wchar_t *const kJung = L"ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ";
static const wchar_t *const kJong = L" ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ";

// ── 늘어나는 글월 ─────────────────────────────────────────────────────────────
typedef struct { wchar_t *p; size_t n, cap; bool bad; } W;
static void Put(W *w, const wchar_t *s) {
    if (w->bad || !s) return;
    size_t k = wcslen(s);
    if (w->n + k + 1 > w->cap) {
        size_t cap = w->cap ? w->cap : 4096;
        while (cap < w->n + k + 1) cap *= 2;
        wchar_t *q = (wchar_t *)realloc(w->p, cap * sizeof(wchar_t));
        if (!q) { w->bad = true; return; }
        w->p = q; w->cap = cap;
    }
    wmemcpy(w->p + w->n, s, k + 1);
    w->n += k;
}
static void PutCh(W *w, wchar_t c) { wchar_t t[2] = { c, 0 }; Put(w, t); }
static void PutInt(W *w, long v) { wchar_t t[24]; swprintf(t, 24, L"%ld", v); Put(w, t); }

static void Fail(KlayDiag *d, const wchar_t *msg) {
    KlayDiag_Add(d, KLAY_SEV_ERROR, 0, 1, L"E-RKE-CONVERT", msg,
                 L"this part has no .rke form yet - keep the old file and report it");
}

// ── 낱말 ─────────────────────────────────────────────────────────────────────
static const wchar_t *const kVerbs[] = {
    L"text", L"symbol", L"key", L"mod", L"layer", L"oneshot", L"sticky", L"momentary", L"toggle", L"switch",
    L"pointer", L"mouse", L"macro", L"cancel", L"reset", L"wait", L"with", L"endwith", NULL };
static bool IsVerb(const wchar_t *s) { for (int i = 0; kVerbs[i]; i++) if (!wcscmp(kVerbs[i], s)) return true; return false; }

// 따옴표 없이 적어도 같은 낱말로 읽히는가
static bool Bare(const wchar_t *s) {
    size_t n = wcslen(s);
    if (!n || !wcscmp(s, L"rem")) return false;
    if (s[n - 1] == L'.' || s[n - 1] == L',') return false;
    for (size_t i = 0; i < n; i++) {
        wchar_t c = s[i];
        if (c <= 0x20 || c == 0x7F || c == L'"' || c == L'\'' || c == L'\\' || c == 0x3000 || c == 0xFEFF) return false;
    }
    return true;
}
static void Quoted(W *w, const wchar_t *s) {
    PutCh(w, L'"');
    for (; *s; s++) {
        if (*s == L'"' || *s == L'\\') { PutCh(w, L'\\'); PutCh(w, *s); }
        else if (*s == L'\n') Put(w, L"\\n");
        else if (*s == L'\t') Put(w, L"\\t");
        else if (*s < 0x20 || *s == 0x7F) { wchar_t t[16]; swprintf(t, 16, L"\\u{%X}", (unsigned)*s); Put(w, t); }
        else PutCh(w, *s);
    }
    PutCh(w, L'"');
}
static void Word(W *w, const wchar_t *s) { if (Bare(s)) Put(w, s); else Quoted(w, s); }
static bool Ident(const wchar_t *s) {
    if (!s || !((*s >= L'a' && *s <= L'z') || (*s >= L'A' && *s <= L'Z') || *s == L'_')) return false;
    for (const wchar_t *p = s + 1; *p; p++)
        if (!((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9') || *p == L'_')) return false;
    return wcslen(s) < 32;
}

// ── 머리 ─────────────────────────────────────────────────────────────────────
static void Meta(W *w, const wchar_t *head, const wchar_t *v) {
    if (!v || !v[0]) return;
    Put(w, head); PutCh(w, L' ');
    // 낱말 사이 빈칸 하나로 이어 읽으므로, 모든 낱말이 맨 낱말이고 빈칸이 하나씩이면 그대로 적는다
    bool plain = v[0] != L' ' && !wcsstr(v, L"  ") && v[wcslen(v) - 1] != L' ';
    for (const wchar_t *p = v; plain && *p; ) {
        const wchar_t *e = wcschr(p, L' ');
        size_t k = e ? (size_t)(e - p) : wcslen(p);
        wchar_t t[512];
        if (k >= 512) { plain = false; break; }
        wmemcpy(t, p, k); t[k] = 0;
        if (!Bare(t) || wcschr(t, L',')) plain = false;
        p = e ? e + 1 : p + k;
    }
    if (plain) Put(w, v); else Quoted(w, v);
    Put(w, L".\n");
}

// ── 짝 (글쇠 낱말 ↔ 글자 낱말) ─────────────────────────────────────────────────
typedef struct { wchar_t k[24], v[24]; int n; } Run;
static void Flush(W *w, Run *r, bool *first) {
    if (!r->n) return;
    if (!*first) Put(w, L",\n    ");
    *first = false;
    r->k[r->n] = 0; r->v[r->n] = 0;
    Word(w, r->k); PutCh(w, L' '); Word(w, r->v);   // Word: 이어 붙여 rem 이 되면 따옴표
    r->n = 0;
}
// 한 글자 글쇠와 한 글자 값의 짝. 둘 다 맨 낱말로 적을 수 있으면 이어 붙여 낱말 하나로 만든다.
static void Pair(W *w, Run *r, bool *first, wchar_t key, wchar_t val) {
    wchar_t ks[2] = { key, 0 }, vs[2] = { val, 0 };
    bool ok = Bare(ks) && Bare(vs) && key != L'_';
    // 이어 붙인 낱말의 끝이 점·쉼표가 되면 안 된다 — 그 글자는 따로 적는다
    if (ok && r->n < 16) { r->k[r->n] = key; r->v[r->n] = val; r->n++; return; }
    Flush(w, r, first);
    if (ok) { r->k[0] = key; r->v[0] = val; r->n = 1; return; }
    if (!*first) Put(w, L",\n    ");
    *first = false;
    if (key == L' ') Quoted(w, L" "); else Word(w, ks);
    PutCh(w, L' ');
    Word(w, vs);
}

// ── 정적 ─────────────────────────────────────────────────────────────────────
static bool WriteStatic(W *w, const LayoutConfig *lc) {
    Run r = { .n = 0 }; bool first = true, any = false;
    for (int k = 0; k < 256; k++) {
        if (!lc->charMap[k] || lc->charMap[k] == (wchar_t)k) continue;   // 제자리는 적지 않는다
        if (!any) Put(w, L"char ");
        any = true;
        Pair(w, &r, &first, (wchar_t)k, lc->charMap[k]);
    }
    Flush(w, &r, &first);
    if (any) Put(w, L".\n");
    return true;
}

// ── 한글 ─────────────────────────────────────────────────────────────────────
static wchar_t JamoChar(int type, int idx) {
    if (type == JAMO_CHO && idx >= 0 && idx < 19) return kCho[idx];
    if (type == JAMO_JUNG && idx >= 0 && idx < 21) return kJung[idx];
    if (type == JAMO_JONG && idx >= 1 && idx < 28) return kJong[idx];
    return 0;
}
static const wchar_t *KindWord(int type, bool dubeol) {
    if (dubeol) return L"jamo";
    return type == JAMO_CHO ? L"cho" : type == JAMO_JUNG ? L"mid" : L"jong";
}

// 가드 프로그램(후위) → 식. 괄호가 필요한 부분은 이름 붙인 가드로 떼어 낸다(.rke 식에는 괄호가 없다).
typedef struct { int kind; int a; int l, r; } GNode;   // kind: 0 상태 있나, 1 번호, 2 수, 3 not, 4 and, 5 or, 6.. 견줌
typedef struct { GNode n[64]; int count; } GTree;
static int Decode(const unsigned char *code, int len, GTree *t) {
    int st[32], sp = 0;
    t->count = 0;
    for (int i = 0; i < len; i++) {
        unsigned char op = code[i];
        if (t->count >= 64) return -1;
        GNode *g = &t->n[t->count];
        if (op == HLG_HAS || op == HLG_IDX || op == HLG_NUM) {
            if (i + 1 >= len || sp >= 32) return -1;
            g->kind = op == HLG_HAS ? 0 : op == HLG_IDX ? 1 : 2; g->a = code[++i];
            st[sp++] = t->count++;
        } else if (op == HLG_NOT) {
            if (sp < 1) return -1;
            g->kind = 3; g->l = st[--sp]; st[sp++] = t->count++;
        } else if (op == HLG_AND || op == HLG_OR || (op >= HLG_EQ && op <= HLG_EQ + 5)) {
            if (sp < 2) return -1;
            g->kind = op == HLG_AND ? 4 : op == HLG_OR ? 5 : 6 + (op - HLG_EQ);
            g->r = st[--sp]; g->l = st[--sp]; st[sp++] = t->count++;
        } else return -1;
    }
    return sp == 1 ? st[0] : -1;
}
typedef struct { wchar_t name[16]; wchar_t text[256]; } GDef;
typedef struct { GDef d[64]; int n; } GDefs;
static const wchar_t *const kState[] = { L"cho", L"jung", L"jong", L"empty" };
static const wchar_t *const kCmp[] = { L"eq", L"ne", L"lt", L"le", L"gt", L"ge" };
static bool Expr(const GTree *t, int at, GDefs *defs, wchar_t *out, size_t cap);
// 자식이 그 자리에서 괄호 없이 읽히지 않으면 가드로 떼어 이름을 쓴다
static bool Child(const GTree *t, int at, int parentKind, GDefs *defs, wchar_t *out, size_t cap) {
    int k = t->n[at].kind;
    bool needName = (parentKind == 3 && k >= 3) || (parentKind == 4 && k == 5);
    if (!needName) return Expr(t, at, defs, out, cap);
    if (defs->n >= 64) return false;
    GDef *d = &defs->d[defs->n];
    swprintf(d->name, 16, L"part%d", defs->n + 1);
    defs->n++;
    if (!Expr(t, at, defs, d->text, 256)) return false;
    lstrcpynW(out, d->name, (int)cap);
    return true;
}
static bool Expr(const GTree *t, int at, GDefs *defs, wchar_t *out, size_t cap) {
    const GNode *g = &t->n[at];
    wchar_t a[256], b[256];
    switch (g->kind) {
        case 0: case 1: if (g->a > 3) return false; lstrcpynW(out, kState[g->a], (int)cap); return true;
        case 2: swprintf(out, cap, L"%d", g->a); return true;
        case 3: if (!Child(t, g->l, 3, defs, a, 256)) return false; swprintf(out, cap, L"not %ls", a); return true;
        case 4: case 5:
            if (!Child(t, g->l, g->kind, defs, a, 256) || !Child(t, g->r, g->kind, defs, b, 256)) return false;
            swprintf(out, cap, L"%ls %ls %ls", a, g->kind == 4 ? L"and" : L"or", b); return true;
        default:
            if (t->n[g->l].kind > 2 || t->n[g->r].kind > 2) return false;
            if (!Expr(t, g->l, defs, a, 256) || !Expr(t, g->r, defs, b, 256)) return false;
            swprintf(out, cap, L"%ls %ls %ls", a, kCmp[g->kind - 6], b); return true;
    }
}

static bool WriteChordBody(W *w, const ChordLayout *cl, bool hangulEngine, KlayDiag *diag);

static bool WriteHangul(W *w, const HangulLayout *hl, KlayDiag *diag) {
    const bool dubeol = hl->composition == HL_DUBEOL;
    if (hl->moachigi) Put(w, L"moachigi.\n");
    // 가드 (적은 차례가 곧 우선순위다): 같은 조건·같은 자리가 이어지면 한 문장으로
    GDefs defs = { .n = 0 };
    wchar_t guardName[HL_MAX_GUARDED][16];
    int nNamed = 0;
    unsigned char codes[HL_MAX_GUARDED][HL_GUARD_CODE]; int codeLens[HL_MAX_GUARDED];
    for (int i = 0; i < hl->guardedCount; i++) {
        const HangulGuarded *g = &hl->guarded[i];
        int found = -1;
        for (int j = 0; j < nNamed; j++)
            if (codeLens[j] == g->len && !memcmp(codes[j], g->code, g->len)) { found = j; break; }
        if (found >= 0) continue;
        GTree t;
        int root = Decode(g->code, g->len, &t);
        wchar_t text[256];
        if (root < 0 || !Expr(&t, root, &defs, text, 256) || defs.n >= 64) { Fail(diag, L"a guarded key has a condition that cannot be written"); return false; }
        GDef *d = &defs.d[defs.n++];
        swprintf(d->name, 16, L"when%d", nNamed + 1);
        lstrcpynW(d->text, text, 256);
        lstrcpynW(guardName[nNamed], d->name, 16);
        memcpy(codes[nNamed], g->code, g->len); codeLens[nNamed] = g->len;
        nNamed++;
    }
    for (int i = 0; i < defs.n; i++) { Put(w, L"guard "); Put(w, defs.d[i].name); PutCh(w, L' '); Put(w, defs.d[i].text); Put(w, L".\n"); }

    // 가드 없는 글쇠: 자리마다 한 문장 (두 벌이면 jamo 한 문장)
    static const int types[] = { JAMO_CHO, JAMO_JUNG, JAMO_JONG };
    for (int ti = 0; ti < 3; ti++) {
        if (dubeol && ti > 0) break;
        Run r = { .n = 0 }; bool first = true, any = false;
        for (int k = 0; k < 128; k++) {
            int ty = hl->keymap[k].type;
            if (ty == JAMO_NONE) continue;
            if (dubeol ? ty == JAMO_JONG : ty != types[ti]) continue;
            // 가드만 있는 글쇠는 빌더가 첫 가드 값을 기본으로 채운다 — 원래 맨 줄이 없었으면 적지 않는다
            bool guardOnly = false;
            for (int g = 0; g < hl->guardedCount; g++)
                if (hl->guarded[g].key == (unsigned char)k) { guardOnly = (int)hl->guarded[g].r.type == (int)ty && hl->guarded[g].r.index == hl->keymap[k].index; break; }
            if (guardOnly) continue;
            wchar_t ch = JamoChar(ty, hl->keymap[k].index);
            if (!ch) { Fail(diag, L"a key maps to a jamo number with no letter"); return false; }
            if (!any) { Put(w, KindWord(ty, dubeol)); PutCh(w, L' '); }
            any = true;
            Pair(w, &r, &first, (wchar_t)k, ch);
        }
        Flush(w, &r, &first);
        if (any) Put(w, L".\n");
    }
    if (dubeol) {
        for (int k = 0; k < 128; k++)
            if (hl->keymap[k].type == JAMO_JONG) { Fail(diag, L"a two-set layout that maps a key to a final consonant"); return false; }
    }
    {   // 그냥 글자 (B27)
        Run r = { .n = 0 }; bool first = true, any = false;
        for (int k = 0; k < 128; k++) {
            if (!hl->chars[k]) continue;
            if (!any) Put(w, L"char ");
            any = true;
            Pair(w, &r, &first, (wchar_t)k, hl->chars[k]);
        }
        Flush(w, &r, &first);
        if (any) Put(w, L".\n");
    }
    // 가드 붙은 글쇠
    for (int i = 0; i < hl->guardedCount; ) {
        const HangulGuarded *g = &hl->guarded[i];
        int gi = 0;
        for (int j = 0; j < nNamed; j++) if (codeLens[j] == g->len && !memcmp(codes[j], g->code, g->len)) { gi = j; break; }
        if (dubeol && g->r.type == JAMO_JONG) { Fail(diag, L"a two-set layout with a guarded final consonant"); return false; }
        Put(w, KindWord(g->r.type, dubeol)); Put(w, L" when "); Put(w, guardName[gi]); Put(w, L", ");
        Run r = { .n = 0 }; bool first = true;
        int j = i;
        for (; j < hl->guardedCount; j++) {
            const HangulGuarded *h = &hl->guarded[j];
            if (h->len != g->len || memcmp(h->code, g->code, g->len) || (dubeol ? false : h->r.type != g->r.type)) break;
            wchar_t ch = JamoChar(h->r.type, h->r.index);
            if (!ch) { Fail(diag, L"a guarded key maps to a jamo number with no letter"); return false; }
            Pair(w, &r, &first, (wchar_t)h->key, ch);
        }
        Flush(w, &r, &first);
        Put(w, L".\n");
        i = j;
    }
    // 겹낱자: 적힌 차례 그대로, 같은 자리가 이어지는 동안 한 문장
    for (int i = 0; i < hl->combineCount; ) {
        int ty = hl->combines[i].type, col = 0, j = i;
        Put(w, L"combine "); Put(w, ty == JAMO_CHO ? L"cho" : ty == JAMO_JUNG ? L"mid" : L"jong");
        for (; j < hl->combineCount && hl->combines[j].type == ty; j++) {
            const HangulCombine *c = &hl->combines[j];
            wchar_t a = JamoChar(c->type, c->a), b = JamoChar(c->type, c->b), res = JamoChar(c->type, c->result);
            if (!a || !b || !res) { Fail(diag, L"a combine rule uses a jamo number with no letter"); return false; }
            if (col == 10) { Put(w, L"\n       "); col = 0; }
            col++;
            PutCh(w, L' '); PutCh(w, a); PutCh(w, b); PutCh(w, res);
        }
        Put(w, L".\n");
        i = j;
    }
    if (hl->chord) return WriteChordBody(w, (const ChordLayout *)hl->chord, true, diag);
    return true;
}

// ── 조합 ─────────────────────────────────────────────────────────────────────
static bool Mods(W *w, int mod) {
    for (int bit = 1; bit <= 0x80; bit <<= 1) {
        if (!(mod & bit)) continue;
        const wchar_t *n = ChordLayout_ModName(bit);
        if (!n) return false;
        PutCh(w, L' '); Put(w, n);
    }
    return true;
}
static const wchar_t *Btn(int b) { return b == 1 ? L"right" : b == 2 ? L"middle" : L"left"; }
static void Vector(W *w, int dx, int dy, bool wheel) {
    if (dy) { bool up = wheel ? dy > 0 : dy < 0; Put(w, up ? L" up " : L" down "); PutInt(w, dy < 0 ? -dy : dy); }
    if (dx) { Put(w, dx > 0 ? L" right " : L" left "); PutInt(w, dx < 0 ? -dx : dx); }
    if (!dx && !dy) Put(w, L" 0 0");
}
static void Profile(W *w, int prof, bool wheel) {
    static const wchar_t *const names[] = { L"slow", L"normal", L"fast", L"scroll" };
    int def = wheel ? CPROF_SCROLL : CPROF_NORMAL;
    if (prof < 0 || prof == def || prof > CPROF_SCROLL) return;
    Put(w, L" profile "); Put(w, names[prof]);
}
static bool Action(W *w, const ChordLayout *cl, const ChordEntry *e, bool hangulEngine, KlayDiag *diag) {
    const wchar_t *tx = ChordLayout_Text(cl, e->text);
    switch ((ChordActionType)e->act) {
        case CA_TEXT: case CA_SYMBOL: {
            bool bareOk = (e->act == CA_SYMBOL) == hangulEngine && Bare(tx) && !IsVerb(tx);
            if (!bareOk) Put(w, e->act == CA_SYMBOL ? L"symbol " : L"text ");
            Word(w, tx);
            return true; }
        case CA_KEY: {
            wchar_t n[24];
            if (!ChordLayout_KeyName(e->vk, e->keyExt, n, 24)) { Fail(diag, L"a key with no name"); return false; }
            Put(w, L"key "); Put(w, n);
            if (!Mods(w, e->mod)) { Fail(diag, L"an unknown modifier"); return false; }
            return true; }
        case CA_MOD_ONESHOT: {
            const wchar_t *n = ChordLayout_ModName(e->mod);
            if (!n) { Fail(diag, L"a one-shot of several modifiers at once"); return false; }
            if (e->isHold && !e->holdOneshot) Put(w, L"mod "); else Put(w, L"oneshot ");
            Put(w, n);
            return true; }
        case CA_LAYER_ONESHOT:
            Put(w, (e->isHold && !e->holdOneshot) ? L"momentary " : L"oneshot layer ");
            Put(w, cl->layerNames[e->targetLayer]);
            return true;
        case CA_LAYER_TOGGLE: Put(w, L"toggle "); Put(w, cl->layerNames[e->targetLayer]); return true;
        case CA_LAYER_SWITCH: Put(w, L"switch "); Put(w, cl->layerNames[e->targetLayer]); return true;
        case CA_RESET:
            Put(w, L"reset");
            if (e->targetLayer != 0) { PutCh(w, L' '); Put(w, cl->layerNames[e->targetLayer]); }
            return true;
        case CA_MOUSE_MOVE: Put(w, L"mouse move "); PutInt(w, e->p1); PutCh(w, L' '); PutInt(w, e->p2); return true;
        case CA_MOUSE_BTN:  Put(w, L"mouse "); Put(w, e->p2 == 1 ? L"down " : e->p2 == 2 ? L"up " : L"click "); Put(w, Btn(e->p1)); return true;
        case CA_MOUSE_WHEEL: Put(w, L"mouse wheel "); PutInt(w, e->p1); return true;
        case CA_PTR_MOVE: case CA_PTR_WHEEL: {
            bool wheel = e->act == CA_PTR_WHEEL;
            Put(w, wheel ? L"pointer wheel" : L"pointer move");
            Vector(w, e->p1, e->p2, wheel);
            Profile(w, e->prof, wheel);
            return true; }
        case CA_PTR_BTN:
            Put(w, L"pointer "); Put(w, e->p2 == 1 ? L"down " : e->p2 == 2 ? L"up " : e->p2 == 3 ? L"dragtoggle " : L"click ");
            Put(w, Btn(e->p1));
            return true;
        case CA_CANCEL: Put(w, L"cancel"); return true;
        case CA_MACRO: Put(w, L"macro "); Put(w, cl->macros[e->p1].name); return true;
    }
    Fail(diag, L"an action with no .rke form");
    return false;
}
static bool Step(W *w, const ChordLayout *cl, const ChordMacroStep *s, KlayDiag *diag) {
    switch (s->kind) {
        case MS_TEXT: Put(w, L"text "); Word(w, ChordLayout_Text(cl, s->text)); return true;
        case MS_KEY: {
            wchar_t n[24];
            if (!ChordLayout_KeyName(s->vk, s->p1, n, 24)) { Fail(diag, L"a macro key with no name"); return false; }
            Put(w, L"key "); Put(w, n);
            return Mods(w, s->mod); }
        case MS_PTR: {
            ChordEntry e; memset(&e, 0, sizeof e);
            e.act = s->vk; e.p1 = s->p1; e.p2 = s->p2; e.prof = s->prof;
            return Action(w, cl, &e, false, diag); }
        case MS_WAIT: Put(w, L"wait "); PutInt(w, s->p1); return true;
        case MS_WITH: Put(w, L"with"); return Mods(w, s->mod);
        case MS_ENDWITH: Put(w, L"endwith"); return true;
    }
    Fail(diag, L"a macro step with no .rke form");
    return false;
}

// 같은 층·같은 글쇠·같은 tap/hold 가 앞에 또 있으면 이 줄은 죽은 줄이다 (처음 것이 이긴다, FindEntry)
static bool Live(const ChordLayout *cl, int i) {
    const ChordEntry *e = &cl->chords[i];
    for (int j = cl->layerFirst[e->layer]; j < i; j++)
        if (cl->chords[j].mask == e->mask && cl->chords[j].isHold == e->isHold) return false;
    return true;
}

static bool WriteChordBody(W *w, const ChordLayout *cl, bool hangulEngine, KlayDiag *diag) {
    // 글쇠: 비트 차례대로. 비어 있는 비트는 .rke 에서 메워진다(비트 번호는 바뀌어도 하는 일은 같다).
    wchar_t keyOf[32] = { 0 };
    int maxBit = -1;
    for (int k = 0; k < 128; k++) if (cl->keyBit[k] >= 0) { keyOf[cl->keyBit[k]] = (wchar_t)k; if (cl->keyBit[k] > maxBit) maxBit = cl->keyBit[k]; }
    if (maxBit < 0) return true;
    Put(w, L"keys");
    {
        // 맨 낱말로 이을 수 있는 글쇠는 잇고(스페이스 바는 _), 점·쉼표·따옴표·밑줄·\ 는 따로 따옴표로 —
        //   이은 낱말의 끝이 점이 되거나 낱말이 rem 이 되면 다르게 읽힌다 (Word 가 rem 을 감싼다)
        wchar_t run[40]; int n = 0;
        for (int b2 = 0; b2 <= maxBit; b2++) {
            wchar_t c = keyOf[b2];
            if (!c) continue;
            bool plain = c == L' ' || (c > L' ' && c != 0x7F && c != L'_' && c != L'"' && c != L'\'' && c != L'\\' && c != L'.' && c != L',');
            if (plain) { run[n++] = c == L' ' ? L'_' : c; continue; }
            if (n) { run[n] = 0; PutCh(w, L' '); Word(w, run); n = 0; }
            wchar_t t[2] = { c, 0 };
            PutCh(w, L' '); Quoted(w, t);
        }
        if (n) { run[n] = 0; PutCh(w, L' '); Word(w, run); }
    }
    Put(w, L".\n");
    if (cl->comboTermMs != 50) { Put(w, L"chordterm "); PutInt(w, cl->comboTermMs); Put(w, L".\n"); }
    if (cl->holdTermMs != 200) { Put(w, L"holdterm "); PutInt(w, cl->holdTermMs); Put(w, L".\n"); }
    if (cl->holdPolicy == CHORD_HOLD_TIMEOUT) Put(w, L"holdpolicy timeout.\n");
    for (int l = 0; l < cl->layerCount; l++)
        if (!Ident(cl->layerNames[l])) { Fail(diag, L"a layer name that is not a plain word"); return false; }
    // 매크로가 조합보다 먼저 (조합이 이름으로 가리킨다)
    for (int m = 0; m < cl->macroCount; m++) {
        const ChordMacro *mc = &cl->macros[m];
        if (!Ident(mc->name)) { Fail(diag, L"a macro name that is not a plain word"); return false; }
        Put(w, L"macro "); Put(w, mc->name);
        for (int s = 0; s < mc->count; s++) { Put(w, L",\n      "); if (!Step(w, cl, &cl->steps[mc->first + s], diag)) return false; }
        Put(w, L".\n");
    }
    for (int l = 0; l < cl->layerCount; l++) {
        bool head = false;
        for (int hold = 0; hold <= 1; hold++) {
            bool any = false;
            for (int i = 0; i < cl->chordCount; i++) {
                const ChordEntry *e = &cl->chords[i];
                if (e->layer != l || e->isHold != hold || !Live(cl, i)) continue;   // 죽은 줄은 옮기지 않는다
                if (!head && l > 0) { Put(w, L"layer "); Put(w, cl->layerNames[l]); Put(w, L".\n"); }
                head = true;
                Put(w, any ? L",\n" : (hold ? L"hold " : L"chord "));
                if (any) Put(w, hold ? L"     " : L"      ");
                any = true;
                // 글쇠 묶음
                wchar_t ks[40]; int n = 0; bool quote = false;
                for (int b = 0; b < 32; b++) if (e->mask & (1u << b)) {
                    if (!keyOf[b]) { Fail(diag, L"a chord on a key that is not declared"); return false; }
                    wchar_t c = keyOf[b];
                    if (c == L'_' || c == L'"' || c == L'\'' || c == L'\\' || c < L' ') quote = true;
                    ks[n++] = c;
                }
                ks[n] = 0;
                if (quote || ks[n - 1] == L'.' || ks[n - 1] == L',' || (n == 3 && !wcscmp(ks, L"rem"))) Quoted(w, ks);
                else { for (int i2 = 0; i2 < n; i2++) if (ks[i2] == L' ') ks[i2] = L'_'; Put(w, ks); }
                PutCh(w, L' ');
                if (!Action(w, cl, e, hangulEngine, diag)) return false;
            }
            if (any) Put(w, L".\n");
        }
        if (head && l > 0) Put(w, L"layer base.\n");
    }
    // 조합이 없는 층도 이름은 남긴다 (다른 층이 가리킬 수 있다) — .rke 는 가리키는 순간 만든다
    return true;
}

// ── 사전 자판 ─────────────────────────────────────────────────────────────────
static const wchar_t *ConvertKeyName(int vk) {
    switch (vk) {
        case VK_SPACE: return L"space";
        case VK_TAB: return L"tab";
        case VK_HANJA: return L"hanja";
        case 0x1C: return L"convert";
        case VK_F9: return L"f9";
    }
    return NULL;
}
static void Setting(W *w, const wchar_t *head, const wchar_t *v) {
    if (!v || !v[0]) return;
    Put(w, head); PutCh(w, L' '); Word(w, v); Put(w, L".\n");
}
static bool WriteSeq(W *w, const SeqLayout *sl, KlayDiag *diag) {
    Setting(w, L"dictionary", sl->dictFile);
    Setting(w, L"candidates", sl->candFile);
    if (sl->convertVk) {
        const wchar_t *n = ConvertKeyName(sl->convertVk);
        if (!n) { Fail(diag, L"a convert key with no name"); return false; }
        Setting(w, L"convertkey", n);
    }
    if (sl->onUnmatched == SEQ_UNMATCHED_CANCEL) Put(w, L"onunmatched cancel.\n");
    if (sl->zh) Setting(w, L"chinese", sl->zh == SEQ_ZH_TRADITIONAL ? L"traditional" : L"simplified");
    if (sl->ja) Put(w, L"japanese.\n");
    Setting(w, L"connection", sl->connFile);
    Setting(w, L"tones", sl->toneFile);
    for (int i = 0; i < sl->nScheme; i++) {
        Put(w, i ? L",\n       " : L"scheme ");
        Word(w, sl->schemeName[i]); PutCh(w, L' '); Word(w, sl->schemeFile[i]);
        if (i == sl->nScheme - 1) Put(w, L".\n");
    }
    if (sl->chord) return WriteChordBody(w, (const ChordLayout *)sl->chord, true, diag);
    return true;
}

// ── 입구 ─────────────────────────────────────────────────────────────────────
bool Rke_Write(const LayoutConfig *lc, const KlayMeta *meta, wchar_t **out, KlayDiag *diag) {
    *out = NULL;
    W w = { 0 };
    Put(&w, L"rke 1.\n");
    Meta(&w, L"name", lc->name);
    Meta(&w, L"abbrev", lc->abbrev);
    if (meta) {
        Meta(&w, L"version", meta->version);
        Meta(&w, L"author", meta->author);
        Meta(&w, L"license", meta->license);
        Meta(&w, L"description", meta->description);
    }
    bool ok = false;
    switch (lc->type) {
        case LAYOUT_TYPE_PASSTHROUGH:
        case LAYOUT_TYPE_STATIC_MAP:
            Put(&w, L"engine none.\n");
            ok = WriteStatic(&w, lc);
            break;
        case LAYOUT_TYPE_HANGUL_CUSTOM:
            Put(&w, L"engine hangul.\n");
            ok = lc->pHangulLayout && WriteHangul(&w, (const HangulLayout *)lc->pHangulLayout, diag);
            break;
        case LAYOUT_TYPE_CHORD: {
            const ChordLayout *cl = (const ChordLayout *)lc->pChordLayout;
            Put(&w, L"engine none.\n");
            if (cl && !cl->v3) Put(&w, L"rem 옛 1·2판 조합 자판을 옮겼다 — .rke 는 3판 판정(chordterm·holdterm)을 쓴다.\n");
            ok = cl && WriteChordBody(&w, cl, false, diag);
            break; }
        case LAYOUT_TYPE_SEQUENCE:
            Put(&w, L"engine dict.\n");
            ok = lc->pSeqLayout && WriteSeq(&w, (const SeqLayout *)lc->pSeqLayout, diag);
            break;
        default:
            Fail(diag, L"this layout kind");
            break;
    }
    if (!ok || w.bad) { free(w.p); return false; }
    *out = w.p;
    return true;
}

// ── 같은 자판인가 (비트 번호와 무관하게) ─────────────────────────────────────────
static bool SameText(const ChordLayout *a, unsigned short x, const ChordLayout *b, unsigned short y) {
    return !wcscmp(ChordLayout_Text(a, x), ChordLayout_Text(b, y));
}
// 조합 하나의 글쇠를 글자 집합(ASCII 128 비트)으로
static void KeySetOf(const ChordLayout *cl, unsigned mask, unsigned char set[16]) {
    memset(set, 0, 16);
    for (int k = 0; k < 128; k++) if (cl->keyBit[k] >= 0 && (mask & (1u << cl->keyBit[k]))) set[k >> 3] |= (unsigned char)(1u << (k & 7));
}
static int LayerByName(const ChordLayout *cl, const wchar_t *n) {
    for (int i = 0; i < cl->layerCount; i++) if (!wcscmp(cl->layerNames[i], n)) return i;
    return -1;
}
static bool SameEntry(const ChordLayout *a, const ChordEntry *x, const ChordLayout *b, const ChordEntry *y) {
    if (x->act != y->act || x->isHold != y->isHold || x->vk != y->vk || x->mod != y->mod || x->keyExt != y->keyExt ||
        x->p1 != y->p1 || x->p2 != y->p2) return false;
    if ((x->act == CA_LAYER_ONESHOT || x->act == CA_MOD_ONESHOT) && x->isHold && x->holdOneshot != y->holdOneshot) return false;
    if (x->act == CA_PTR_MOVE || x->act == CA_PTR_WHEEL) {
        int dx = x->prof < 0 ? (x->act == CA_PTR_WHEEL ? CPROF_SCROLL : CPROF_NORMAL) : x->prof;
        int dy = y->prof < 0 ? (y->act == CA_PTR_WHEEL ? CPROF_SCROLL : CPROF_NORMAL) : y->prof;
        if (dx != dy) return false;
    }
    if ((x->act == CA_TEXT || x->act == CA_SYMBOL) && !SameText(a, x->text, b, y->text)) return false;
    if (x->act == CA_LAYER_ONESHOT || x->act == CA_LAYER_TOGGLE || x->act == CA_LAYER_SWITCH || x->act == CA_RESET)
        if (wcscmp(a->layerNames[x->targetLayer], b->layerNames[y->targetLayer])) return false;
    if (x->act == CA_MACRO && wcscmp(a->macros[x->p1].name, b->macros[y->p1].name)) return false;
    return true;
}
static bool SameChord(const ChordLayout *a, const ChordLayout *b) {
    if (!a || !b) return a == b;
    if (a->macroCount != b->macroCount || a->stepCount != b->stepCount ||
        a->comboTermMs != b->comboTermMs || a->holdTermMs != b->holdTermMs || a->holdPolicy != b->holdPolicy) return false;
    for (int k = 0; k < 128; k++) if ((a->keyBit[k] >= 0) != (b->keyBit[k] >= 0)) return false;
    int liveA = 0, liveB = 0;
    for (int i = 0; i < b->chordCount; i++) liveB += Live(b, i);
    for (int i = 0; i < a->chordCount; i++) {
        if (!Live(a, i)) continue;
        liveA++;
        const ChordEntry *x = &a->chords[i];
        unsigned char sx[16]; KeySetOf(a, x->mask, sx);
        int lb = LayerByName(b, a->layerNames[x->layer]);
        if (lb < 0) return false;
        bool found = false;
        for (int j = b->layerFirst[lb]; j < b->layerFirst[lb + 1] && !found; j++) {
            const ChordEntry *y = &b->chords[j];
            if (y->isHold != x->isHold || !Live(b, j)) continue;
            unsigned char sy[16]; KeySetOf(b, y->mask, sy);
            if (memcmp(sx, sy, 16)) continue;
            found = SameEntry(a, x, b, y);
            if (!found) return false;          // 같은 글쇠·같은 층·같은 tap/hold 는 하나뿐이다
        }
        if (!found) return false;
    }
    if (liveA != liveB) return false;
    for (int m = 0; m < a->macroCount; m++) {
        const ChordMacro *ma = &a->macros[m], *mb = &b->macros[m];
        if (wcscmp(ma->name, mb->name) || ma->count != mb->count) return false;
        for (int s = 0; s < ma->count; s++) {
            const ChordMacroStep *x = &a->steps[ma->first + s], *y = &b->steps[mb->first + s];
            if (x->kind != y->kind || x->vk != y->vk || x->mod != y->mod || x->p1 != y->p1 || x->p2 != y->p2) return false;
            if (x->kind == MS_PTR) {
                int dx = x->prof < 0 ? (x->vk == CA_PTR_WHEEL ? CPROF_SCROLL : CPROF_NORMAL) : x->prof;
                int dy = y->prof < 0 ? (y->vk == CA_PTR_WHEEL ? CPROF_SCROLL : CPROF_NORMAL) : y->prof;
                if (dx != dy) return false;
            }
            if (x->kind == MS_TEXT && !SameText(a, x->text, b, y->text)) return false;
        }
    }
    return true;
}
bool Rke_SameLayout(const LayoutConfig *a, const LayoutConfig *b) {
    LayoutType ta = a->type == LAYOUT_TYPE_PASSTHROUGH ? LAYOUT_TYPE_STATIC_MAP : a->type;
    LayoutType tb = b->type == LAYOUT_TYPE_PASSTHROUGH ? LAYOUT_TYPE_STATIC_MAP : b->type;
    if (ta != tb || wcscmp(a->name ? a->name : L"", b->name ? b->name : L"") || (a->abbrev[0] && wcscmp(a->abbrev, b->abbrev))) return false;   // 비어 있으면 읽기가 이름에서 만든다
    if (memcmp(a->charMap, b->charMap, sizeof a->charMap)) return false;
    if (ta == LAYOUT_TYPE_HANGUL_CUSTOM) {
        const HangulLayout *x = a->pHangulLayout, *y = b->pHangulLayout;
        if (!x || !y) return false;
        if (x->moachigi != y->moachigi || x->composition != y->composition ||
            x->combineCount != y->combineCount || x->guardedCount != y->guardedCount) return false;
        for (int k = 0; k < 128; k++)
            if (x->keymap[k].type != y->keymap[k].type || x->keymap[k].index != y->keymap[k].index || x->chars[k] != y->chars[k]) return false;
        for (int i = 0; i < x->combineCount; i++) {
            const HangulCombine *p = &x->combines[i], *q = &y->combines[i];
            if (p->type != q->type || p->a != q->a || p->b != q->b || p->result != q->result) return false;
        }
        for (int i = 0; i < x->guardedCount; i++) {   // 차례가 곧 우선순위다
            const HangulGuarded *p = &x->guarded[i], *q = &y->guarded[i];
            if (p->key != q->key || p->len != q->len || memcmp(p->code, q->code, p->len) ||
                p->r.type != q->r.type || p->r.index != q->r.index) return false;
        }
        return SameChord(x->chord, y->chord);
    }
    if (ta == LAYOUT_TYPE_CHORD) return SameChord(a->pChordLayout, b->pChordLayout);
    if (ta == LAYOUT_TYPE_SEQUENCE) {
        const SeqLayout *x = a->pSeqLayout, *y = b->pSeqLayout;
        if (!x || !y) return false;
        if (wcscmp(x->dictFile, y->dictFile) || wcscmp(x->candFile, y->candFile) || x->convertVk != y->convertVk ||
            x->onUnmatched != y->onUnmatched || x->zh != y->zh || x->ja != y->ja || wcscmp(x->connFile, y->connFile) ||
            wcscmp(x->toneFile, y->toneFile) || x->nScheme != y->nScheme) return false;
        for (int i = 0; i < x->nScheme; i++)
            if (wcscmp(x->schemeName[i], y->schemeName[i]) || wcscmp(x->schemeFile[i], y->schemeFile[i])) return false;
        return SameChord(x->chord, y->chord);
    }
    return ta == LAYOUT_TYPE_STATIC_MAP;
}

bool Rke_WriteBuiltin(const wchar_t *name, wchar_t **out, wchar_t *why, size_t whyCch) {
    *out = NULL;
    LayoutConfig lc; HangulLayout *hl = (HangulLayout *)calloc(1, sizeof *hl);
    if (!hl) return false;
    KlayDiag d; KlayDiag_Init(&d);
    bool ok = Klay_BuiltinTables(name, &lc, hl, why, whyCch) && Rke_Write(&lc, NULL, out, &d);
    if (!ok && why && whyCch && !why[0]) lstrcpynW(why, d.count ? d.items[0].message : L"cannot write the layout", (int)whyCch);
    free(hl);
    return ok;
}
