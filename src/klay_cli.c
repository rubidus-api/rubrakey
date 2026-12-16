// klay_cli.c — 자판 저작 도구 명령 (RFC-0011 P3, RFC-0026). WinAPI 무의존: 리눅스 네이티브로도 빌드된다.
//   자판 원본은 .rke 다. 옛 .jmt 는 --convert 로 옮길 때만 읽는다 (RFC-0026 D2).
#include "klay_cli.h"
#include "klay.h"
#include "lowlay_build.h"
#include "hangul_layout.h"
#include "chord_layout.h"
#include "seq_layout.h"
#include "jdict_build.h"
#include "jlay.h"
#include "jlay_build.h"
#include "dict_import.h"
#include "klc_import.h"
#include "ngs_import.h"
#include "rke_write.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void Outf(KlayCliOut out, void *ctx, const wchar_t *fmt, ...) {
    wchar_t buf[1024];
    va_list ap; va_start(ap, fmt);
    vswprintf(buf, 1024, fmt, ap);
    va_end(ap);
    buf[1023] = L'\0';
    out(buf, ctx);
}

int KlayCli_IsCommand(int argc, const wchar_t *const *argv) {
    for (int i = 1; i < argc; i++)
        if (!wcscmp(argv[i], L"--check") || !wcscmp(argv[i], L"--export") || !wcscmp(argv[i], L"--expand")
            || !wcscmp(argv[i], L"--build-dict") || !wcscmp(argv[i], L"--build")
            || !wcscmp(argv[i], L"--build-dir") || !wcscmp(argv[i], L"--import-dict") || !wcscmp(argv[i], L"--import-klc") || !wcscmp(argv[i], L"--import-ngs") || !wcscmp(argv[i], L"--build-conn")
            || !wcscmp(argv[i], L"--convert")) return 1;
    return 0;
}

static const wchar_t *TypeName(int t) {
    switch (t) {
        case LAYOUT_TYPE_STATIC_MAP: return L"static";
        case LAYOUT_TYPE_PASSTHROUGH: return L"static";   // Identity = passthrough
        case LAYOUT_TYPE_CHORD: return L"chord";
        case LAYOUT_TYPE_SEQUENCE: return L"input";   // 3판 공통 표면 + Engine = sequence
        default: return L"hangul";
    }
}

static void JsonStr(const wchar_t *s, wchar_t *o, size_t cch) {
    size_t k = 0;
    for (; *s && k + 3 < cch; s++) {
        if (*s == L'"' || *s == L'\\') o[k++] = L'\\';
        o[k++] = *s;
    }
    o[k] = L'\0';
}



static bool WriteFileText(const wchar_t *path, const wchar_t *text) {
    FILE *fp = _wfopen(path, L"w, ccs=UTF-8");
    if (!fp) return false;
    bool ok = fputws(text, fp) >= 0;
    ok = (fclose(fp) == 0) && ok;
    return ok;
}

