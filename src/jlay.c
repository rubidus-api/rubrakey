// jlay.c — 구운 자판(.rkk)을 읽는다. 입력기 DLL 이 자판을 얻는 **유일한** 길이다 (RFC-0016 P5b-2).
//   텍스트 파서는 도구 쪽(jlay_build.c)에 있다. 여기서는 읽고, 범위를 보고, crc 를 맞춰 보고,
//   순차 자판이면 사전까지 전수 점검한다 — 성한 자판만 목록에 오른다.
#include "jlay.h"
#include "jlay_fmt.h"
#include "jdict.h"
#include "hangul_layout.h"
#include "chord_layout.h"
#include "seq_layout.h"
#include "layout.h"     // KBD_SEBEOL
#include "fsm.h"        // JamoType, HANGUL_*_COUNT
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

// ── 본문 읽개 (범위를 넘으면 bad 가 서고 그 뒤는 0 을 돌려준다) ────────────────────
typedef struct { const unsigned char *p; size_t n, at; bool bad; } Rd;
static unsigned Get32(Rd *r) {
    if (r->bad || r->at + 4 > r->n) { r->bad = true; return 0; }
    unsigned v = JLayRd32(r->p + r->at); r->at += 4; return v;
}
static unsigned Get16(Rd *r) {
    if (r->bad || r->at + 2 > r->n) { r->bad = true; return 0; }
    unsigned v = JLayRd16(r->p + r->at); r->at += 2; return v;
}
static unsigned Get8(Rd *r) {
    if (r->bad || r->at + 1 > r->n) { r->bad = true; return 0; }
    return r->p[r->at++];
}
static int GetI16(Rd *r) { return (short)(unsigned short)Get16(r); }
static int GetI32(Rd *r) { return (int)Get32(r); }
// 문자열: u16 길이 + UTF-16LE. cch 는 버퍼 칸 수(NUL 포함) — 넘치면 파일을 거부한다.
static void GetStr(Rd *r, wchar_t *out, size_t cch) {
    unsigned len = Get16(r);
    if (r->bad || len + 1 > cch || r->at + (size_t)len * 2 > r->n) { r->bad = true; if (cch) out[0] = L'\0'; return; }
    for (unsigned i = 0; i < len; i++) out[i] = (wchar_t)JLayRd16(r->p + r->at + (size_t)i * 2);
    out[len] = L'\0';
    r->at += (size_t)len * 2;
}

// 파일에서 온 값은 쓰는 곳이 믿고 인덱스로 쓴다 — 읽는 자리에서 범위를 확인한다 (구운 자판은 CRC 만 맞추면 누구나 만들 수 있다).
static int RbkLimit(int type) {   // 자소 종류별 인덱스 수 (JAMO_NONE 은 인덱스가 없다)
    switch (type) {
        case JAMO_CHO:  return HANGUL_CHO_COUNT;
        case JAMO_JUNG: return HANGUL_JUNG_COUNT;
        case JAMO_JONG: return HANGUL_JONG_COUNT;
    }
    return 0;
}
static bool RbkRefOk(int type, int index) { return type == JAMO_NONE ? true : (type > JAMO_NONE && type <= JAMO_JONG && index >= 0 && index < RbkLimit(type)); }

