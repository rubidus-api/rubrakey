// jdict.c — 읽기 전용 이진 사전: 매핑해서 그대로 읽고, 정렬된 키를 이진 탐색한다 (RFC-0016 P5).
//   파일 구조는 jdict.h 에 적혀 있다. 여기서는 (1) 열면서 범위를 검사하고, (2) 고를 때 전수 점검하고,
//   (3) 엔진이 묻는 세 가지(정확 일치·더 긴 후보·앞쪽 최장 일치)에 답한다.
#include "jdict.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>

#define JD_HEADER_BYTES 64
#define JD_REC_BYTES    12
#define JD_MAX_COUNT    JDICT_MAX_ENTRIES

typedef struct JDict {
    HANDLE   file, mapping;
    const unsigned char *base;
    size_t   size;
    unsigned count, kind, maxKeyLen, maxValLen, flags, crc;
    unsigned offIndex, offKeys, offVals, keyBytes, valBytes;
    unsigned offCosts;                  // 판 3 의 비용 블록 (없으면 0)
    unsigned offPos;                    // 판 4 의 품사 블록 (없으면 0) — 항목마다 u16 lid, u16 rid
    unsigned format;                    // 파일의 판
    // 꼬리의 이름/라이선스/판 — 파일에는 길이 붙은 문자열이라 형식은 원래 길이 제한이 없다.
    // 자리는 넉넉히 잡는다: 라이선스 한 줄에 출처와 전문 파일 이름이 함께 들어가야 한다
    // (오너 지적 2026-09-24). 사전 하나에 1KB 도 안 되는 값이다.
    wchar_t  name[128], license[256], version[64];
} JDict;

static unsigned Rd32(const unsigned char *p) {   // 리틀엔디안 — 파일이 어느 기계에서 구워졌든 같게 읽는다
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}
static unsigned Rd16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static bool g_lightOpen;   // 가벼운 열기 (입력기 DLL, RFC-0020 F3)
void JDict_SetLightOpen(bool on) { g_lightOpen = on; }

static const unsigned char *RecAt(const JDict *d, int i) { return d->base + d->offIndex + (size_t)i * JD_REC_BYTES; }
// 항목 하나의 범위는 **읽을 때마다** 확인한다 (RFC-0020 F3): 입력기는 열 때 색인을 전수로 훑지 않으므로(가벼운 열기),
//   상한 항목은 빈 키·빈 값으로 보인다 — 엉뚱한 후보가 될 뿐 파일 밖을 읽지 않는다. 몇 번의 비교라 값싸다.
static const char *KeyAt(const JDict *d, int i, int *len) {
    const unsigned char *r = RecAt(d, i);
    unsigned ko = Rd32(r), kl = Rd16(r + 8);
    if (kl == 0 || kl > d->maxKeyLen || ko > d->keyBytes || ko + kl > d->keyBytes) { *len = 0; return (const char *)(d->base + d->offKeys); }
    *len = (int)kl;
    return (const char *)(d->base + d->offKeys + ko);
}
static const jdchar *ValAt(const JDict *d, int i, int *len) {
    const unsigned char *r = RecAt(d, i);
    unsigned vo = Rd32(r + 4), vl = Rd16(r + 10);
    if (vl == 0 || vl > JDICT_MAX_VALUE || vo > d->valBytes || vo + vl * 2u > d->valBytes || (vo & 1u) != 0) {
        *len = 0; return (const jdchar *)(const void *)(d->base + d->offVals);
    }
    *len = (int)vl;
    return (const jdchar *)(const void *)(d->base + d->offVals + vo);
}

