// seq_parse.c — 순차 변환 자판 파일(.jmt)을 읽는다 (앞단 조합 포함). **도구 전용**:
//   입력기 DLL 에는 들어가지 않는다 — 입력기는 구운 자판만 읽는다 (RFC-0016 P5b-2).
//   런타임(엔진·사전 열기)은 seq_layout.c 에 있다.
// seq_layout.c — 순차 변환 자판 (.jmt 3판 `Type = input` + `Engine = sequence`, RFC-0016 §6.3).
//   표는 자판 파일 안에 없다. 컴파일해 둔 사전 파일(.jdb)을 매핑해 이진 탐색으로 찾는다
//   (오너 결정 2026-09-23: 자판과 사전을 나눈다 / 자료는 컴파일을 거친다).
#include "seq_layout.h"
#include "config.h"      // Config_IsSafeDictFileName / 사전 폴더
#include "chord_layout.h"   // 앞단 조합 인식기 (RFC-0016 §6.3)
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "chord_layout.h"

// ── 로더 ───────────────────────────────────────────────────────────────────────────
static void TrimEnds(wchar_t *s) {
    size_t n = wcslen(s);
    while (n && (s[n-1] == L'\n' || s[n-1] == L'\r' || s[n-1] == L' ' || s[n-1] == L'\t')) s[--n] = L'\0';
}
static const wchar_t *const kSeqDirectives[] = { L"Dictionary", L"Candidates", L"ConvertKey",
                                                 L"Engine", L"OnUnmatched", L"Chinese", L"Japanese", L"Connection", L"Scheme", L"Tones", NULL };