static bool ReadStatic(Rd *r, LayoutConfig *out) {
    unsigned n = Get16(r);
    if (n > 256) r->bad = true;
    for (unsigned i = 0; i < n && !r->bad; i++) {
        unsigned k = Get8(r), ch = Get16(r);
        if (!ch || out->charMap[k]) r->bad = true;     // 빈 글자나 같은 글쇠 두 번은 쓴 적이 없다
        out->charMap[k] = (wchar_t)ch;
    }
    return !r->bad;
}
static ChordLayout *ReadChordTable(Rd *r);   // 아래에서 정의 (순차·한글 자판의 앞단도 같은 표를 쓴다)
static bool ReadHangul(Rd *r, LayoutConfig *out) {
    // 해제는 HangulLayout_Free(HeapFree) 가 한다 — 같은 할당기를 써야 한다
    HangulLayout *hl = (HangulLayout *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(HangulLayout));
    if (!hl) return false;
    GetStr(r, hl->name, 64);
    hl->moachigi = (int)Get8(r);
    hl->composition = (int)Get8(r);
    if (hl->moachigi > 1 || hl->composition > HL_DUBEOL) r->bad = true;
    unsigned nk = Get8(r);
    if (nk > 128) r->bad = true;
    for (unsigned i = 0; i < nk && !r->bad; i++) {
        unsigned k = Get8(r), ty = Get8(r), ix = Get8(r);
        if (k >= 128 || ty == JAMO_NONE || !RbkRefOk((int)ty, (int)ix) || hl->keymap[k].type != JAMO_NONE) { r->bad = true; break; }
        hl->keymap[k].type = (JamoType)ty;
        hl->keymap[k].index = (int)ix;
    }
    unsigned n = Get16(r);
    if (n > HL_MAX_COMBINE) r->bad = true;
    hl->combineCount = r->bad ? 0 : (int)n;
    for (int i = 0; i < hl->combineCount && !r->bad; i++) {
        unsigned ty = Get8(r), a = Get8(r), b = Get8(r), res = Get8(r);
        if (ty < JAMO_CHO || ty > JAMO_JONG || !RbkRefOk((int)ty, (int)a) || !RbkRefOk((int)ty, (int)b) || !RbkRefOk((int)ty, (int)res)) r->bad = true;
        HangulCombine *c = &hl->combines[i];
        c->type = (unsigned char)ty; c->a = (unsigned char)a; c->b = (unsigned char)b; c->result = (unsigned char)res;
    }
    unsigned gn = Get8(r);
    if (gn > HL_MAX_GUARDED) r->bad = true;
    hl->guardedCount = r->bad ? 0 : (int)gn;
    for (int i = 0; i < hl->guardedCount && !r->bad; i++) {
        HangulGuarded *g = &hl->guarded[i];
        unsigned gk = Get8(r), gt = Get8(r), gi = Get8(r), len = Get8(r);
        if (gk >= 128 || gt > JAMO_JONG || !RbkRefOk((int)gt, (int)gi) || len > HL_GUARD_CODE) { r->bad = true; break; }
        g->key = (unsigned char)gk;
        g->r.type = (JamoType)gt;
        g->r.index = gt == JAMO_NONE ? 0 : (int)gi;
        g->len = (unsigned char)len;
        for (unsigned k = 0; k < len; k++) g->code[k] = (unsigned char)Get8(r);
    }
    unsigned nc = Get8(r);                             // 그냥 글자 (B27)
    if (nc > 128) r->bad = true;
    for (unsigned i = 0; i < nc && !r->bad; i++) {
        unsigned k = Get8(r), ch = Get16(r);
        if (k >= 128 || !ch || hl->chars[k] || hl->keymap[k].type != JAMO_NONE) { r->bad = true; break; }
        hl->chars[k] = (wchar_t)ch;
    }
    unsigned hasChord = Get8(r);                       // 앞단 조합 (RFC-0007)
    if (r->bad || hasChord > 1) { HeapFree(GetProcessHeap(), 0, hl); return false; }
    if (hasChord) {
        hl->chord = ReadChordTable(r);
        if (!hl->chord) { HeapFree(GetProcessHeap(), 0, hl); return false; }
    }
    out->pHangulLayout = hl;
    out->kbdVariant = KBD_SEBEOL;
    return true;
}

static bool ReadChord(Rd *r, LayoutConfig *out) {
    ChordLayout *cl = ReadChordTable(r);
    if (!cl) return false;
    out->pChordLayout = cl;
    return true;
}

// 글자 풀의 자리가 글자 하나의 시작인가 (0 = 빈 글자)
static bool TextAtOk(const ChordLayout *cl, unsigned at) {
    if (at == 0) return true;
    return at < (unsigned)cl->textLen && cl->text[at - 1] == L'\0';
}

