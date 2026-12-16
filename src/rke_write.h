#pragma once
// rke_write.h — 읽은 자판(표)을 .rke 원본으로 적는다 (RFC-0026 P1b).
//   옛 .jmt(1~4판)를 옮기는 `rubrakey --convert` 와 내보내기가 쓴다. 표에서 적으므로 어느 판이든 같다.
//   주석은 표에 없으므로 옮겨지지 않는다(배포 자판은 주석까지 옮기는 ops/tools/jmt2rke.py 로 옮겼다).
#include <stdbool.h>
#include <wchar.h>
#include "config.h"
#include "klay.h"

// lc 를 .rke 글월로. 성공하면 *out 에 malloc 한 글월(호출자가 free). 옮길 수 없는 것이 있으면 false 이고
//   diag 에 사유가 쌓인다(E-RKE-CONVERT). meta(NULL 허용)는 머리부(지은이·라이선스·판·설명).
bool Rke_Write(const LayoutConfig *lc, const KlayMeta *meta, wchar_t **out, KlayDiag *diag);

// 두 자판이 같은 일을 하는가 (옮긴 뒤의 자기 확인). 조합 글쇠의 비트 번호는 달라도 된다 —
//   글쇠 글자로 견준다. 1·2판 조합 자판은 옮기면 3판 판정을 쓰므로 그 차이(v3)는 보지 않는다.
bool Rke_SameLayout(const LayoutConfig *a, const LayoutConfig *b);
// 내장 자판(@ko_2bul @ko_3bul @en_qwerty @en_dvorak 의 이름)을 .rke 글월로. *out 은 malloc — 호출자가 free.
bool Rke_WriteBuiltin(const wchar_t *name, wchar_t **out, wchar_t *why, size_t whyCch);