// 변환 글쇠 이름 → VK (§6.4). 적은 것만 받는다 — 글자 글쇠는 읽기를 만드는 데 쓰이므로 안 된다.
static int ConvertKeyVk(const wchar_t *name) {
    if (!_wcsicmp(name, L"space")) return VK_SPACE;
    if (!_wcsicmp(name, L"tab")) return VK_TAB;
    if (!_wcsicmp(name, L"hanja")) return VK_HANJA;
    if (!_wcsicmp(name, L"convert")) return 0x1C;      /* VK_CONVERT (IME 변환 글쇠) */
    if (!_wcsicmp(name, L"f9")) return VK_F9;
    return 0;
}
// ── 설정 하나 (옛 줄과 .rke 문장이 같이 쓴다) ──────────────────────────────────────
//   what: dictionary candidates convertkey onunmatched chinese japanese connection tones scheme
//   v1·v2 는 값 낱말 (scheme 만 v2 를 쓴다). 고친 것이 없으면 거짓이고 diag 에 사유가 있다.
static bool SeqErr(KlayDiag *diag, int line, int col, const wchar_t *code, const wchar_t *msg, const wchar_t *help) {
    KlayDiag_Add(diag, KLAY_SEV_ERROR, line, col, code, msg, help);
    return false;
}
SeqLayout *SeqLayout_New(void) {
    SeqLayout *sl = (SeqLayout *)calloc(1, sizeof(SeqLayout));
    if (!sl) return NULL;
    wcscpy(sl->name, L"sequence");
    sl->onUnmatched = SEQ_UNMATCHED_FLUSH;
    return sl;
}
bool SeqLayout_Set(SeqLayout *sl, const wchar_t *what, const wchar_t *v1, const wchar_t *v2, KlayDiag *diag, int line, int col) {
    if (!v1) v1 = L"";
    if (!wcscmp(what, L"dictionary")) {
        if (!v1[0]) return SeqErr(diag, line, col, L"E-JMT-DICT", L"the dictionary needs a file name", L"dictionary romaji-kana.jdb");
        if (sl->dictFile[0]) return SeqErr(diag, line, col, L"E-JMT-DICT", L"this layout already has a dictionary", L"one dictionary per layout");
        if (wcslen(v1) >= 64 || !Config_IsSafeDictFileName(v1))
            return SeqErr(diag, line, col, L"E-JMT-DICT", L"the dictionary must be a plain file name ending in .jdb",
                          L"no folders in the name - the file lives beside the layout or in the dictionary folder");
        lstrcpynW(sl->dictFile, v1, 64);
        return true;
    }
    if (!wcscmp(what, L"candidates")) {
        if (!v1[0]) return SeqErr(diag, line, col, L"E-JMT-DICT", L"the candidate dictionary needs a file name", L"candidates words.jdb");
        if (sl->candFile[0]) return SeqErr(diag, line, col, L"E-JMT-DICT", L"this layout already has a candidate dictionary", NULL);
        if (wcslen(v1) >= 64 || !Config_IsSafeDictFileName(v1))
            return SeqErr(diag, line, col, L"E-JMT-DICT", L"the candidate dictionary must be a plain file name ending in .jdb", NULL);
        lstrcpynW(sl->candFile, v1, 64);
        return true;
    }
    if (!wcscmp(what, L"convertkey")) {
        sl->convertVk = ConvertKeyVk(v1);
        if (!sl->convertVk) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"this key cannot be the convert key", L"space | tab | hanja | convert | f9");
        return true;
    }
    if (!wcscmp(what, L"onunmatched")) {
        if (!_wcsicmp(v1, L"flush"))  { sl->onUnmatched = SEQ_UNMATCHED_FLUSH; return true; }
        if (!_wcsicmp(v1, L"cancel")) { sl->onUnmatched = SEQ_UNMATCHED_CANCEL; return true; }
        return SeqErr(diag, line, col, L"E-JMT-VALUE", L"onunmatched is flush or cancel", L"flush types the pending letters, cancel drops them");
    }
    if (!wcscmp(what, L"chinese")) {   // 중국어 병음 방식 (2026-10-03): 치는 동안 후보, 끊기, 문장부호, 날짜…
        if (!_wcsicmp(v1, L"simplified"))  { sl->zh = SEQ_ZH_SIMPLIFIED; return true; }
        if (!_wcsicmp(v1, L"traditional")) { sl->zh = SEQ_ZH_TRADITIONAL; return true; }
        return SeqErr(diag, line, col, L"E-JMT-VALUE", L"chinese is simplified or traditional",
                      L"it picks the punctuation and date forms; the dictionary decides the characters");
    }
    if (!wcscmp(what, L"japanese")) {  // 일본어 방식 (0.70.0, RFC-0021)
        if (v1[0] && _wcsicmp(v1, L"yes")) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"japanese takes nothing", L"japanese.");
        sl->ja = 1;
        return true;
    }
    if (!wcscmp(what, L"connection")) {   // 연결 비용 표 (RFC-0022) — 일본어 방식의 래티스
        size_t fl = wcslen(v1);
        if (fl < 5 || fl >= 64 || _wcsicmp(v1 + fl - 4, L".jdc") || wcspbrk(v1, L"/\\:"))
            return SeqErr(diag, line, col, L"E-JMT-DICT", L"connection needs a plain .jdc file name", L"connection japanese-conn.jdc");
        lstrcpynW(sl->connFile, v1, 64);
        return true;
    }
    if (!wcscmp(what, L"tones")) {        // 성조 병음 사전 (0.66.0)
        if (wcslen(v1) >= 64 || !Config_IsSafeDictFileName(v1))
            return SeqErr(diag, line, col, L"E-JMT-DICT", L"tones needs a plain .jdb file name", L"tones chinese-simplified-tones.jdb");
        lstrcpynW(sl->toneFile, v1, 64);
        return true;
    }
    if (!wcscmp(what, L"scheme")) {       // 쌍병 글쇠 표 (2026-10-03): 이름 파일.jdb — 자판 선택(Keys)이 이름으로 고른다
        if (!v1[0] || !v2 || !v2[0]) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"a scheme needs a name and a key table", L"scheme xiaohe chinese-simplified-xiaohe.jdb");
        if (wcslen(v1) >= 16) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"this scheme name is too long", NULL);
        for (const wchar_t *q = v1; *q; q++)
            if (!(*q >= L'a' && *q <= L'z')) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"a scheme name is lowercase letters", L"xiaohe, ziranma, microsoft");
        if (sl->nScheme >= SEQ_MAX_SCHEMES) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"too many schemes", L"up to 4 schemes");
        if (wcslen(v2) >= 64 || !Config_IsSafeDictFileName(v2))
            return SeqErr(diag, line, col, L"E-JMT-DICT", L"the key table must be a plain file name ending in .jdb", NULL);
        for (int i = 0; i < sl->nScheme; i++)
            if (!wcscmp(sl->schemeName[i], v1)) return SeqErr(diag, line, col, L"E-JMT-VALUE", L"this scheme name is used twice", NULL);
        lstrcpynW(sl->schemeName[sl->nScheme], v1, 16);
        lstrcpynW(sl->schemeFile[sl->nScheme], v2, 64);
        sl->nScheme++;
        return true;
    }
    return SeqErr(diag, line, col, L"E-JMT-VALUE", L"unknown dictionary-layout setting", NULL);
}
// 다 읽은 뒤의 점검과 사전 열기. 거짓이면 sl 을 풀지 않는다 — 호출자가 푼다.
bool SeqLayout_Finish(SeqLayout *sl, const wchar_t *layoutPath, KlayDiag *diag) {
    #define FIN(msg, help) do { KlayDiag_Add(diag, KLAY_SEV_ERROR, 0, 1, L"E-JMT-VALUE", msg, help); return false; } while (0)
    if (!sl->dictFile[0]) {
        KlayDiag_Add(diag, KLAY_SEV_ERROR, 0, 1, L"E-JMT-DICT", L"a dictionary layout must say which dictionary it uses", L"add 'dictionary name.jdb'");
        return false;
    }
    // 후보 사전과 변환 글쇠는 함께 있어야 한다 — 하나만 있으면 무엇을 뜻하는지 알 수 없다
    if ((sl->candFile[0] != 0) != (sl->convertVk != 0))
        FIN(sl->candFile[0] ? L"a candidate dictionary needs a convert key" : L"a convert key needs a candidate dictionary",
            L"write both a candidate dictionary and a convert key");
    if (sl->zh && sl->ja) FIN(L"a layout is Chinese or Japanese, not both", L"keep one of the two");
    if (sl->connFile[0] && !sl->ja) FIN(L"the connection table is for the Japanese style", L"add the Japanese style or remove it");
    if (sl->ja && !sl->candFile[0]) FIN(L"the Japanese style needs a candidate dictionary", L"add a candidate dictionary and a convert key");
    if (sl->zh && !sl->candFile[0]) FIN(L"the Chinese style needs a candidate dictionary", L"add a candidate dictionary and a convert key");
    #undef FIN
    return SeqLayout_OpenDict(sl, layoutPath, diag);
}