static ChordLayout *ReadChordTable(Rd *r) {
    // 표를 먼저 조합 수 없이 만들고, 조합 수를 읽은 뒤 그만큼 늘린다 (RFC-0020 F2) — 해제는 ChordLayout_Free
    ChordLayout *cl = ChordLayout_New(0);
    if (!cl) return NULL;
    GetStr(r, cl->name, 64);
    cl->v3 = (int)Get8(r);
    cl->comboTermMs = (int)Get16(r);
    cl->holdTermMs = (int)Get16(r);
    cl->holdPolicy = (int)Get8(r);
    if (cl->v3 > 1 || cl->comboTermMs > 5000 || cl->holdTermMs > 5000 ||
        (cl->holdPolicy != CHORD_HOLD_INTERRUPT && cl->holdPolicy != CHORD_HOLD_TIMEOUT)) r->bad = true;
    unsigned nk = Get8(r);
    if (nk > 32) r->bad = true;                        // 비트는 0..31 — 1u << 비트가 정의되는 범위
    for (unsigned i = 0; i < nk && !r->bad; i++) {
        unsigned k = Get8(r), bit = Get8(r);
        if (k >= 128 || bit > 31 || cl->keyBit[k] >= 0) r->bad = true;
        else cl->keyBit[k] = (signed char)bit;
    }
    unsigned layers = Get8(r);
    if (r->bad || layers < 1 || layers > CL_MAX_LAYERS) { ChordLayout_Free(cl); return NULL; }
    cl->layerCount = (int)layers;
    for (unsigned i = 0; i < layers; i++) GetStr(r, cl->layerNames[i], 32);
    unsigned macros = Get8(r);
    if (r->bad || macros > CL_MAX_MACROS) { ChordLayout_Free(cl); return NULL; }
    cl->macroCount = (int)macros;
    for (unsigned i = 0; i < macros; i++) {
        GetStr(r, cl->macros[i].name, 32);
        cl->macros[i].first = (int)Get8(r);
        cl->macros[i].count = (int)Get8(r);
    }
    unsigned steps = Get8(r);
    if (r->bad || steps > CL_MAX_STEPS) { ChordLayout_Free(cl); return NULL; }
    cl->stepCount = (int)steps;
    for (unsigned i = 0; i < steps; i++) {
        ChordMacroStep *s = &cl->steps[i];
        s->kind = (unsigned char)Get8(r); s->vk = (unsigned char)Get8(r); s->mod = (unsigned char)Get8(r);
        s->prof = (signed char)Get8(r);
        s->p1 = (short)GetI16(r); s->p2 = (short)GetI16(r);
        s->text = (unsigned short)Get16(r);
        if (s->kind > MS_ENDWITH || s->prof < -1 || s->prof > CPROF_SCROLL) r->bad = true;
        if (s->kind == MS_PTR && (s->vk < CA_PTR_MOVE || s->vk > CA_PTR_WHEEL ||
            !ChordLayout_ValidActionParams((ChordActionType)s->vk, s->p1, s->p2))) r->bad = true;
        if (s->kind == MS_WAIT && (s->p1 < 0 || s->p1 > CL_MACRO_MAX_MS)) r->bad = true;   // 기다림은 음수일 수 없고 한 번 실행의 상한 안이다
    }
    unsigned textLen = Get16(r);
    if (r->bad || r->at + (size_t)textLen * 2 > r->n) { ChordLayout_Free(cl); return NULL; }
    if (textLen) {
        cl->text = (wchar_t *)HeapAlloc(GetProcessHeap(), 0, (size_t)textLen * sizeof(wchar_t));
        if (!cl->text) { ChordLayout_Free(cl); return NULL; }
        for (unsigned i = 0; i < textLen; i++) cl->text[i] = (wchar_t)Get16(r);
        cl->textLen = cl->textCap = (int)textLen;
        if (cl->text[0] != L'\0' || cl->text[textLen - 1] != L'\0') r->bad = true;   // 0 자리는 빈 글자, 끝은 NUL
    }
    unsigned chords = Get16(r);
    if (r->bad || chords > CL_MAX_CHORDS || r->at + (size_t)chords * 17 > r->n) { ChordLayout_Free(cl); return NULL; }
    {
        ChordLayout *grown = (ChordLayout *)HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cl,
                                                        offsetof(ChordLayout, chords) + (size_t)chords * sizeof(ChordEntry));
        if (!grown) { ChordLayout_Free(cl); return NULL; }
        cl = grown;
    }
    cl->chordCount = cl->chordCap = (int)chords;
    int prevLayer = 0;
    for (unsigned i = 0; i < chords && !r->bad; i++) {
        ChordEntry *e = &cl->chords[i];
        e->mask = Get32(r);
        unsigned layer = Get8(r), flags = Get8(r);
        e->layer = (signed char)layer;
        e->isHold = (unsigned char)(flags & 1); e->holdOneshot = (unsigned char)((flags >> 1) & 1); e->keyExt = (unsigned char)((flags >> 2) & 1);
        e->act = (unsigned char)Get8(r); e->vk = (unsigned char)Get8(r); e->mod = (unsigned char)Get8(r);
        e->targetLayer = (signed char)Get8(r); e->prof = (signed char)Get8(r);
        e->p1 = (short)GetI16(r); e->p2 = (short)GetI16(r);
        e->text = (unsigned short)Get16(r);
        if (flags > 7 || e->act > CA_LAST || layer >= layers || (int)layer < prevLayer || e->prof < -1 || e->prof > CPROF_SCROLL ||
            !e->mask || !ChordLayout_ValidActionParams((ChordActionType)e->act, e->p1, e->p2) || !TextAtOk(cl, e->text)) r->bad = true;
        if ((e->act == CA_LAYER_ONESHOT || e->act == CA_LAYER_TOGGLE || e->act == CA_LAYER_SWITCH || e->act == CA_RESET) &&
            (e->targetLayer < 0 || e->targetLayer >= (int)layers)) r->bad = true;
        if (e->act == CA_MACRO && (e->p1 < 0 || e->p1 >= (int)macros)) r->bad = true;
        prevLayer = (int)layer;
    }
    // 참조 무결성: 매크로 단계가 실제로 있는 것을 가리켜야 한다
    for (unsigned i = 0; i < macros && !r->bad; i++)
        if (cl->macros[i].count > (int)steps || cl->macros[i].first > (int)steps - cl->macros[i].count) r->bad = true;
    for (unsigned i = 0; i < steps && !r->bad; i++)
        if (!TextAtOk(cl, cl->steps[i].text)) r->bad = true;
    if (r->bad) { ChordLayout_Free(cl); return NULL; }
    // 층마다 첫 조합의 자리 (층 순서로 놓였음을 위에서 확인했다)
    int cnt[CL_MAX_LAYERS + 1] = { 0 };
    for (unsigned i = 0; i < chords; i++) cnt[cl->chords[i].layer + 1]++;
    for (int l = 0; l < CL_MAX_LAYERS; l++) cnt[l + 1] += cnt[l];
    for (int l = 0; l <= CL_MAX_LAYERS; l++) cl->layerFirst[l] = (unsigned short)cnt[l];
    cl->finished = true;
    return cl;
}
static bool ReadSeq(Rd *r, const wchar_t *jmbPath, LayoutConfig *out, JLayError *err) {
    SeqLayout *sl = (SeqLayout *)calloc(1, sizeof(SeqLayout));
    if (!sl) return false;
    GetStr(r, sl->name, 64);
    GetStr(r, sl->dictFile, 64);
    sl->onUnmatched = GetI32(r);
    if (sl->onUnmatched != SEQ_UNMATCHED_FLUSH && sl->onUnmatched != SEQ_UNMATCHED_CANCEL) r->bad = true;
    GetStr(r, sl->candFile, 64);
    sl->convertVk = GetI32(r);
    if (sl->convertVk < 0 || sl->convertVk > 255) r->bad = true;
    sl->zh = GetI32(r);                   // 판 7
    if (sl->zh < SEQ_ZH_NONE || sl->zh > SEQ_ZH_TRADITIONAL) r->bad = true;
    sl->nScheme = GetI32(r);              // 판 8
    if (sl->nScheme < 0 || sl->nScheme > SEQ_MAX_SCHEMES) { r->bad = true; sl->nScheme = 0; }
    for (int i = 0; i < sl->nScheme && !r->bad; i++) { GetStr(r, sl->schemeName[i], 16); GetStr(r, sl->schemeFile[i], 64); }
    GetStr(r, sl->toneFile, 64);          // 판 9
    sl->ja = GetI32(r);                   // 판 10
    if (sl->ja < 0 || sl->ja > 1 || (sl->ja && sl->zh)) r->bad = true;
    GetStr(r, sl->connFile, 64);          // 판 11
    unsigned hasChord = Get8(r);
    if (r->bad || hasChord > 1 || !sl->dictFile[0]) { SeqLayout_Free(sl); return false; }
    if (hasChord) {                       // 앞단 조합 인식기 (§6.3)
        sl->chord = ReadChordTable(r);
        if (!sl->chord) { SeqLayout_Free(sl); return false; }
    }
    if (!SeqLayout_OpenDict(sl, jmbPath, NULL)) {   // 사전은 자판 밖에 있다 — 열고 전수 점검한다
        SeqLayout_Free(sl);               // 이미 연 사전·조합표도 함께 닫는다 (예전에는 샜고 .jdb 가 프로세스 끝까지 잠겼다)
        *err = JLAY_E_DICT;
        return false;
    }
    out->pSeqLayout = sl;
    return true;
}

