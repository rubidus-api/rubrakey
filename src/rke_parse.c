// rke_parse.c — .rke 자판 원본을 폼 트리로 (RFC-0026).
//   한 번 훑는다: 어휘(낱말·구두점) → 문장마다 바로 폼. 되돌아가지 않고 중간 글월을 만들지 않는다.
//   폼의 모양은 lowlay_check 가 아는 것과 같다 — 그래서 표를 만드는 길과 뜻은 하나뿐이다.
#include "rke_parse.h"
#include "chord_layout.h"   // CL_MAX_LAYERS · CL_MAX_CHORDS
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef enum { RT_WORD = 0, RT_QUOTED, RT_COMMA, RT_DOT } RkeKind;
typedef struct {
    RkeKind kind;
    int line, col;
    const wchar_t *s;   // 낱말 글자 (따옴표 낱말은 푼 글자) — 파서 버퍼 안
    int len;
} RTok;

typedef struct {
    RTok *v; int n, cap;
    wchar_t *buf; size_t bufLen, bufCap;   // 낱말 글자를 담는 한 덩이 (따옴표를 푼 것까지)
    KlayDiag *diag;
    bool bad;
} RLex;

static void LexErr(RLex *x, int line, int col, const wchar_t *code, const wchar_t *msg, const wchar_t *help) {
    KlayDiag_Add(x->diag, KLAY_SEV_ERROR, line, col, code, msg, help);
    x->bad = true;
}