// 옛 3판 줄 (rubrakey --convert 만 읽는다)
SeqLayout *SeqLayout_LoadFromLines(const KlayLines *L, const wchar_t *layoutPath, KlayDiag *diag) {
    SeqLayout *sl = SeqLayout_New();
    if (!sl) return NULL;
    bool bad = false;
    bool inMacro = false;   // 매크로 블록의 단계 줄은 앞단 조합이 읽는다
    wchar_t line[256];
    static const struct { const wchar_t *key; const wchar_t *what; int words; } kMap[] = {
        { L"Dictionary", L"dictionary", 1 }, { L"Candidates", L"candidates", 1 }, { L"ConvertKey", L"convertkey", 1 },
        { L"OnUnmatched", L"onunmatched", 1 }, { L"Chinese", L"chinese", 1 }, { L"Japanese", L"japanese", 1 },
        { L"Connection", L"connection", 1 }, { L"Tones", L"tones", 1 }, { L"Scheme", L"scheme", 2 }, { NULL, NULL, 0 } };
    for (int li = 0; li < L->n; li++) {
        lstrcpynW(line, L->v[li].text, 256);
        const int lineno = L->v[li].line;
        if (diag) diag->curFile = L->files[L->v[li].file];
        TrimEnds(line);
        wchar_t *p = line;
        while (*p == L' ' || *p == L'\t') p++;
        if (*p == L'\0' || *p == L'#') continue;
        if (!wcsncmp(p, L"Macro ", 6)) inMacro = true;
        else if (!_wcsicmp(p, L"EndMacro")) { inMacro = false; continue; }
        if (inMacro) continue;
        const int col0 = (int)(p - line) + 1;

        if (swscanf(p, L"Name = %63l[^\n]", sl->name) == 1) { TrimEnds(sl->name); continue; }
        if (!wcsncmp(p, L"Sequence", 8)) {
            // 오너 결정 2026-09-23: 표는 자판 파일 안에 두지 않는다 — 조용히 무시하지 않고 막는다.
            KlayDiag_Add(diag, KLAY_SEV_ERROR, lineno, col0, L"E-JMT-SEQ-INLINE", L"a layout file cannot hold the table itself",
                         L"put the entries in a dictionary source (.jdt), build it with 'rubrakey --build-dict' and write 'Dictionary = name.jdb'");
            bad = true;
            continue;
        }
        bool handled = false;
        for (int k = 0; kMap[k].key; k++) {
            size_t kl = wcslen(kMap[k].key);
            if (wcsncmp(p, kMap[k].key, kl) || (p[kl] != L' ' && p[kl] != L'\t' && p[kl] != L'=')) continue;
            handled = true;
            wchar_t a[64] = {0}, b2[64] = {0};
            const wchar_t *eq = wcschr(p, L'=');
            int got = eq ? swscanf(eq + 1, L"%63ls %63ls", a, b2) : 0;
            if (got < kMap[k].words) {
                KlayDiag_Add(diag, KLAY_SEV_ERROR, lineno, col0, L"E-JMT-VALUE", L"this line needs a value", NULL);
                bad = true;
            } else if (!SeqLayout_Set(sl, kMap[k].what, a, kMap[k].words == 2 ? b2 : NULL, diag, lineno, col0)) bad = true;
            break;
        }
        if (handled) continue;
        if (!wcsncmp(p, L"Engine", 6)) continue;        // 통합 로더가 이미 읽었다
        if (!wcsncmp(p, L"Key ", 4) || !wcsncmp(p, L"Chord ", 6) || !wcsncmp(p, L"Hold ", 5)
            || !wcsncmp(p, L"Layer ", 6) || !wcsncmp(p, L"Macro ", 6) || !_wcsicmp(p, L"EndMacro")
            || !wcsncmp(p, L"ComboTermMs", 11) || !wcsncmp(p, L"HoldTermMs", 10)
            || !wcsncmp(p, L"HoldPolicy", 10)) continue;   // 앞단 조합이 읽는 줄 (§6.3)
        if (KlayHeader_IsKnownKey(p)) continue;
        if (Klay_UnknownLine(diag, p, lineno, col0, kSeqDirectives)) bad = true;
    }
    if (diag) diag->curFile = NULL;

    if (!bad && ChordLayout_LinesHaveChords(L)) {   // §6.3: 앞단 조합 인식기가 있는 자판
        ChordLayout *cl = ChordLayout_LoadFromLinesEx(L, diag, true);
        if (cl) sl->chord = cl;
        else bad = true;
    }
    if (!bad && !SeqLayout_Finish(sl, layoutPath, diag)) bad = true;
    if (bad) { SeqLayout_Free(sl); return NULL; }
    return sl;
}
SeqLayout *SeqLayout_LoadFromFile(const wchar_t *path, KlayDiag *diag) {
    KlayLines L;
    bool built = KlayLines_Build(&L, path, diag);
    SeqLayout *sl = built ? SeqLayout_LoadFromLines(&L, path, diag) : NULL;
    KlayLines_Free(&L);
    return sl;
}