const wchar_t *JLay_ErrorText(JLayError e) {
    switch (e) {
        case JLAY_OK:        return L"ok";
        case JLAY_E_OPEN:    return L"the built layout cannot be opened";
        case JLAY_E_MAGIC:   return L"this is not a built RubraKey layout";
        case JLAY_E_VERSION: return L"this layout was built by a newer RubraKey";
        case JLAY_E_LAYOUT:  return L"the built layout is damaged (its parts do not fit the file)";
        case JLAY_E_CRC:     return L"the built layout does not match its checksum";
        case JLAY_E_KIND:    return L"this build holds a layout kind this RubraKey does not know";
        case JLAY_E_DICT:    return L"the dictionary this layout needs cannot be used";
        case JLAY_E_MEMORY:  return L"out of memory";
    }
    return L"unknown error";
}

static unsigned char *ReadWhole(const wchar_t *path, size_t *outLen) {
    FILE *f = _wfopen(path, L"rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 64L * 1024 * 1024 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) { free(buf); return NULL; }
    *outLen = got;
    return buf;
}

bool JLay_Load(const wchar_t *path, LayoutConfig *out, JLayError *err) {
    JLayError dummy;
    if (!err) err = &dummy;
    *err = JLAY_OK;
    memset(out, 0, sizeof *out);

    size_t len = 0;
    unsigned char *file = ReadWhole(path, &len);
    if (!file) { *err = JLAY_E_OPEN; return false; }
    if (len < JLAY_HEADER || memcmp(file, JLAY_MAGIC, 8) != 0) { free(file); *err = JLAY_E_MAGIC; return false; }
    if (JLayRd32(file + JLAY_OFF_VERSION) != JLAY_FORMAT_VERSION) { free(file); *err = JLAY_E_VERSION; return false; }
    unsigned body = JLayRd32(file + JLAY_OFF_BODY);
    unsigned total = JLayRd32(file + JLAY_OFF_SIZE);
    if (total != (unsigned)len || (size_t)body + JLAY_HEADER != len) { free(file); *err = JLAY_E_LAYOUT; return false; }
    if (JDict_Crc32(file + JLAY_HEADER, body) != JLayRd32(file + JLAY_OFF_CRC)) { free(file); *err = JLAY_E_CRC; return false; }

    unsigned kind = JLayRd32(file + JLAY_OFF_KIND);
    Rd r = { file + JLAY_HEADER, body, 0, false };
    wchar_t name[64] = L"", abbrev[8] = L"";
    GetStr(&r, name, 64);
    GetStr(&r, abbrev, 8);
    out->kbdVariant = (int)Get8(&r);
    bool ok = false;
    switch (kind) {
        case LAYOUT_TYPE_PASSTHROUGH:
        case LAYOUT_TYPE_STATIC_MAP:    ok = ReadStatic(&r, out); break;
        case LAYOUT_TYPE_HANGUL_CUSTOM: ok = ReadHangul(&r, out); break;
        case LAYOUT_TYPE_CHORD:         ok = ReadChord(&r, out); break;
        case LAYOUT_TYPE_SEQUENCE:      ok = ReadSeq(&r, path, out, err); break;
        default: free(file); *err = JLAY_E_KIND; return false;
    }
    free(file);
    if (!ok || r.bad) {
        Config_FreeLayoutResources(out);
        memset(out, 0, sizeof *out);
        if (*err == JLAY_OK) *err = JLAY_E_LAYOUT;
        return false;
    }
    out->type = (LayoutType)kind;
    out->name = _wcsdup(name[0] ? name : L"layout");
    if (!out->name) { Config_FreeLayoutResources(out); memset(out, 0, sizeof *out); *err = JLAY_E_MEMORY; return false; }
    lstrcpynW(out->abbrev, abbrev, 8);
    return true;
}

bool JLay_LoadHeader(const wchar_t *path, LayoutConfig *out, JLayError *err) {
    JLayError dummy;
    if (!err) err = &dummy;
    *err = JLAY_OK;
    memset(out, 0, sizeof *out);
    size_t len = 0;
    unsigned char *file = ReadWhole(path, &len);   // 구운 자판은 작다 (가장 큰 것이 수백 KB) — 검사합은 그대로 본다
    if (!file) { *err = JLAY_E_OPEN; return false; }
    if (len < JLAY_HEADER || memcmp(file, JLAY_MAGIC, 8) != 0) { free(file); *err = JLAY_E_MAGIC; return false; }
    if (JLayRd32(file + JLAY_OFF_VERSION) != JLAY_FORMAT_VERSION) { free(file); *err = JLAY_E_VERSION; return false; }
    unsigned body = JLayRd32(file + JLAY_OFF_BODY), total = JLayRd32(file + JLAY_OFF_SIZE);
    if (total != (unsigned)len || (size_t)body + JLAY_HEADER != len) { free(file); *err = JLAY_E_LAYOUT; return false; }
    if (JDict_Crc32(file + JLAY_HEADER, body) != JLayRd32(file + JLAY_OFF_CRC)) { free(file); *err = JLAY_E_CRC; return false; }
    unsigned kind = JLayRd32(file + JLAY_OFF_KIND);
    if (kind != LAYOUT_TYPE_PASSTHROUGH && kind != LAYOUT_TYPE_STATIC_MAP && kind != LAYOUT_TYPE_HANGUL_CUSTOM &&
        kind != LAYOUT_TYPE_CHORD && kind != LAYOUT_TYPE_SEQUENCE) { free(file); *err = JLAY_E_KIND; return false; }
    Rd r = { file + JLAY_HEADER, body, 0, false };
    wchar_t name[64] = L"", abbrev[8] = L"";
    GetStr(&r, name, 64);
    GetStr(&r, abbrev, 8);
    out->kbdVariant = (int)Get8(&r);
    free(file);
    if (r.bad) { *err = JLAY_E_LAYOUT; return false; }
    out->type = (LayoutType)kind;
    out->name = _wcsdup(name[0] ? name : L"layout");
    if (!out->name) { *err = JLAY_E_MEMORY; return false; }
    lstrcpynW(out->abbrev, abbrev, 8);
    return true;
}

bool JLay_LoadDeferredBody(LayoutConfig *L) {
    if (!L || !L->deferredPath) return false;
    LayoutConfig t; JLayError e = JLAY_OK;
    if (!JLay_Load(L->deferredPath, &t, &e)) return false;
    if (t.type != L->type) { Config_FreeLayoutResources(&t); return false; }   // 그새 파일이 바뀌었다
    L->kbdVariant = t.kbdVariant;
    memcpy(L->charMap, t.charMap, sizeof L->charMap);
    L->pHangulLayout = t.pHangulLayout; L->pChordLayout = t.pChordLayout; L->pSeqLayout = t.pSeqLayout;
    free((void *)t.name);   // 이름은 목록의 것을 쓴다
    return true;
}

bool JLay_IsStale(const wchar_t *jmbPath, const wchar_t *srcPath) {
    WIN32_FILE_ATTRIBUTE_DATA src;
    if (!GetFileAttributesExW(srcPath, GetFileExInfoStandard, &src)) return false;   // 원본이 없으면 판단하지 않는다
    size_t len = 0;
    unsigned char *file = ReadWhole(jmbPath, &len);
    if (!file) return true;                                                          // 산출물이 없다
    bool stale = true;
    if (len >= JLAY_HEADER && memcmp(file, JLAY_MAGIC, 8) == 0 &&
        JLayRd32(file + JLAY_OFF_VERSION) == JLAY_FORMAT_VERSION &&   // 판이 다르면 낡은 것으로 본다
        JLayRd32(file + JLAY_OFF_SRCSIZE) == src.nFileSizeLow &&
        JLayRd32(file + JLAY_OFF_MTIMEL) == src.ftLastWriteTime.dwLowDateTime &&
        JLayRd32(file + JLAY_OFF_MTIMEH) == src.ftLastWriteTime.dwHighDateTime)
        stale = false;
    free(file);
    return stale;
}

bool JLay_BuiltPath(const wchar_t *srcPath, wchar_t *out, size_t cch) {
    if (!srcPath || !out || cch == 0) return false;
    size_t n = wcslen(srcPath);
    if (n < 5 || _wcsicmp(srcPath + n - 4, L".rke") != 0) return false;
    int w = _snwprintf(out, cch, L"%.*ls.v%u.rkk", (int)(n - 4), srcPath, (unsigned)JLAY_FORMAT_VERSION);
    if (w < 0 || (size_t)w >= cch) { out[0] = L'\0'; return false; }
    return true;
}

unsigned JLay_FileFormat(const wchar_t *jmbPath) {
    FILE *f = _wfopen(jmbPath, L"rb");
    if (!f) return 0;
    unsigned char h[JLAY_OFF_VERSION + 4];
    size_t got = fread(h, 1, sizeof h, f);
    fclose(f);
    if (got != sizeof h || memcmp(h, JLAY_MAGIC, 8) != 0) return 0;
    return JLayRd32(h + JLAY_OFF_VERSION);
}