// 찾는 키를 UTF-8 로 (순차 사전의 키는 ASCII 이지만, 다른 종류를 대비해 한 곳에서 변환한다)
static int KeyToUtf8(const wchar_t *key, char *out, int cap) {
    int n = 0;
    for (const wchar_t *p = key; *p; p++) {
        unsigned cp = (unsigned)*p;
        if (cp >= 0xD800 && cp <= 0xDBFF && p[1] >= 0xDC00 && p[1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + ((unsigned)p[1] - 0xDC00); p++;
        }
        if (cp < 0x80) { if (n + 1 > cap) return -1; out[n++] = (char)cp; }
        else if (cp < 0x800) { if (n + 2 > cap) return -1; out[n++] = (char)(0xC0 | (cp >> 6)); out[n++] = (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { if (n + 3 > cap) return -1; out[n++] = (char)(0xE0 | (cp >> 12)); out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[n++] = (char)(0x80 | (cp & 0x3F)); }
        else { if (n + 4 > cap) return -1; out[n++] = (char)(0xF0 | (cp >> 18)); out[n++] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[n++] = (char)(0x80 | (cp & 0x3F)); }
    }
    return n;
}
// 바이트 사전식 비교 (짧은 쪽이 앞) — 구울 때와 찾을 때가 같은 규칙을 써야 한다
static int CmpBytes(const char *a, int an, const char *b, int bn) {
    int n = an < bn ? an : bn;
    int c = n ? memcmp(a, b, (size_t)n) : 0;
    if (c) return c;
    return an == bn ? 0 : (an < bn ? -1 : 1);
}
// key 이상인 첫 항목의 자리 (없으면 count)
static int LowerBound(const JDict *d, const char *key, int klen) {
    int lo = 0, hi = (int)d->count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2, mlen = 0;
        const char *mk = KeyAt(d, mid, &mlen);
        if (CmpBytes(mk, mlen, key, klen) < 0) lo = mid + 1; else hi = mid;
    }
    return lo;
}

int JDict_MaxKeyBytes(int kind) {
    return kind == JDICT_KIND_CANDIDATES ? JDICT_MAX_KEY_CANDIDATES : JDICT_MAX_KEY;
}

// ── 열기 ───────────────────────────────────────────────────────────────────────────
static bool CheckLayout(JDict *d) {
    const unsigned char *h = d->base;
    if (d->size < JD_HEADER_BYTES) return false;
    if (Rd32(h + 56) != (unsigned)d->size) return false;          // 잘렸거나 덧붙었다
    d->count     = Rd32(h + 16);
    d->offIndex  = Rd32(h + 20);
    d->offKeys   = Rd32(h + 24);
    d->offVals   = Rd32(h + 28);
    d->keyBytes  = Rd32(h + 32);
    d->valBytes  = Rd32(h + 36);
    d->maxKeyLen = Rd32(h + 40);
    d->maxValLen = Rd32(h + 44);
    d->flags     = Rd32(h + 48);
    d->crc       = Rd32(h + 52);
    if (d->count == 0 || d->count > JD_MAX_COUNT) return false;
    unsigned maxKey = (unsigned)JDict_MaxKeyBytes((int)d->kind);
    if (d->maxKeyLen == 0 || d->maxKeyLen > maxKey) return false;
    if (d->maxValLen == 0 || d->maxValLen > JDICT_MAX_VALUE) return false;
    // 판 1 의 자리는 고정이다 — 이 배치가 아니면 우리가 구운 파일이 아니다
    if (d->offIndex != JD_HEADER_BYTES) return false;
    if (d->offKeys != d->offIndex + d->count * JD_REC_BYTES) return false;
    // 32비트로 더하면 헤더의 큰 값이 한 바퀴 돌아 검사를 빠져나간다 — 64비트로 더하고, 블록이 파일 안에 드는지 본다
    unsigned long long keysEnd = (unsigned long long)d->offKeys + d->keyBytes;
    if (keysEnd > d->size) return false;
    if ((unsigned long long)d->offVals != ((keysEnd + 1ull) & ~1ull)) return false;
    if ((d->valBytes & 1u) != 0) return false;
    unsigned long long metaEnd = (unsigned long long)d->offVals + d->valBytes;
    if (metaEnd > d->size) return false;
    unsigned offMeta = (unsigned)metaEnd;
    // 색인 전수 범위 검사 — 도구·시험은 한다. 입력기(가벼운 열기, RFC-0020 F3)는 건너뛴다: 50만 항목이면 색인만 6MB 이고
    //   그걸 앱마다 다 읽어 들였다. 항목의 범위는 KeyAt/ValAt 이 읽을 때마다 본다.
    for (unsigned i = 0; !g_lightOpen && i < d->count; i++) {
        const unsigned char *r = d->base + d->offIndex + (size_t)i * JD_REC_BYTES;
        unsigned ko = Rd32(r), vo = Rd32(r + 4), kl = Rd16(r + 8), vl = Rd16(r + 10);
        if (kl == 0 || kl > maxKey || vl == 0 || vl > JDICT_MAX_VALUE) return false;
        if (ko > d->keyBytes || ko + kl > d->keyBytes) return false;
        if (vo > d->valBytes || vo + vl * 2u > d->valBytes || (vo & 1u) != 0) return false;
    }
    // 꼬리의 이름/라이선스/판 (각각 u16 길이 + UTF-16LE)
    unsigned cap[3] = { 128, 256, 64 };
    wchar_t *out[3] = { d->name, d->license, d->version };
    unsigned at = offMeta;
    for (int f = 0; f < 3; f++) {
        out[f][0] = L'\0';
        if (at + 2 > d->size) return false;
        unsigned len = Rd16(d->base + at);
        at += 2;
        if (at + len * 2u > d->size) return false;
        unsigned keep = len < cap[f] - 1 ? len : cap[f] - 1;
        for (unsigned i = 0; i < keep; i++) out[f][i] = (wchar_t)Rd16(d->base + at + i * 2u);
        out[f][keep] = L'\0';
        at += len * 2u;
    }
    d->offCosts = 0;
    d->offPos = 0;
    if ((d->flags & JDICT_FLAG_POS) && !(d->flags & JDICT_FLAG_COSTS)) return false;   // 품사는 비용과 함께만
    if (d->flags & JDICT_FLAG_COSTS) {   // 판 3: 꼬리 뒤에 항목마다 u16 비용, 판 4: 그 뒤에 항목마다 u16 lid·rid
        if (d->format < 3 || d->kind != JDICT_KIND_CANDIDATES || (at & 1u) != 0) return false;
        size_t want = (size_t)at + (size_t)d->count * 2u;
        if (d->flags & JDICT_FLAG_POS) {
            if (d->format < 4) return false;
            d->offPos = (unsigned)want;
            want += (size_t)d->count * 4u;
        }
        if (want != d->size) return false;
        d->offCosts = at;
        return true;
    }
    return at == d->size;
}

JDict *JDict_Open(const wchar_t *path, JDictError *err) {
    JDictError dummy;
    if (!err) err = &dummy;
    *err = JDICT_OK;
    JDict *d = (JDict *)calloc(1, sizeof(JDict));
    if (!d) { *err = JDICT_E_MEMORY; return NULL; }
    d->file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (d->file == INVALID_HANDLE_VALUE) { free(d); *err = JDICT_E_OPEN; return NULL; }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(d->file, &sz) || sz.QuadPart < JD_HEADER_BYTES || sz.QuadPart > 0x7FFFFFFF) {
        CloseHandle(d->file); free(d); *err = JDICT_E_LAYOUT; return NULL;
    }
    d->size = (size_t)sz.QuadPart;
    d->mapping = CreateFileMappingW(d->file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!d->mapping) { CloseHandle(d->file); free(d); *err = JDICT_E_OPEN; return NULL; }
    d->base = (const unsigned char *)MapViewOfFile(d->mapping, FILE_MAP_READ, 0, 0, 0);
    if (!d->base) { CloseHandle(d->mapping); CloseHandle(d->file); free(d); *err = JDICT_E_OPEN; return NULL; }
    if (memcmp(d->base, "JMTDICT\0", 8) != 0) { JDict_Close(d); *err = JDICT_E_MAGIC; return NULL; }
    unsigned fv = Rd32(d->base + 8);
    if (fv < JDICT_FORMAT_MIN || fv > JDICT_FORMAT_VERSION) { JDict_Close(d); *err = JDICT_E_VERSION; return NULL; }
    d->kind = Rd32(d->base + 12);   // 자리 검사는 종류마다 다른 키 한도를 쓴다
    d->format = fv;
    if (!CheckLayout(d)) { JDict_Close(d); *err = JDICT_E_LAYOUT; return NULL; }
    return d;
}

void JDict_Close(JDict *d) {
    if (!d) return;
    if (d->base) UnmapViewOfFile(d->base);
    if (d->mapping) CloseHandle(d->mapping);
    if (d->file && d->file != INVALID_HANDLE_VALUE) CloseHandle(d->file);
    free(d);
}

int            JDict_Count(const JDict *d)     { return d ? (int)d->count : 0; }
int            JDict_Kind(const JDict *d)      { return d ? (int)d->kind : 0; }
int            JDict_MaxKeyLen(const JDict *d) { return d ? (int)d->maxKeyLen : 0; }
const wchar_t *JDict_Name(const JDict *d)      { return d ? d->name : L""; }
const wchar_t *JDict_License(const JDict *d)   { return d ? d->license : L""; }

const wchar_t *JDict_ErrorText(JDictError e) {
    switch (e) {
        case JDICT_OK:         return L"ok";
        case JDICT_E_OPEN:     return L"the dictionary file cannot be opened";
        case JDICT_E_MAGIC:    return L"this is not a RubraKey dictionary file";
        case JDICT_E_VERSION:  return L"this dictionary was built for a newer RubraKey";
        case JDICT_E_LAYOUT:   return L"the dictionary file is damaged (its parts do not fit the file)";
        case JDICT_E_CRC:      return L"the dictionary content does not match its checksum";
        case JDICT_E_ORDER:    return L"the dictionary entries are not in order";
        case JDICT_E_KEY:      return L"the dictionary has a key this engine cannot type";
        case JDICT_E_MEMORY:   return L"out of memory";
    }
    return L"unknown error";
}

// ── 전수 점검 (자판을 고를 때 한 번) ───────────────────────────────────────────────
// 표 방식 CRC-32/IEEE (불변 정적 표 — 동시 최초 호출 경합 없음, RFC-0025 C1).
static const unsigned kCrc32Tbl[256] = {
    0x00000000u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu, 0xE963A535u, 0x9E6495A3u,
    0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u, 0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u,
    0x1DB71064u, 0x6AB020F2u, 0xF3B97148u, 0x84BE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
    0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u, 0xFA0F3D63u, 0x8D080DF5u,
    0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u, 0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu,
    0x35B5A8FAu, 0x42B2986Cu, 0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
    0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u, 0xCFBA9599u, 0xB8BDA50Fu,
    0x2802B89Eu, 0x5F058808u, 0xC60CD9B2u, 0xB10BE924u, 0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du,
    0x76DC4190u, 0x01DB7106u, 0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
    0x7807C9A2u, 0x0F00F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du, 0x91646C97u, 0xE6635C01u,
    0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu, 0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u,
    0x65B0D9C6u, 0x12B7E950u, 0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
    0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u, 0xA4D1C46Du, 0xD3D6F4FBu,
    0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u, 0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u,
    0x5005713Cu, 0x270241AAu, 0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
    0x5EDEF90Eu, 0x29D9C998u, 0xB0D09822u, 0xC7D7A8B4u, 0x59B33D17u, 0x2EB40D81u, 0xB7BD5C3Bu, 0xC0BA6CADu,
    0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au, 0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u,
    0xE3630B12u, 0x94643B84u, 0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
    0xF00F9344u, 0x8708A3D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu, 0x196C3671u, 0x6E6B06E7u,
    0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu, 0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u,
    0xD6D6A3E8u, 0xA1D1937Eu, 0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
    0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u, 0x316E8EEFu, 0x4669BE79u,
    0xCB61B38Cu, 0xBC66831Au, 0x256FD2A0u, 0x5268E236u, 0xCC0C7795u, 0xBB0B4703u, 0x220216B9u, 0x5505262Fu,
    0xC5BA3BBEu, 0xB2BD0B28u, 0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
    0x9B64C2B0u, 0xEC63F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu, 0x72076785u, 0x05005713u,
    0x95BF4A82u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u, 0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u,
    0x86D3D2D4u, 0xF1D4E242u, 0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
    0x88085AE6u, 0xFF0F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u, 0x616BFFD3u, 0x166CCF45u,
    0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u, 0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu,
    0xAED16A4Au, 0xD9D65ADCu, 0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
    0xBDBDF21Cu, 0xCABAC28Au, 0x53B39330u, 0x24B4A3A6u, 0xBAD03605u, 0xCDD70693u, 0x54DE5729u, 0x23D967BFu,
    0xB3667A2Eu, 0xC4614AB8u, 0x5D681B02u, 0x2A6F2B94u, 0xB40BBE37u, 0xC30C8EA1u, 0x5A05DF1Bu, 0x2D02EF8Du
};
unsigned JDict_Crc32(const void *data, unsigned long len) {
    const unsigned char *p = (const unsigned char *)data;
    unsigned c = 0xFFFFFFFFu;
    for (unsigned long i = 0; i < len; i++) c = kCrc32Tbl[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

bool JDict_Verify(const JDict *d, JDictError *err) {
    JDictError dummy;
    if (!err) err = &dummy;
    *err = JDICT_OK;
    if (!d) { *err = JDICT_E_LAYOUT; return false; }
    if (JDict_Crc32(d->base + JD_HEADER_BYTES, (unsigned long)(d->size - JD_HEADER_BYTES)) != d->crc) { *err = JDICT_E_CRC; return false; }
    int prevLen = 0;
    const char *prev = NULL;
    for (unsigned i = 0; i < d->count; i++) {
        int klen = 0;
        const char *k = KeyAt(d, (int)i, &klen);
        int cmp = prev ? CmpBytes(prev, prevLen, k, klen) : -1;
        // 순차 사전은 키가 꼭 커져야 하고, 후보 사전은 같은 키가 이어질 수 있다 (§6.4)
        if (cmp > 0 || (cmp == 0 && d->kind != JDICT_KIND_CANDIDATES)) { *err = JDICT_E_ORDER; return false; }
        if (d->kind == JDICT_KIND_SEQUENCE)
            for (int j = 0; j < klen; j++)
                if ((unsigned char)k[j] < 0x21 || (unsigned char)k[j] > 0x7E) { *err = JDICT_E_KEY; return false; }
        prev = k; prevLen = klen;
    }
    return true;
}

// ── 찾기 ───────────────────────────────────────────────────────────────────────────
int JDict_CopyValue(const jdchar *val, int valLen, wchar_t *out, int cap) {
    if (!val || !out || valLen < 0 || valLen + 1 > cap) return -1;
    const unsigned char *p = (const unsigned char *)val;
    for (int i = 0; i < valLen; i++) out[i] = (wchar_t)Rd16(p + (size_t)i * 2u);
    out[valLen] = L'\0';
    return valLen;
}

bool JDict_Exact(const JDict *d, const wchar_t *key, const jdchar **val, int *valLen) {
    if (!d || !key || !*key) return false;
    char kb[JDICT_MAX_KEY_CANDIDATES + 4];
    int kn = KeyToUtf8(key, kb, (int)sizeof(kb));
    if (kn <= 0) return false;
    int at = LowerBound(d, kb, kn);
    if (at >= (int)d->count) return false;
    int klen = 0;
    const char *k = KeyAt(d, at, &klen);
    if (klen != kn || memcmp(k, kb, (size_t)kn) != 0) return false;
    if (val || valLen) {
        int vlen = 0;
        const jdchar *v = ValAt(d, at, &vlen);
        if (val) *val = v;
        if (valLen) *valLen = vlen;
    }
    return true;
}

bool JDict_Candidates(const JDict *d, const wchar_t *key, int *first, int *count) {
    if (!d || !key || !*key) return false;
    char kb[JDICT_MAX_KEY_CANDIDATES + 4];
    int kn = KeyToUtf8(key, kb, (int)sizeof(kb));
    if (kn <= 0) return false;
    int at = LowerBound(d, kb, kn);
    int n = 0;
    while (at + n < (int)d->count) {   // 같은 키가 이어지는 만큼이 후보다 (구울 때 차례를 지킨다)
        int klen = 0;
        const char *k = KeyAt(d, at + n, &klen);
        if (klen != kn || memcmp(k, kb, (size_t)kn) != 0) break;
        n++;
    }
    if (n == 0) return false;
    if (first) *first = at;
    if (count) *count = n;
    return true;
}

int JDict_Completions(const JDict *d, const wchar_t *key, int *out, int max, int scanLimit) {
    if (!d || !key || !*key || !out || max <= 0) return 0;
    char kb[JDICT_MAX_KEY_CANDIDATES + 4];
    int kn = KeyToUtf8(key, kb, (int)sizeof(kb));
    if (kn <= 0) return 0;
    int at = LowerBound(d, kb, kn), n = 0;
    int bestCost[64];
    if (max > 64) max = 64;
    for (int i = at, seen = 0; i < (int)d->count && seen < scanLimit; i++, seen++) {
        int klen = 0;
        const char *k = KeyAt(d, i, &klen);
        if (klen < kn || memcmp(k, kb, (size_t)kn) != 0) break;   // 앞부분이 다르면 구간이 끝났다
        if (klen == kn) continue;                                 // 같은 키는 읽기 그대로의 후보다 (여기 아님)
        int c = d->offCosts ? (int)Rd16(d->base + d->offCosts + (size_t)i * 2u) : seen;
        if (n < max) { out[n] = i; bestCost[n] = c; n++; }
        else if (c < bestCost[n - 1]) { out[n - 1] = i; bestCost[n - 1] = c; }
        else continue;
        for (int j = n - 1; j > 0 && bestCost[j] < bestCost[j - 1]; j--) {   // 싼 차례로 끼워 넣기
            int tc = bestCost[j]; bestCost[j] = bestCost[j - 1]; bestCost[j - 1] = tc;
            int ti = out[j]; out[j] = out[j - 1]; out[j - 1] = ti;
        }
    }
    return n;
}

bool JDict_HasCosts(const JDict *d) { return d && d->offCosts != 0; }
bool JDict_HasPos(const JDict *d) { return d && d->offPos != 0; }
bool JDict_PosAt(const JDict *d, int index, int *lid, int *rid) {
    if (!d || !d->offPos || index < 0 || index >= (int)d->count) return false;
    const unsigned char *p = d->base + d->offPos + (size_t)index * 4u;
    *lid = (int)Rd16(p); *rid = (int)Rd16(p + 2);
    return true;
}

// ── 연결 비용 파일 (.jdc, RFC-0022) ───────────────────────────────────────────────────
//   머리 32바이트: "JMTCONN\0" | 판(1·2) | N | 단위 | crc32(머리 뒤 전부) | 파일 크기 | 예약, 그 뒤 N×N 바이트 [rid][lid].
//   값 × 단위 = 비용. 매핑해 두고 범위를 보며 읽는다(범위 밖 id 는 가장 비싸게).
//   판 2 (0.73.0, 문절 편집): 표 뒤에 품사 종류 N 바이트(JCONN_CLASS_*) — 낱말을 문절로 묶는 데 쓴다. 판 1 은 종류가 없다.
typedef struct JConn { HANDLE file, mapping; const unsigned char *base; size_t size; unsigned n, step, crc; bool cls; } JConn;
void JConn_Close(JConn *c) {
    if (!c) return;
    if (c->base) UnmapViewOfFile(c->base);
    if (c->mapping) CloseHandle(c->mapping);
    if (c->file && c->file != INVALID_HANDLE_VALUE) CloseHandle(c->file);
    free(c);
}
JConn *JConn_Open(const wchar_t *path, bool verify, JDictError *err) {
    JDictError dummy;
    if (!err) err = &dummy;
    JConn *c = (JConn *)calloc(1, sizeof(JConn));
    if (!c) { *err = JDICT_E_MEMORY; return NULL; }
    c->file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (c->file == INVALID_HANDLE_VALUE) { free(c); *err = JDICT_E_OPEN; return NULL; }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(c->file, &sz) || sz.QuadPart < 32 || sz.QuadPart > 0x7FFFFFFF) { CloseHandle(c->file); free(c); *err = JDICT_E_LAYOUT; return NULL; }
    c->size = (size_t)sz.QuadPart;
    c->mapping = CreateFileMappingW(c->file, NULL, PAGE_READONLY, 0, 0, NULL);
    c->base = c->mapping ? (const unsigned char *)MapViewOfFile(c->mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!c->base) { JConn_Close(c); *err = JDICT_E_OPEN; return NULL; }
    if (memcmp(c->base, "JMTCONN\0", 8) != 0) { JConn_Close(c); *err = JDICT_E_MAGIC; return NULL; }
    unsigned ver = Rd32(c->base + 8);
    if (ver != 1 && ver != 2) { JConn_Close(c); *err = JDICT_E_VERSION; return NULL; }
    c->cls = ver == 2;
    c->n = Rd32(c->base + 12); c->step = Rd32(c->base + 16); c->crc = Rd32(c->base + 20);
    if (c->n == 0 || c->n > 8192 || c->step == 0 || c->step > 1024 || Rd32(c->base + 24) != c->size
        || (size_t)32 + (size_t)c->n * c->n + (c->cls ? c->n : 0) != c->size) { JConn_Close(c); *err = JDICT_E_LAYOUT; return NULL; }
    if (verify && JDict_Crc32(c->base + 32, (unsigned long)(c->size - 32)) != c->crc) { JConn_Close(c); *err = JDICT_E_CRC; return NULL; }
    return c;
}
int JConn_Ids(const JConn *c) { return c ? (int)c->n : 0; }
bool JConn_HasClass(const JConn *c) { return c && c->cls; }
int JConn_Class(const JConn *c, int id) {
    if (!c || !c->cls || id < 0 || (unsigned)id >= c->n) return 0;
    return c->base[32 + (size_t)c->n * c->n + (size_t)id];
}
int JConn_Cost(const JConn *c, int rid, int lid) {
    if (!c || rid < 0 || lid < 0 || (unsigned)rid >= c->n || (unsigned)lid >= c->n) return 255 * (c ? (int)c->step : 64);
    return (int)c->base[32 + (size_t)rid * c->n + (size_t)lid] * (int)c->step;
}
int JDict_CostAt(const JDict *d, int index) {
    if (!d || !d->offCosts || index < 0 || index >= (int)d->count) return -1;
    return (int)Rd16(d->base + d->offCosts + (size_t)index * 2u);
}

bool JDict_CandidateAt(const JDict *d, int index, const jdchar **val, int *valLen) {
    if (!d || index < 0 || index >= (int)d->count) return false;
    int vlen = 0;
    const jdchar *v = ValAt(d, index, &vlen);
    if (val) *val = v;
    if (valLen) *valLen = vlen;
    return true;
}

bool JDict_HasLonger(const JDict *d, const wchar_t *key) {
    if (!d || !key || !*key) return false;
    char kb[JDICT_MAX_KEY_CANDIDATES + 4];
    int kn = KeyToUtf8(key, kb, (int)sizeof(kb));
    if (kn <= 0) return false;
    int at = LowerBound(d, kb, kn);
    // 같은 키가 있으면 그 다음부터 — 접두가 같고 더 긴 것은 바로 뒤에 온다 (바이트 정렬)
    if (at < (int)d->count) {
        int klen = 0;
        const char *k = KeyAt(d, at, &klen);
        if (klen == kn && memcmp(k, kb, (size_t)kn) == 0) at++;
    }
    if (at >= (int)d->count) return false;
    int klen = 0;
    const char *k = KeyAt(d, at, &klen);
    return klen > kn && memcmp(k, kb, (size_t)kn) == 0;
}

bool JDict_LongestPrefix(const JDict *d, const wchar_t *buf, int *keyLen,
                         const jdchar **val, int *valLen) {
    if (!d || !buf || !*buf) return false;
    int n = (int)wcslen(buf);
    if (n > (int)d->maxKeyLen) n = (int)d->maxKeyLen;
    // 긴 쪽부터 정확 일치로 물어본다 — 키 길이 한도가 32 라 최악도 32번의 이진 탐색이다.
    wchar_t probe[JDICT_MAX_KEY + 1];
    for (int len = n; len >= 1; len--) {
        if (len > JDICT_MAX_KEY) continue;
        wmemcpy(probe, buf, (size_t)len);
        probe[len] = L'\0';
        if (JDict_Exact(d, probe, val, valLen)) {
            if (keyLen) *keyLen = len;
            return true;
        }
    }
    return false;
}