static bool EndsWith(const wchar_t *s, const wchar_t *ext) {
    size_t n = wcslen(s), k = wcslen(ext);
    return n > k && !_wcsicmp(s + n - k, ext);
}
static const wchar_t *BaseName(const wchar_t *p) {
    const wchar_t *b = p;
    for (const wchar_t *q = p; *q; q++) if (*q == L'\\' || *q == L'/') b = q + 1;
    return b;
}
static bool Exists(const wchar_t *path) {
    FILE *f = _wfopen(path, L"rb");
    if (f) fclose(f);
    return f != NULL;
}
static void ShowDiag(KlayCliOut out, void *ctx, const KlayDiag *d, const wchar_t *base) {
    if (!d->count) return;
    wchar_t *txt = (wchar_t*)malloc(16384 * sizeof(wchar_t));
    if (txt) { Klay_DiagFormat(d, base, txt, 16384); out(txt, ctx); free(txt); }
}
// 표를 .rke 로 적고, 적은 것을 다시 읽어 같은 자판인지 본 뒤에야 제자리에 놓는다 (RFC-0026 P1b).
//   <out>.part 에 먼저 적는다 — 다르면 그것만 지우고, 이미 있던 파일은 건드리지 않는다.
//   text 를 주면 표 대신 그 글월을 적는다(내장 자판 내보내기).
static int PlaceRkeChecked(const LayoutConfig *lc, const KlayMeta *m, const wchar_t *text, const wchar_t *src,
                           const wchar_t *outPath, KlayCliOut out, void *ctx) {
    if (!EndsWith(outPath, L".rke")) { Outf(out, ctx, L"error: the output must be a .rke file\n"); return 2; }
    if (src && !_wcsicmp(src, outPath)) { Outf(out, ctx, L"error: the output would replace the source - pass another -o\n"); return 2; }
    KlayDiag *d = (KlayDiag*)malloc(sizeof(KlayDiag));
    if (!d) return 1;
    KlayDiag_Init(d);
    wchar_t *own = NULL;
    if (!text) {
        if (!Rke_Write(lc, m, &own, d)) {
            ShowDiag(out, ctx, d, BaseName(outPath));
            Outf(out, ctx, L"error: this layout cannot be written as .rke - nothing was written\n");
            free(d);
            return 1;
        }
        text = own;
    }
    wchar_t part[MAX_PATH];
    if (wcslen(outPath) + 6 > MAX_PATH) { free(own); free(d); return 2; }
    _snwprintf(part, MAX_PATH, L"%ls.part", outPath); part[MAX_PATH - 1] = L'\0';
    // .part 로 끝나면 읽기가 .rke 로 알아보지 못한다 — 같은 폴더에 <out>.part.rke 로 둔다
    wcscat(part, L".rke");
    bool wrote = WriteFileText(part, text);
    free(own);
    if (!wrote) { _wremove(part); Outf(out, ctx, L"error: cannot write '%ls'\n", outPath); free(d); return 1; }
    LayoutConfig back; memset(&back, 0, sizeof back);
    KlayDiag_Init(d);
    bool loaded = Klay_Load(part, &back, d);
    bool same = loaded && d->errors == 0 && (!lc || Rke_SameLayout(lc, &back));
    if (loaded) Config_FreeLayoutResources(&back);
    if (!same) {
        ShowDiag(out, ctx, d, BaseName(outPath));
        _wremove(part);
        Outf(out, ctx, L"error: the written .rke did not read back as the same layout - nothing was written\n");
        free(d);
        return 1;
    }
    free(d);
    if (!MoveFileExW(part, outPath, MOVEFILE_REPLACE_EXISTING)) {
        _wremove(part);
        Outf(out, ctx, L"error: cannot write '%ls'\n", outPath);
        return 1;
    }
    Outf(out, ctx, L"wrote %ls\n", outPath);
    return 0;
}
static int WriteRkeChecked(const LayoutConfig *lc, const KlayMeta *m, const wchar_t *outPath, KlayCliOut out, void *ctx) {
    return PlaceRkeChecked(lc, m, NULL, NULL, outPath, out, ctx);
}

static int Usage(KlayCliOut out, void *ctx) {
    out(L"usage:\n"
        L"  rubrakey --check  <file.rke> [--json]\n"
        L"  rubrakey --convert <old.jmt> [-o <out.rke>]   (default: <old>.rke beside it; the old file is kept)\n"
        L"  rubrakey --export <@ko_3bul|@ko_2bul|@en_dvorak|@en_qwerty|file.rke> -o <out.rke>\n"
        L"  rubrakey --build-dict <file.jdt> -o <out.jdb>\n"
        L"  rubrakey --build <file.rke> [-o <out.rkk>]   (default: <file>.v<format>.rkk beside it)\n"
        L"  rubrakey --build-dir <folder>\n"
        L"  rubrakey --import-dict <file> -o <out.jdt> [--limit N] [--name ..] [--license ..] [--pos]\n"
        L"  rubrakey --build-conn <connection_single_column.txt> [--pos-def <id.def>] -o <out.jdc>\n"
        L"  rubrakey --import-klc <file.klc> -o <out.rke>\n"
        L"  rubrakey --import-ngs <file.key|.ist> -o <out.rke>\n", ctx);
    return 2;
}