static bool IsSpace(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r' || c == 0xFEFF; }

static bool PushTok(RLex *x, RkeKind k, int line, int col, size_t off, int len) {
    if (x->n >= RKE_TOK_MAX) { LexErr(x, line, col, L"E-RKE-LIMIT", L"too many words in this file", NULL); return false; }
    if (x->n == x->cap) {
        int nc = x->cap ? x->cap * 2 : 256;
        RTok *nv = (RTok*)realloc(x->v, (size_t)nc * sizeof *nv);
        if (!nv) { LexErr(x, line, col, L"E-RKE-MEMORY", L"out of memory", NULL); return false; }
        x->v = nv; x->cap = nc;
    }
    // s 는 버퍼가 다 찬 뒤에 고친다 (버퍼가 자라며 옮겨 가므로 지금은 자리만 적는다)
    x->v[x->n++] = (RTok){ k, line, col, (const wchar_t*)(uintptr_t)off, len };
    return true;
}

static bool PutCh(RLex *x, wchar_t c) {
    if (x->bufLen + 1 >= x->bufCap) {
        size_t nc = x->bufCap ? x->bufCap * 2 : 4096;
        wchar_t *nb = (wchar_t*)realloc(x->buf, nc * sizeof *nb);
        if (!nb) return false;
        x->buf = nb; x->bufCap = nc;
    }
    x->buf[x->bufLen++] = c;
    return true;
}

static int HexVal(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

static bool PutCodePoint(RLex *x, unsigned long cp) {
    if (sizeof(wchar_t) == 2 && cp >= 0x10000) {
        cp -= 0x10000;
        return PutCh(x, (wchar_t)(0xD800 + (cp >> 10))) && PutCh(x, (wchar_t)(0xDC00 + (cp & 0x3FF)));
    }
    return PutCh(x, (wchar_t)cp);
}

static bool Lex(RLex *x, const wchar_t *src) {
    int line = 1;
    const wchar_t *lineStart = src;
    const wchar_t *p = src;
    while (*p) {
        if (*p == L'\n') { p++; line++; lineStart = p; continue; }
        if (IsSpace(*p)) { p++; continue; }
        const int col = (int)(p - lineStart) + 1;
        if (*p == L'"' || *p == L'\'') {                    // 따옴표 낱말 — 두 따옴표는 같다
            const wchar_t q = *p++;
            size_t off = x->bufLen;
            int len = 0;
            for (;;) {
                wchar_t c = *p;
                if (c == 0 || c == L'\n') { LexErr(x, line, col, L"E-RKE-QUOTE", L"this quote is not closed on its line", NULL); return false; }
                if (c == q) { p++; break; }
                unsigned long cp;
                if (c == L'\\') {
                    wchar_t e = p[1];
                    if (e == L'\\' || e == L'"' || e == L'\'') { cp = e; p += 2; }
                    else if (e == L'n') { cp = L'\n'; p += 2; }
                    else if (e == L't') { cp = L'\t'; p += 2; }
                    else if (e == L'u' && p[2] == L'{') {
                        const wchar_t *h = p + 3; cp = 0; int d = 0, v;
                        while (d < 7 && (v = HexVal(*h)) >= 0) { cp = cp * 16 + (unsigned long)v; h++; d++; }
                        if (!d || *h != L'}') { LexErr(x, line, col, L"E-RKE-ESCAPE", L"write \\u{hex}", NULL); return false; }
                        p = h + 1;
                    } else { LexErr(x, line, col, L"E-RKE-ESCAPE", L"unknown escape", L"\\\\ \\\" \\' \\n \\t \\u{hex}"); return false; }
                    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { LexErr(x, line, col, L"E-RKE-ESCAPE", L"not a character", NULL); return false; }
                } else { cp = (unsigned long)c; p++; }
                if (!PutCodePoint(x, cp)) { LexErr(x, line, col, L"E-RKE-MEMORY", L"out of memory", NULL); return false; }
                if (++len > RKE_WORD_MAX) { LexErr(x, line, col, L"E-RKE-LIMIT", L"this quoted word is too long", NULL); return false; }
            }
            if (!PutCh(x, 0) || !PushTok(x, RT_QUOTED, line, col, off, (int)(x->bufLen - 1 - off))) return false;
            // 닫는 따옴표 바로 뒤의 점·쉼표는 구두점이다
            continue;
        }
        // 맨 낱말 — 빈칸까지
        const wchar_t *s = p;
        while (*p && !IsSpace(*p)) p++;
        int len = (int)(p - s);
        // `rem` 은 줄 끝까지 주석
        if (len == 3 && !wcsncmp(s, L"rem", 3)) { while (*p && *p != L'\n') p++; continue; }
        // 끝의 점·쉼표 하나는 구두점이다. 홀로 선 점·쉼표도.
        RkeKind tail = RT_WORD;
        if (len >= 1 && (s[len - 1] == L'.' || s[len - 1] == L',')) { tail = s[len - 1] == L'.' ? RT_DOT : RT_COMMA; len--; }
        if (len > 0) {
            bool allPunct = true;
            for (int i = 0; i < len; i++) if (s[i] != L'.' && s[i] != L',') { allPunct = false; break; }
            if (allPunct) { LexErr(x, line, col, L"E-RKE-QUOTE", L"a dot or comma used as a key or a value must be quoted", L"write \".\" or \",\""); return false; }
            if (len > RKE_WORD_MAX) { LexErr(x, line, col, L"E-RKE-LIMIT", L"this word is too long", NULL); return false; }
            size_t off = x->bufLen;
            for (int i = 0; i < len; i++) if (!PutCh(x, s[i])) { LexErr(x, line, col, L"E-RKE-MEMORY", L"out of memory", NULL); return false; }
            if (!PutCh(x, 0) || !PushTok(x, RT_WORD, line, col, off, len)) return false;
        }
        if (tail != RT_WORD && !PushTok(x, tail, line, col + len, 0, 0)) return false;
    }
    for (int i = 0; i < x->n; i++)
        x->v[i].s = (x->v[i].kind == RT_WORD || x->v[i].kind == RT_QUOTED) ? x->buf + (uintptr_t)x->v[i].s : L"";
    return !x->bad;
}

// ── 폼 만들기 ────────────────────────────────────────────────────────────────
typedef struct {
    LowTree *t;
    KlayDiag *diag;
    bool bad;
    bool hangul;                  // engine hangul — 동사 없는 글자 동작은 symbol
    LowItem **bareActs; int nBare, capBare;   // 동사 없이 적은 글자 동작의 동사 자리 (엔진을 다 읽은 뒤 정한다)
    LowForm *layerForm[64]; wchar_t layerName[64][LOW_NAME_MAX]; int nLayers;
    int cur[64]; int nCur;        // 지금 문장이 들어갈 층들 (-1 = 맨 위)
    int nChordForms;              // 만든 조합 폼 수 — 여러 층에 퍼뜨려도 엔진 상한을 넘기 전에 멈춘다
} PB;

static void PErr(PB *b, const RTok *t, const wchar_t *code, const wchar_t *msg, const wchar_t *help) {
    KlayDiag_Add(b->diag, KLAY_SEV_ERROR, t ? t->line : 0, t ? t->col : 0, code, msg, help);
    b->bad = true;
}

static LowForm *NewForm(const RTok *at) {
    LowForm *f = (LowForm*)calloc(1, sizeof *f);
    if (f && at) { f->line = at->line; f->col = at->col; }
    return f;
}
static void DropForm(LowForm *f) {
    if (!f) return;
    for (int i = 0; i < f->nItems; i++) if (f->items[i].kind == LOW_ITEM_FORM) DropForm(f->items[i].form);
    free(f->items);
    for (int i = 0; i < f->nKids; i++) DropForm(f->kids[i]);
    free(f->kids);
    free(f);
}
static LowItem *AddItem(LowForm *f, LowItem it) {
    LowItem *nv = (LowItem*)realloc(f->items, (size_t)(f->nItems + 1) * sizeof *nv);
    if (!nv) return NULL;
    f->items = nv;
    f->items[f->nItems] = it;
    return &f->items[f->nItems++];
}
static bool AddKid(LowForm *f, LowForm *k) {
    LowForm **nv = (LowForm**)realloc(f->kids, (size_t)(f->nKids + 1) * sizeof *nv);
    if (!nv) return false;
    f->kids = nv;
    f->kids[f->nKids++] = k;
    return true;
}
static bool AddTop(PB *b, LowForm *f) {
    LowForm **nv = (LowForm**)realloc(b->t->forms, (size_t)(b->t->n + 1) * sizeof *nv);
    if (!nv) { DropForm(f); return false; }
    b->t->forms = nv;
    b->t->forms[b->t->n++] = f;
    return true;
}

static LowTok TokAt(const RTok *at) { LowTok k; memset(&k, 0, sizeof k); if (at) { k.line = at->line; k.col = at->col; } return k; }

static bool Name(LowForm *f, const RTok *at, const wchar_t *w) {
    LowTok k = TokAt(at);
    k.kind = LOW_NAME;
    size_t n = wcslen(w);
    if (n >= LOW_NAME_MAX) return false;
    memcpy(k.name, w, (n + 1) * sizeof(wchar_t));
    return AddItem(f, (LowItem){ LOW_ITEM_TOK, k, NULL }) != NULL;
}
static bool Int(LowForm *f, const RTok *at, long long v) {
    LowTok k = TokAt(at);
    k.kind = LOW_INT; k.num = v;
    return AddItem(f, (LowItem){ LOW_ITEM_TOK, k, NULL }) != NULL;
}
// 글월 리터럴 — 글자는 트리의 토큰 배열이 갖는다 (LowTree_Free 가 푼다)
static bool Str(PB *b, LowForm *f, const RTok *at, const wchar_t *s, int len) {
    LowTokens *tk = &b->t->toks;
    if (tk->n == tk->cap) {
        int nc = tk->cap ? tk->cap * 2 : 256;
        LowTok *nv = (LowTok*)realloc(tk->v, (size_t)nc * sizeof *nv);
        if (!nv) return false;
        tk->v = nv; tk->cap = nc;
    }
    LowTok k = TokAt(at);
    k.kind = LOW_STR;
    k.str = (wchar_t*)malloc((size_t)(len + 1) * sizeof(wchar_t));
    if (!k.str) return false;
    memcpy(k.str, s, (size_t)len * sizeof(wchar_t));
    k.str[len] = 0;
    k.strLen = len;
    tk->v[tk->n++] = k;
    return AddItem(f, (LowItem){ LOW_ITEM_TOK, k, NULL }) != NULL;
}
static LowForm *Sub(LowForm *f, const RTok *at) {   // 인자 자리의 하위 폼 (v4 의 괄호)
    LowForm *s = NewForm(at);
    if (!s) return NULL;
    if (!AddItem(f, (LowItem){ LOW_ITEM_FORM, TokAt(at), s })) { DropForm(s); return NULL; }
    return s;
}

// ── 낱말 읽기 ────────────────────────────────────────────────────────────────
static bool Is(const RTok *t, const wchar_t *w) { return t && t->kind == RT_WORD && !wcscmp(t->s, w); }
static bool IsIdent(const RTok *t) {
    if (!t || t->kind != RT_WORD || t->len == 0 || t->len >= LOW_NAME_MAX) return false;
    wchar_t c = t->s[0];
    if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_')) return false;
    for (int i = 1; i < t->len; i++) {
        c = t->s[i];
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_')) return false;
    }
    return true;
}
static bool IsNum(const RTok *t, long long *v) {
    if (!t || t->kind != RT_WORD || t->len == 0) return false;
    const wchar_t *s = t->s; bool neg = false;
    if (*s == L'-') { neg = true; s++; }
    if (!*s) return false;
    long long r = 0;
    if (s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        s += 2; if (!*s) return false;
        for (; *s; s++) { int h = HexVal(*s); if (h < 0 || r > 0x7FFFFFFF) return false; r = r * 16 + h; }
    } else {
        for (; *s; s++) { if (*s < L'0' || *s > L'9' || r > 0x7FFFFFFF) return false; r = r * 10 + (*s - L'0'); }
    }
    *v = neg ? -r : r;
    return true;
}
// 동작 인자 하나: 숫자 → 수, 이름꼴 → 이름, 그 밖(따옴표·기호) → 글월
static bool Arg(PB *b, LowForm *f, const RTok *t) {
    long long v;
    if (t->kind == RT_WORD && IsNum(t, &v)) return Int(f, t, v);
    if (IsIdent(t)) return Name(f, t, t->s);
    return Str(b, f, t, t->s, t->len);
}

// 코드 포인트 수 (UTF-16 대리쌍은 하나로)
static int CpCount(const wchar_t *s, int len) {
    int n = 0;
    for (int i = 0; i < len; i++, n++)
        if (sizeof(wchar_t) == 2 && s[i] >= 0xD800 && s[i] <= 0xDBFF && i + 1 < len && s[i+1] >= 0xDC00 && s[i+1] <= 0xDFFF) i++;
    return n;
}
static int CpNext(const wchar_t *s, int len, int i) {
    if (sizeof(wchar_t) == 2 && s[i] >= 0xD800 && s[i] <= 0xDBFF && i + 1 < len && s[i+1] >= 0xDC00 && s[i+1] <= 0xDFFF) return i + 2;
    return i + 1;
}

// 조합 글쇠 묶음: 맨 낱말이면 `_` 는 스페이스 바, 따옴표 낱말은 글자 그대로
static bool KeySet(PB *b, LowForm *f, const RTok *t) {
    if (t->kind == RT_QUOTED) return Str(b, f, t, t->s, t->len);
    wchar_t tmp[RKE_WORD_MAX + 1];
    for (int i = 0; i < t->len; i++) tmp[i] = t->s[i] == L'_' ? L' ' : t->s[i];
    return Str(b, f, t, tmp, t->len);
}

// ── 문장 ─────────────────────────────────────────────────────────────────────
typedef struct { const RTok *v; int n; } Span;   // 문장 하나 (닫는 점 제외)

static bool Joined(PB *b, LowForm *f, Span s, int from, int to) {   // 남은 낱말을 빈칸 하나로 이은 글월
    wchar_t tmp[RKE_WORD_MAX + 1]; int n = 0;
    for (int i = from; i < to; i++) {
        const RTok *t = &s.v[i];
        if (t->kind == RT_COMMA) { if (n + 1 > RKE_WORD_MAX) return false; tmp[n++] = L','; continue; }
        if (i > from) { if (n + 1 > RKE_WORD_MAX) return false; tmp[n++] = L' '; }
        if (n + t->len > RKE_WORD_MAX) return false;
        memcpy(tmp + n, t->s, (size_t)t->len * sizeof(wchar_t));
        n += t->len;
    }
    return Str(b, f, &s.v[from], tmp, n);
}

static const wchar_t *const kVerbs[] = {
    L"text", L"symbol", L"key", L"mod", L"layer", L"oneshot", L"sticky", L"momentary", L"toggle", L"switch",
    L"pointer", L"mouse", L"macro", L"cancel", L"reset", L"wait", L"with", L"endwith", NULL };
static bool IsVerb(const RTok *t) {
    if (!t || t->kind != RT_WORD) return false;
    for (int i = 0; kVerbs[i]; i++) if (!wcscmp(t->s, kVerbs[i])) return true;
    return false;
}

// `move up 16 right 4` 또는 `move 16 -4` → dx dy. 화면 좌표라 move 는 아래가 +, wheel 은 위가 + 다.
static bool Vector(PB *b, const RTok *v, int n, bool wheel, long long *dx, long long *dy) {
    long long a, c;
    *dx = 0; *dy = 0;
    if (n == 2 && IsNum(&v[0], &a) && IsNum(&v[1], &c)) { *dx = a; *dy = c; return true; }
    if (n == 0 || n % 2) return false;
    for (int i = 0; i < n; i += 2) {
        long long m;
        if (!IsNum(&v[i + 1], &m) || m < 0) return false;
        if (Is(&v[i], L"up")) *dy += wheel ? m : -m;
        else if (Is(&v[i], L"down")) *dy += wheel ? -m : m;
        else if (Is(&v[i], L"left")) *dx -= m;
        else if (Is(&v[i], L"right")) *dx += m;
        else return false;
    }
    (void)b;
    return true;
}

// 동작 하나를 폼 f 끝에 붙인다 — v4 의 `be` 다음 모양 그대로
static bool Action(PB *b, LowForm *f, const RTok *v, int n) {
    if (n <= 0) return false;
    const RTok *verb = &v[0];
    if (n == 1 && !IsVerb(verb)) {                          // 동사 없는 글자: symbol(한글) 또는 text
        if (!Name(f, verb, L"text")) return false;
        if (b->nBare == b->capBare) {
            int nc = b->capBare ? b->capBare * 2 : 64;
            LowItem **nv = (LowItem**)realloc(b->bareActs, (size_t)nc * sizeof *nv);
            if (!nv) return false;
            b->bareActs = nv; b->capBare = nc;
        }
        // 항목 배열은 더 자라지 않는다(이 폼의 마지막 항목은 아래 글월 하나뿐) — 자리를 기억해 두면 된다.
        if (!Str(b, f, verb, verb->s, verb->len)) return false;
        b->bareActs[b->nBare++] = &f->items[f->nItems - 2];
        return true;
    }
    if (!IsVerb(verb)) return false;
    const wchar_t *w = verb->s;
    if (!wcscmp(w, L"text") || !wcscmp(w, L"symbol")) {
        if (n != 2) return false;
        return Name(f, verb, w) && Str(b, f, &v[1], v[1].s, v[1].len);
    }
    if (!wcscmp(w, L"cancel") || !wcscmp(w, L"endwith")) return n == 1 && Name(f, verb, w);
    if (!wcscmp(w, L"macro") || !wcscmp(w, L"mod") || !wcscmp(w, L"layer")) return n == 2 && IsIdent(&v[1]) && Name(f, verb, w) && Name(f, &v[1], v[1].s);
    if (!wcscmp(w, L"wait")) { long long ms; return n == 2 && IsNum(&v[1], &ms) && Name(f, verb, w) && Int(f, &v[1], ms); }
    if (!wcscmp(w, L"key")) {
        if (n < 2 || !Name(f, verb, w) || !Arg(b, f, &v[1])) return false;
        if (n > 2) {
            LowForm *m = Sub(f, &v[2]);
            if (!m || !Name(m, &v[2], L"mods")) return false;
            for (int i = 2; i < n; i++) if (!IsIdent(&v[i]) || !Name(m, &v[i], v[i].s)) return false;
        }
        return true;
    }
    if (!wcscmp(w, L"with")) {                                // 매크로: with ctrl shift → with (mods ctrl shift)
        if (n < 2 || !Name(f, verb, w)) return false;
        LowForm *m = Sub(f, &v[1]);
        if (!m || !Name(m, &v[1], L"mods")) return false;
        for (int i = 1; i < n; i++) if (!IsIdent(&v[i]) || !Name(m, &v[i], v[i].s)) return false;
        return true;
    }
    if (!wcscmp(w, L"oneshot") || !wcscmp(w, L"sticky")) {   // oneshot shift · oneshot mod shift · oneshot layer x
        int at = 1;
        const wchar_t *kind = L"mod";
        if (n == 3 && (Is(&v[1], L"mod") || Is(&v[1], L"layer"))) { kind = v[1].s; at = 2; }
        if (at + 1 != n || !IsIdent(&v[at])) return false;
        LowForm *s;
        return Name(f, verb, L"oneshot") && (s = Sub(f, &v[at])) && Name(s, &v[at], kind) && Name(s, &v[at], v[at].s);
    }
    if (!wcscmp(w, L"reset")) {                              // reset · reset x · reset layer x — 걸린 것을 다 풀고 그 층으로 (없으면 base)
        int at = (n == 3 && Is(&v[1], L"layer")) ? 2 : 1;
        if (n > 3 || (n > 1 && (at + 1 != n || !IsIdent(&v[at])))) return false;
        const RTok *lt = n > 1 ? &v[at] : verb;
        LowForm *s;
        return Name(f, verb, w) && (s = Sub(f, lt)) && Name(s, lt, L"layer") && Name(s, lt, n > 1 ? v[at].s : L"base");
    }
    if (!wcscmp(w, L"momentary") || !wcscmp(w, L"toggle") || !wcscmp(w, L"switch")) {   // 층 이름 (layer 는 써도 되고 빼도 된다)
        int at = (n == 3 && Is(&v[1], L"layer")) ? 2 : 1;
        if (at + 1 != n || !IsIdent(&v[at])) return false;
        LowForm *s;
        return Name(f, verb, w) && (s = Sub(f, &v[at])) && Name(s, &v[at], L"layer") && Name(s, &v[at], v[at].s);
    }
    if (!wcscmp(w, L"pointer")) {
        if (n < 2 || !Name(f, verb, w)) return false;
        int end = n;
        for (int i = 2; i < n; i++) if (Is(&v[i], L"profile")) { end = i; break; }
        const RTok *sub = &v[1];
        LowForm *s = Sub(f, sub);
        if (!s || !IsIdent(sub) || !Name(s, sub, sub->s)) return false;
        if (Is(sub, L"move") || Is(sub, L"wheel")) {
            long long dx, dy;
            if (!Vector(b, &v[2], end - 2, Is(sub, L"wheel"), &dx, &dy)) return false;
            if (!Int(s, sub, dx) || !Int(s, sub, dy)) return false;
        } else {
            for (int i = 2; i < end; i++) if (!Arg(b, s, &v[i])) return false;
        }
        if (end < n) {
            if (end + 2 != n || !IsIdent(&v[end + 1])) return false;
            LowForm *p = Sub(f, &v[end]);
            if (!p || !Name(p, &v[end], L"profile") || !Name(p, &v[end + 1], v[end + 1].s)) return false;
        }
        return true;
    }
    if (!wcscmp(w, L"mouse")) {
        if (!Name(f, verb, w)) return false;
        for (int i = 1; i < n; i++) if (!Arg(b, f, &v[i])) return false;
        return true;
    }
    return false;
}

static int LayerIndex(PB *b, const RTok *t) {
    for (int i = 0; i < b->nLayers; i++) if (!wcscmp(b->layerName[i], t->s)) return i;
    if (b->nLayers >= CL_MAX_LAYERS - 1) return -2;          // 0 번은 base
    LowForm *f = NewForm(t);
    if (!f || !Name(f, t, L"layer") || !Name(f, t, t->s)) { DropForm(f); return -2; }
    f->block = true;
    if (!AddTop(b, f)) return -2;
    int i = b->nLayers++;
    b->layerForm[i] = f;
    wcsncpy(b->layerName[i], t->s, LOW_NAME_MAX - 1);
    b->layerName[i][LOW_NAME_MAX - 1] = 0;
    return i;
}

// 조합 한 줄을 지금 층들 모두에 넣는다
static bool ChordLine(PB *b, const wchar_t *head, Span s, int from, int to) {
    if (to - from < 2) { PErr(b, &s.v[from < s.n ? from : s.n - 1], L"E-RKE-SHAPE", L"write: chord <keys> <action>", NULL); return false; }
    for (int c = 0; c < b->nCur; c++) {
        if (++b->nChordForms > CL_MAX_CHORDS) { PErr(b, &s.v[from], L"E-RKE-LIMIT", L"too many chords", NULL); return false; }
        LowForm *f = NewForm(&s.v[from]);
        if (!f || !Name(f, &s.v[from], head) || !KeySet(b, f, &s.v[from]) || !Name(f, &s.v[from], L"be") ||
            !Action(b, f, &s.v[from + 1], to - from - 1)) {
            DropForm(f);
            PErr(b, &s.v[from + 1], L"E-RKE-ACTION", L"this action cannot be read",
                 L"text, symbol, key, mod, layer, oneshot, momentary, toggle, switch, reset, pointer, mouse, macro, cancel");
            return false;
        }
        bool ok = b->cur[c] < 0 ? AddTop(b, f) : AddKid(b->layerForm[b->cur[c]], f);
        if (!ok) { if (b->cur[c] >= 0) DropForm(f); return false; }
    }
    return true;
}

static bool MapStatement(PB *b, Span s) {
    const RTok *head = &s.v[0];
    LowForm *m = NewForm(head);
    if (!m || !Name(m, head, L"map") || !Name(m, head, head->s)) { DropForm(m); return false; }
    m->block = true;
    int i = 1;
    if (i < s.n && Is(&s.v[i], L"when")) {                       // 조건은 첫 쉼표까지
        if (!Name(m, &s.v[i], L"when")) { DropForm(m); return false; }
        i++;
        int start = i;
        while (i < s.n && s.v[i].kind != RT_COMMA) {
            long long v;
            if (IsNum(&s.v[i], &v)) { if (!Int(m, &s.v[i], v)) { DropForm(m); return false; } }
            else if (IsIdent(&s.v[i])) { if (!Name(m, &s.v[i], s.v[i].s)) { DropForm(m); return false; } }
            else { PErr(b, &s.v[i], L"E-RKE-GUARD", L"a guard is made of names and numbers", NULL); DropForm(m); return false; }
            i++;
        }
        if (i == start) { PErr(b, head, L"E-RKE-GUARD", L"'when' needs a guard", NULL); DropForm(m); return false; }
    }
    // 글쇠 낱말 · 값 낱말의 짝 (쉼표는 건너뛴다)
    const RTok *pend = NULL;
    for (; i < s.n; i++) {
        const RTok *t = &s.v[i];
        if (t->kind == RT_COMMA) { if (pend) { PErr(b, pend, L"E-RKE-PAIR", L"this key has no value", NULL); DropForm(m); return false; } continue; }
        if (!pend) { pend = t; continue; }
        const RTok *k = pend; pend = NULL;
        int kc = CpCount(k->s, k->len), vc = CpCount(t->s, t->len);
        if (kc != vc) {                                           // 한 글쇠는 한 글자 — 남는 글자를 조용히 버리지 않는다
            PErr(b, k, L"E-RKE-ZIP", L"the key word and the value word must have the same number of characters", L"one key gives one character: jamo rs ㄱㄴ.");
            DropForm(m);
            return false;
        }
        for (int a = 0, c = 0; a < k->len; ) {
            int a2 = CpNext(k->s, k->len, a), c2 = CpNext(t->s, t->len, c);
            LowForm *e = NewForm(k);
            if (!e || !Str(b, e, k, k->s + a, a2 - a) || !Str(b, e, t, t->s + c, c2 - c) || !AddKid(m, e)) { DropForm(e); DropForm(m); return false; }
            a = a2; c = c2;
        }
    }
    if (pend) { PErr(b, pend, L"E-RKE-PAIR", L"this key has no value", NULL); DropForm(m); return false; }
    return AddTop(b, m);
}

static bool Statement(PB *b, Span s, bool first) {
    const RTok *h = &s.v[0];
    if (h->kind != RT_WORD) { PErr(b, h, L"E-RKE-HEAD", L"a statement starts with a word", NULL); return false; }
    const wchar_t *w = h->s;
    if (first != (bool)!wcscmp(w, L"rke")) {
        PErr(b, h, L"E-RKE-HEAD", first ? L"a .rke file starts with: rke 1." : L"rke comes once, first", NULL);
        return false;
    }
    long long num;
    if (!wcscmp(w, L"rke")) {
        if (s.n != 2 || !IsNum(&s.v[1], &num) || num != 1) { PErr(b, h, L"E-RKE-FORMAT", L"this RubraKey reads rke 1", NULL); return false; }
        LowForm *f = NewForm(h);
        return f && Name(f, h, L"layout") && Name(f, h, L"format") && Int(f, h, 4) && AddTop(b, f);
    }
    static const wchar_t *const kMeta[] = { L"name", L"abbrev", L"license", L"author", L"version", L"description", NULL };
    for (int i = 0; kMeta[i]; i++) if (!wcscmp(w, kMeta[i])) {
        LowForm *f = NewForm(h);
        if (s.n < 2) { PErr(b, h, L"E-RKE-SHAPE", L"this needs a value", NULL); DropForm(f); return false; }
        if (!f || !Name(f, h, L"layout") || !Name(f, h, w) || !Joined(b, f, s, 1, s.n)) { DropForm(f); PErr(b, h, L"E-RKE-LIMIT", L"this value is too long", NULL); return false; }
        return AddTop(b, f);
    }
    if (!wcscmp(w, L"engine") || !wcscmp(w, L"holdpolicy")) {
        if (s.n != 2 || !IsIdent(&s.v[1])) { PErr(b, h, L"E-RKE-SHAPE", L"this takes one word", NULL); return false; }
        // 동사 없는 글자 동작은 엔진(한글 오토마타·사전)으로 가는 symbol 이다
        if (!wcscmp(w, L"engine") && (!wcscmp(s.v[1].s, L"hangul") || !wcscmp(s.v[1].s, L"dict"))) b->hangul = true;
        LowForm *f = NewForm(h);
        return f && Name(f, h, w) && Name(f, &s.v[1], s.v[1].s) && AddTop(b, f);
    }
    // 사전 자판 (engine dict): 설정 하나에 낱말 하나 — scheme 은 이름·표 짝을 쉼표로 늘어놓는다
    if (!wcscmp(w, L"dictionary") || !wcscmp(w, L"candidates") || !wcscmp(w, L"convertkey") || !wcscmp(w, L"onunmatched")
        || !wcscmp(w, L"chinese") || !wcscmp(w, L"connection") || !wcscmp(w, L"tones")) {
        if (s.n != 2 || s.v[1].kind == RT_COMMA) { PErr(b, h, L"E-RKE-SHAPE", L"this takes one word", NULL); return false; }
        LowForm *f = NewForm(h);
        if (!f || !Name(f, h, w) || !Str(b, f, &s.v[1], s.v[1].s, s.v[1].len) || !AddTop(b, f)) { DropForm(f); return false; }
        return true;
    }
    if (!wcscmp(w, L"japanese")) {
        if (s.n != 1) { PErr(b, h, L"E-RKE-SHAPE", L"japanese takes nothing", NULL); return false; }
        LowForm *f = NewForm(h);
        return f && Name(f, h, w) && AddTop(b, f);
    }
    if (!wcscmp(w, L"scheme")) {                                  // scheme xiaohe a.jdb, ziranma b.jdb.
        int start = 1;
        for (int i = 1; i <= s.n; i++) {
            if (i < s.n && s.v[i].kind != RT_COMMA) continue;
            if (i - start != 2 || s.v[start].kind == RT_COMMA || s.v[start + 1].kind == RT_COMMA) {
                PErr(b, &s.v[start < s.n ? start : s.n - 1], L"E-RKE-SHAPE", L"write: scheme <name> <table.jdb>, <name> <table.jdb>.", NULL);
                return false;
            }
            LowForm *f = NewForm(&s.v[start]);
            if (!f || !Name(f, h, w) || !Str(b, f, &s.v[start], s.v[start].s, s.v[start].len) ||
                !Str(b, f, &s.v[start + 1], s.v[start + 1].s, s.v[start + 1].len) || !AddTop(b, f)) { DropForm(f); return false; }
            start = i + 1;
        }
        return true;
    }
    if (!wcscmp(w, L"chordterm") || !wcscmp(w, L"holdterm")) {
        if (s.n != 2 || !IsNum(&s.v[1], &num)) { PErr(b, h, L"E-RKE-SHAPE", L"this takes a number of milliseconds", NULL); return false; }
        LowForm *f = NewForm(h);
        return f && Name(f, h, w) && Int(f, &s.v[1], num) && AddTop(b, f);
    }
    if (!wcscmp(w, L"moachigi")) {
        if (s.n != 1) { PErr(b, h, L"E-RKE-SHAPE", L"moachigi takes nothing", NULL); return false; }
        LowForm *f = NewForm(h);
        return f && Name(f, h, w) && AddTop(b, f);
    }
    if (!wcscmp(w, L"guard")) {                                   // guard 이름 식 → guard 이름 be 식
        if (s.n < 3 || !IsIdent(&s.v[1])) { PErr(b, h, L"E-RKE-SHAPE", L"write: guard <name> <expression>.", NULL); return false; }
        LowForm *f = NewForm(h);
        if (!f || !Name(f, h, w) || !Name(f, &s.v[1], s.v[1].s) || !Name(f, h, L"be")) { DropForm(f); return false; }
        for (int i = 2; i < s.n; i++) {
            bool ok = IsNum(&s.v[i], &num) ? Int(f, &s.v[i], num) : IsIdent(&s.v[i]) ? Name(f, &s.v[i], s.v[i].s) : false;
            if (!ok) { PErr(b, &s.v[i], L"E-RKE-GUARD", L"a guard is made of names and numbers", NULL); DropForm(f); return false; }
        }
        return AddTop(b, f);
    }
    if (!wcscmp(w, L"keys")) {
        LowForm *f = NewForm(h);
        if (!f || !Name(f, h, w)) { DropForm(f); return false; }
        for (int i = 1; i < s.n; i++) {
            if (s.v[i].kind == RT_COMMA) continue;
            if (!KeySet(b, f, &s.v[i])) { DropForm(f); return false; }
        }
        return AddTop(b, f);
    }
    if (!wcscmp(w, L"jamo") || !wcscmp(w, L"cho") || !wcscmp(w, L"mid") || !wcscmp(w, L"jong") || !wcscmp(w, L"char"))
        return MapStatement(b, s);
    if (!wcscmp(w, L"combine")) {                                 // combine jong ㄱㅅㄳ ㄴㅈㄵ …
        if (s.n < 3 || !IsIdent(&s.v[1])) { PErr(b, h, L"E-RKE-SHAPE", L"write: combine jong ㄱㅅㄳ.", NULL); return false; }
        for (int i = 2; i < s.n; i++) {
            const RTok *t = &s.v[i];
            if (t->kind == RT_COMMA) continue;
            if (CpCount(t->s, t->len) != 3) { PErr(b, t, L"E-RKE-COMBINE", L"each word is three jamo: first, second, result", L"combine jong ㄱㅅㄳ."); return false; }
            int p1 = CpNext(t->s, t->len, 0), p2 = CpNext(t->s, t->len, p1);
            LowForm *f = NewForm(t);
            if (!f || !Name(f, h, w) || !Name(f, &s.v[1], s.v[1].s) || !Str(b, f, t, t->s, p1) || !Str(b, f, t, t->s + p1, p2 - p1) ||
                !Name(f, t, L"be") || !Str(b, f, t, t->s + p2, t->len - p2) || !AddTop(b, f)) { DropForm(f); return false; }
        }
        return true;
    }
    if (!wcscmp(w, L"layer")) {                                   // layer a b c. — 다음 layer 문장까지 이 층들
        if (s.n < 2) { PErr(b, h, L"E-RKE-SHAPE", L"write: layer <name> [<name> ...].", NULL); return false; }
        b->nCur = 0;
        for (int i = 1; i < s.n; i++) {
            const RTok *t = &s.v[i];
            if (t->kind == RT_COMMA) continue;
            if (!IsIdent(t)) { PErr(b, t, L"E-RKE-SHAPE", L"a layer name is a word", NULL); return false; }
            int idx = Is(t, L"base") ? -1 : LayerIndex(b, t);
            if (idx == -2) { PErr(b, t, L"E-RKE-LIMIT", L"too many layers", NULL); return false; }
            if (b->nCur >= CL_MAX_LAYERS) { PErr(b, t, L"E-RKE-LIMIT", L"too many layers", NULL); return false; }
            b->cur[b->nCur++] = idx;
        }
        return true;
    }
    if (!wcscmp(w, L"chord") || !wcscmp(w, L"hold")) {         // chord <글쇠> <동작>, <글쇠> <동작>.
        int start = 1;
        for (int i = 1; i <= s.n; i++) {
            if (i < s.n && s.v[i].kind != RT_COMMA) continue;
            if (!ChordLine(b, w, s, start, i)) return false;
            start = i + 1;
        }
        return true;
    }
    if (!wcscmp(w, L"macro")) {                                   // macro 이름, 걸음, 걸음.
        if (s.n < 2 || !IsIdent(&s.v[1]) || (s.n > 2 && s.v[2].kind != RT_COMMA)) { PErr(b, h, L"E-RKE-SHAPE", L"write: macro <name>, <step>, <step>.", NULL); return false; }
        LowForm *f = NewForm(h);
        if (!f || !Name(f, h, w) || !Name(f, &s.v[1], s.v[1].s)) { DropForm(f); return false; }
        f->block = true;
        int start = 3;
        for (int i = 3; i <= s.n; i++) {
            if (i < s.n && s.v[i].kind != RT_COMMA) continue;
            LowForm *st = NewForm(&s.v[start < s.n ? start : s.n - 1]);
            if (!st || i == start || !Action(b, st, &s.v[start], i - start) || !AddKid(f, st)) {
                DropForm(st); DropForm(f);
                PErr(b, &s.v[start < s.n ? start : s.n - 1], L"E-RKE-ACTION", L"this macro step cannot be read", L"text, key, pointer, wait, with <mods>, endwith");
                return false;
            }
            start = i + 1;
        }
        return AddTop(b, f);
    }
    PErr(b, h, L"E-RKE-HEAD", L"unknown word at the start of a statement",
         L"rke name abbrev license author version description engine jamo cho mid jong char combine guard moachigi keys chordterm holdterm holdpolicy chord hold layer macro "
         L"dictionary candidates convertkey onunmatched chinese japanese connection tones scheme");
    return false;
}

bool Rke_Is(const wchar_t *src) {
    if (!src) return false;
    const wchar_t *p = src;
    for (;;) {
        while (*p && IsSpace(*p)) p++;
        if (!wcsncmp(p, L"rem", 3) && (p[3] == 0 || IsSpace(p[3]))) { while (*p && *p != L'\n') p++; continue; }
        return !wcsncmp(p, L"rke", 3) && (IsSpace(p[3]) || p[3] == L'.');
    }
}

bool Rke_Parse(const wchar_t *src, LowTree *out, KlayDiag *diag) {
    memset(out, 0, sizeof *out);
    if (!src) return false;
    if (wcslen(src) > RKE_SRC_MAX) { KlayDiag_Add(diag, KLAY_SEV_ERROR, 0, 0, L"E-RKE-LIMIT", L"this file is too large", NULL); return false; }
    RLex x; memset(&x, 0, sizeof x); x.diag = diag;
    bool ok = Lex(&x, src);
    PB b; memset(&b, 0, sizeof b);
    b.t = out; b.diag = diag; b.nCur = 1; b.cur[0] = -1;
    int start = 0, count = 0;
    for (int i = 0; ok && i < x.n; i++) {
        if (x.v[i].kind != RT_DOT) continue;
        Span s = { x.v + start, i - start };
        if (s.n == 0) { PErr(&b, &x.v[i], L"E-RKE-SHAPE", L"an empty statement", NULL); ok = false; break; }
        if (!Statement(&b, s, count == 0)) ok = false;
        count++;
        start = i + 1;
    }
    if (ok && start < x.n) { PErr(&b, &x.v[start], L"E-RKE-DOT", L"the last statement is not closed with a dot", NULL); ok = false; }
    if (ok && count == 0) { KlayDiag_Add(diag, KLAY_SEV_ERROR, 1, 1, L"E-RKE-HEAD", L"a .rke file starts with: rke 1.", NULL); ok = false; }
    // 동사 없이 적은 글자 동작: 한글 엔진이면 오토마타로 가는 symbol
    if (ok && b.hangul)
        for (int i = 0; i < b.nBare; i++) wcscpy(b.bareActs[i]->tok.name, L"symbol");
    free(b.bareActs);
    free(x.v);
    free(x.buf);
    return ok && !b.bad;
}
