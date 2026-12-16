#pragma once
#include "lowlay_parse.h"
#include <stdbool.h>
#include <wchar.h>

// ── .rke 자판 원본 (RFC-0026) ─────────────────────────────────────────────────
// 낱말은 빈칸으로 나뉘고, `.` 은 문장을 닫고 `,` 는 항목을 나눈다. 주석은 `rem` 부터 줄 끝까지.
// 글월을 한 번 훑으면서 바로 의미 단계가 읽는 폼(LowTree)을 만든다 — 표를 만드는 일과 뜻은
// lowlay_check · lowlay_build · chord_parse 한 곳에만 있다.
#define RKE_SRC_MAX   (1 << 20)      // 원본 글자 수 상한 (설치가 사용자 폴더 원본을 관리자로 굽는다)
#define RKE_TOK_MAX   200000         // 낱말 수 상한
#define RKE_WORD_MAX  511            // 낱말 하나의 글자 수 상한 (LOW_STR_MAX 와 맞춘다)

// 첫 문장이 `rke …` 인가 (주석과 빈칸은 건너뛴다).
bool Rke_Is(const wchar_t *src);
// 원본을 폼 트리로. 오류가 있으면 거짓이고 diag 에 사유가 쌓인다. out 은 성공·실패와 무관하게 LowTree_Free 로 푼다.
bool Rke_Parse(const wchar_t *src, LowTree *out, KlayDiag *diag);