int KlayCli_Run(int argc, const wchar_t *const *argv, KlayCliOut out, void *ctx) {
    const wchar_t *cmd = NULL, *arg = NULL, *outPath = NULL;
    int json = 0, limit = 0, pos = 0;
    const wchar_t *dictName = NULL, *dictLicense = NULL, *posDef = NULL;
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--check") || !wcscmp(argv[i], L"--export") || !wcscmp(argv[i], L"--expand")
            || !wcscmp(argv[i], L"--build-dict") || !wcscmp(argv[i], L"--build")
            || !wcscmp(argv[i], L"--build-dir") || !wcscmp(argv[i], L"--import-dict")
            || !wcscmp(argv[i], L"--import-klc") || !wcscmp(argv[i], L"--import-ngs") || !wcscmp(argv[i], L"--build-conn")
            || !wcscmp(argv[i], L"--convert")) {
            cmd = argv[i]; if (i + 1 < argc) arg = argv[++i];
        } else if (!wcscmp(argv[i], L"-o") && i + 1 < argc) outPath = argv[++i];
        else if (!wcscmp(argv[i], L"--limit") && i + 1 < argc) limit = (int)wcstol(argv[++i], NULL, 10);
        else if (!wcscmp(argv[i], L"--name") && i + 1 < argc) dictName = argv[++i];
        else if (!wcscmp(argv[i], L"--license") && i + 1 < argc) dictLicense = argv[++i];
        else if (!wcscmp(argv[i], L"--json")) json = 1;
        else if (!wcscmp(argv[i], L"--pos")) pos = 1;
        else if (!wcscmp(argv[i], L"--pos-def") && i + 1 < argc) posDef = argv[++i];
    }
    if (!cmd || !arg) return Usage(out, ctx);

    // --build-dict: 사전 원본(.jdt)을 확인·검증해서 이진(.jdb)으로 굽는다 (오너 결정 2026-09-23).
    if (!wcscmp(cmd, L"--build-dict")) {
        if (!outPath) return Usage(out, ctx);
        JDictBuildResult br;
        const wchar_t *sbase = arg;
        for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') sbase = q + 1;
        if (!JDict_Build(arg, outPath, &br)) {
            if (br.line > 0) Outf(out, ctx, L"%ls:%d: error: %ls\n", sbase, br.line, br.message);
            else Outf(out, ctx, L"%ls: error: %ls\n", sbase, br.message);
            if (br.help[0]) Outf(out, ctx, L"   help: %ls\n", br.help);
            Outf(out, ctx, L"   code: %ls\n", br.code);
            return 1;
        }
        // 구운 결과를 바로 다시 열어 전수 점검한다 — 못 믿을 산출물을 남기지 않는다
        JDictError derr = JDICT_OK;
        JDict *chk = JDict_Open(outPath, &derr);
        bool good = chk && JDict_Verify(chk, &derr);
        if (chk) JDict_Close(chk);
        if (!good) {
            Outf(out, ctx, L"%ls: error: the built dictionary did not pass its own check: %ls\n", sbase, JDict_ErrorText(derr));
            return 1;
        }
        Outf(out, ctx, L"wrote %ls - %d entries, longest typed %d, longest output %d\n",
             outPath, br.count, br.maxKeyLen, br.maxValLen);
        return 0;
    }

    // --export @내장: 표를 그대로 글로
    if (!wcscmp(cmd, L"--export") && arg[0] == L'@') {
        if (!outPath) return Usage(out, ctx);
        wchar_t why[200];
        LayoutConfig lc; HangulLayout *hl = (HangulLayout *)calloc(1, sizeof *hl);
        if (!hl) return 1;
        if (!Klay_BuiltinTables(arg + 1, &lc, hl, why, 200)) {   // 내보내기는 .rke (RFC-0026)
            Outf(out, ctx, L"error: cannot export '%ls': %ls\n", arg, why); free(hl); return 1;
        }
        int rc = PlaceRkeChecked(&lc, NULL, NULL, NULL, outPath, out, ctx);
        free(hl);
        return rc;
    }

    // --convert: 옛 .jmt(1~4판)를 .rke 로 옮긴다 (RFC-0026 P1b). 옛 파일은 그대로 둔다. 옮긴 뒤 다시 읽어 견준다.
    if (!wcscmp(cmd, L"--convert")) {
        if (EndsWith(arg, L".rke")) { Outf(out, ctx, L"%ls: already a .rke file\n", BaseName(arg)); return 2; }
        wchar_t def[MAX_PATH];
        if (!outPath) {
            size_t n = wcslen(arg);
            size_t stem = EndsWith(arg, L".jmt") ? n - 4 : n;
            if (stem + 5 > MAX_PATH) return 2;
            _snwprintf(def, MAX_PATH, L"%.*ls.rke", (int)stem, arg);
            def[MAX_PATH - 1] = L'\0';
            outPath = def;
        }
        if (!EndsWith(outPath, L".rke")) { Outf(out, ctx, L"error: the output must be a .rke file\n"); return 2; }
        if (Exists(outPath)) { Outf(out, ctx, L"error: '%ls' already exists - remove it or pass -o\n", outPath); return 1; }
        KlayDiag *d = (KlayDiag*)malloc(sizeof(KlayDiag));
        if (!d) return 1;
        KlayMeta m; memset(&m, 0, sizeof m);
        LayoutConfig lc; memset(&lc, 0, sizeof lc);
        bool ok = Klay_LoadLegacy(arg, &lc, d, &m) && d->errors == 0;
        ShowDiag(out, ctx, d, BaseName(arg));
        free(d);
        if (!ok) { Outf(out, ctx, L"%ls: cannot be read - nothing was converted\n", BaseName(arg)); return 1; }
        int rc = PlaceRkeChecked(&lc, &m, NULL, arg, outPath, out, ctx);
        Config_FreeLayoutResources(&lc);
        if (!rc) Outf(out, ctx, L"   comments are not carried over; the old file is kept. next: rubrakey --check \"%ls\"\n", outPath);
        return rc;
    }

    // --build-conn: Mozc 의 연결 비용 표를 .jdc 로 (RFC-0022 일본어 문장 변환)
    if (!wcscmp(cmd, L"--build-conn")) {
        if (!outPath) return Usage(out, ctx);
        JDictBuildResult br;
        if (!JConn_BuildEx(arg, posDef, outPath, 64, &br)) {
            Outf(out, ctx, L"error: %ls\n", br.message);
            return 1;
        }
        Outf(out, ctx, L"wrote %ls - %d ids%ls\n", outPath, br.count, posDef ? L", with part-of-speech classes" : L"");
        return 0;
    }

    // --import-dict: 남의 사전 자료를 우리 사전 원본(.jdt)으로. 자료는 사용자가 고른다 (§6.4).
    if (!wcscmp(cmd, L"--import-dict")) {
        if (!outPath) return Usage(out, ctx);
        DictImportResult ir;
        const wchar_t *sbase = arg;
        for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') sbase = q + 1;
        DictImportMeta meta = { dictName, dictLicense, pos != 0 };
        if (!DictImport_Run(arg, outPath, limit, &meta, &ir)) {
            Outf(out, ctx, L"%ls: error: %ls\n", sbase, ir.error[0] ? ir.error : L"cannot import");
            return 1;
        }
        Outf(out, ctx, L"wrote %ls - %d of %d rows (%d skipped)\n", outPath, ir.kept, ir.rows, ir.skipped);
        Outf(out, ctx, L"   next: rubrakey --build-dict \"%ls\" -o <name>.jdb\n", outPath);
        Outf(out, ctx, L"   note: the entries keep the licence of the file they came from\n");
        return 0;
    }

    // --import-klc: MSKLC 자판 원본을 우리 정적 자판으로 (RFC-0011a).
    if (!wcscmp(cmd, L"--import-klc")) {
        if (!outPath) return Usage(out, ctx);
        KlcImportResult kr;
        const wchar_t *sbase = arg;
        for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') sbase = q + 1;
        if (!EndsWith(outPath, L".rke")) { Outf(out, ctx, L"error: the output must be a .rke file\n"); return 2; }
        wchar_t tmp[MAX_PATH];
        _snwprintf(tmp, MAX_PATH, L"%ls.part.jmt", outPath); tmp[MAX_PATH - 1] = L'\0';
        if (!KlcImport_Run(arg, tmp, &kr)) {
            _wremove(tmp);
            Outf(out, ctx, L"%ls: error: %ls\n", sbase, kr.error[0] ? kr.error : L"cannot import");
            return 1;
        }
        {
            KlayDiag *d = (KlayDiag*)malloc(sizeof(KlayDiag));
            LayoutConfig lc; memset(&lc, 0, sizeof lc);
            bool ok = d && Klay_LoadLegacy(tmp, &lc, d, NULL) && d->errors == 0;
            free(d);
            int rc = ok ? WriteRkeChecked(&lc, NULL, outPath, out, ctx) : 1;
            if (ok) Config_FreeLayoutResources(&lc);
            _wremove(tmp);
            if (rc) return rc;
        }
        Outf(out, ctx, L"   '%ls', %d keys from %d rows\n", kr.name, kr.mapped, kr.rows);
        if (kr.deadKeys || kr.ligatures || kr.skipped)
            Outf(out, ctx, L"   not carried over: %d dead key(s), %d ligature(s), %d other\n",
                 kr.deadKeys, kr.ligatures, kr.skipped);
        Outf(out, ctx, L"   next: rubrakey --check \"%ls\"\n", outPath);
        return 0;
    }

    // --import-ngs: 날개셋 자판 파일(.key/.ist)의 글쇠 배열을 우리 자판으로 (RFC-0011b).
    if (!wcscmp(cmd, L"--import-ngs")) {
        if (!outPath) return Usage(out, ctx);
        NgsImportResult nr;
        const wchar_t *sbase = arg;
        for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') sbase = q + 1;
        if (!EndsWith(outPath, L".rke")) { Outf(out, ctx, L"error: the output must be a .rke file\n"); return 2; }
        wchar_t tmp[MAX_PATH];
        _snwprintf(tmp, MAX_PATH, L"%ls.part.jmt", outPath); tmp[MAX_PATH - 1] = L'\0';
        if (!NgsImport_Run(arg, tmp, &nr)) {
            _wremove(tmp);
            Outf(out, ctx, L"%ls: error: %ls\n", sbase, nr.error[0] ? nr.error : L"cannot import");
            return 1;
        }
        {
            KlayDiag *d = (KlayDiag*)malloc(sizeof(KlayDiag));
            LayoutConfig lc; memset(&lc, 0, sizeof lc);
            bool ok = d && Klay_LoadLegacy(tmp, &lc, d, NULL) && d->errors == 0;
            free(d);
            int rc = ok ? WriteRkeChecked(&lc, NULL, outPath, out, ctx) : 1;
            if (ok) Config_FreeLayoutResources(&lc);
            _wremove(tmp);
            if (rc) return rc;
        }
        Outf(out, ctx, L"   '%ls', %d of %d keys (%ls)\n", nr.name, nr.mapped, nr.keys,
             nr.hangul ? (nr.sebeol ? L"hangul, sebeol" : L"hangul, dubeol") : L"static layout");
        if (nr.guarded)
            Outf(out, ctx, L"   %d key(s) give a different jamo by slot - written as 'when' guards\n", nr.guarded);
        if (nr.formulas || nr.chars || nr.unknown)
            Outf(out, ctx, L"   not carried over: %d formula key(s), %d character key(s), %d unknown jamo\n",
                 nr.formulas, nr.chars, nr.unknown);
        if (nr.unknownList[0]) Outf(out, ctx, L"   unknown codes: %ls\n", nr.unknownList);
        Outf(out, ctx, L"   next: rubrakey --check \"%ls\"\n", outPath);
        return 0;
    }

    // 옛 .jmt 는 읽지 않는다 (RFC-0026 D2) — 옮기는 길을 알려 준다
    if ((!wcscmp(cmd, L"--build") || !wcscmp(cmd, L"--check") || !wcscmp(cmd, L"--export") || !wcscmp(cmd, L"--expand"))
        && arg[0] != L'@' && !EndsWith(arg, L".rke")) {
        Outf(out, ctx, L"%ls: not a .rke file. An old .jmt is converted with: rubrakey --convert \"%ls\"\n", BaseName(arg), arg);
        return 2;
    }

    // --build: 자판 원본을 구워 입력기가 읽을 파일(.rkk)을 만든다 (오너 결정 2026-09-23).
    if (!wcscmp(cmd, L"--build")) {
        wchar_t out2[MAX_PATH];
        if (!outPath) {   // -o 를 안 주면 원본 옆에 같은 이름으로
            if (!JLay_BuiltPath(arg, out2, MAX_PATH)) { Outf(out, ctx, L"error: --build needs a .rke file\n"); return 2; }
            outPath = out2;   // x.v<판>.rkk (판마다 이름이 다르다)
        }
        KlayDiag *bd = (KlayDiag*)malloc(sizeof(KlayDiag));
        if (!bd) return 1;
        const wchar_t *sbase = arg;
        for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') sbase = q + 1;
        bool ok2 = JLay_Build(arg, outPath, bd);
        if (bd->count) {
            wchar_t *txt = (wchar_t*)malloc(16384 * sizeof(wchar_t));
            if (txt) { Klay_DiagFormat(bd, sbase, txt, 16384); out(txt, ctx); free(txt); }
        }
        free(bd);
        if (!ok2) { Outf(out, ctx, L"%ls: not built\n", sbase); return 1; }
        Outf(out, ctx, L"built %ls\n", outPath);
        return 0;
    }
    // --build-dir: 폴더 안의 원본 가운데 산출물이 없거나 낡은 것을 굽는다 (설치 스크립트·관리 앱).
    if (!wcscmp(cmd, L"--build-dir")) {
        int built = 0, failed = 0;
        if (!JLay_BuildDir(arg, &built, &failed)) {
            Outf(out, ctx, L"%ls: no layouts to build\n", arg);
            return 0;
        }
        Outf(out, ctx, L"%ls: %d built, %d failed\n", arg, built, failed);
        return failed ? 1 : 0;
    }

    KlayDiag *d = (KlayDiag*)malloc(sizeof(KlayDiag));
    if (!d) return 1;
    KlayMeta m;
    LayoutConfig lc; memset(&lc, 0, sizeof(lc));
    bool ok = Klay_LoadEx(arg, &lc, d, &m);
    const wchar_t *base = arg;
    for (const wchar_t *q = arg; *q; q++) if (*q == L'\\' || *q == L'/') base = q + 1;

    if (!wcscmp(cmd, L"--check") && json) {
        out(L"{\"file\":\"", ctx);
        wchar_t e[400]; JsonStr(base, e, 400); out(e, ctx);
        Outf(out, ctx, L"\",\"ok\":%ls,\"errors\":%d,\"warnings\":%d,\"diagnostics\":[", ok ? L"true" : L"false", d->errors, d->warnings);
        for (int i = 0; i < d->count; i++) {
            const KlayDiagItem *it = &d->items[i];
            wchar_t f[200], msg[400], help[400];
            JsonStr(it->file[0] ? it->file : base, f, 200); JsonStr(it->message, msg, 400); JsonStr(it->help, help, 400);
            Outf(out, ctx, L"%ls{\"file\":\"%ls\",\"line\":%d,\"col\":%d,\"severity\":\"%ls\",\"code\":\"%ls\",\"message\":\"%ls\",\"help\":\"%ls\"}",
                 i ? L"," : L"", f, it->line, it->col, it->severity == KLAY_SEV_ERROR ? L"error" : L"warning", it->code, msg, help);
        }
        out(L"]}\n", ctx);
    } else if (d->count) {
        wchar_t *txt = (wchar_t*)malloc(16384 * sizeof(wchar_t));
        if (txt) { Klay_DiagFormat(d, base, txt, 16384); out(txt, ctx); free(txt); }
    }
    int rc = ok ? 0 : 1;
    if (!wcscmp(cmd, L"--check")) {
        if (ok && !json) {
            if (lc.type == LAYOUT_TYPE_SEQUENCE) {
                const SeqLayout *sl = (const SeqLayout*)lc.pSeqLayout;
                Outf(out, ctx, L"%ls: OK - %ls layout '%ls' with dictionary '%ls' (%d entries), %d warning(s)\n",
                     base, TypeName(lc.type), lc.name ? lc.name : L"", sl->dictFile, JDict_Count(sl->dict), d->warnings);
                // 후보 사전도 이름을 대 준다 — 자판을 고를 때 이것까지 전수로 보므로, 무엇을 보았는지
                // 말해 주어야 사전 팩을 쓴 사람이 제 사전이 실린 것을 확인할 수 있다.
                if (sl->cand)
                    Outf(out, ctx, L"   candidates: '%ls' (%d entries)%ls%ls\n", sl->candFile, JDict_Count(sl->cand),
                         JDict_License(sl->cand)[0] ? L" - " : L"", JDict_License(sl->cand));
            } else {
                Outf(out, ctx, L"%ls: OK - %ls layout '%ls', %d warning(s)\n", base, TypeName(lc.type), lc.name ? lc.name : L"", d->warnings);
            }
            // 입력기는 구운 자판만 읽는다 — 상태만 알려 주고 여기서 굽지는 않는다 (오너 결정 2026-09-23).
            wchar_t built[MAX_PATH];
            if (JLay_BuiltPath(arg, built, MAX_PATH)) {
                if (JLay_IsStale(built, arg))
                    Outf(out, ctx, L"%ls: not built yet (or older than the source) - run 'rubrakey --build %ls'\n", base, base);
                else
                    Outf(out, ctx, L"%ls: the built layout beside it is up to date\n", base);
            }
        }
    } else if (ok) {   // --expand / --export <file>: 다시 .rke 로 적는다 (주석은 없어진다)
        if (!outPath) rc = Usage(out, ctx);
        else if (!EndsWith(outPath, L".rke")) { Outf(out, ctx, L"error: the output must be a .rke file\n"); rc = 2; }
        else rc = PlaceRkeChecked(&lc, &m, NULL, arg, outPath, out, ctx);
    }
    if (ok) Config_FreeLayoutResources(&lc);
    free(d);
    return rc;
}
