// lang_pick.h — 언어 프로필이 바뀔 때 고를 자판, 그리고 수식키 혼자 누르기 (RFC-0027 P2). Windows API 없이 돈다.
#pragma once
#include <stdbool.h>
#include <wchar.h>

typedef struct {
    int type;               // LayoutType (config.h)
    bool enabled;           // 전환 순환에 든다
    const wchar_t *name;    // 자판 이름 (기억은 번호가 아니라 이름으로 — 설정을 다시 읽으면 번호가 바뀐다)
} LangPickItem;

// 언어(profile_langs.h 의 번호)로 바뀔 때 갈 자판 번호, 그대로 두면 -1.
//   1) 그 언어에서 마지막에 쓴 자판(remembered, 이름)이 아직 켜져 있으면 그것.
//   2) 처음이면: 한국어는 그대로(-1, 지금까지의 동작). English 는 켜진 쿼티(PASSTHROUGH) → 켜진 한글 아닌 자판.
int LangPick_Layout(const LangPickItem *items, int n, int lang, const wchar_t *remembered);

// 수식키 하나를 혼자 눌렀다 뗐는가 (오른쪽 Ctrl = 한자 자리). 누른 동안 다른 키가 오면 무효.
//   자동 반복(같은 키가 계속 눌림)은 그대로 둔다.
typedef struct { bool armed; } ModTap;
void ModTap_Down(ModTap *t, unsigned vk, unsigned watch);
bool ModTap_Up(ModTap *t, unsigned vk, unsigned watch);   // true = 혼자 눌렀다 뗐다
bool ModTap_Peek(const ModTap *t, unsigned vk, unsigned watch);   // ModTap_Up 과 같은 답, 상태는 그대로 (Test 단계용)
// 좌우가 정해진 수식키 하나(VK_LSHIFT..VK_RMENU)인가 — 이런 키만으로 된 단축키는 누를 때가 아니라
// 혼자 눌렀다 뗄 때 동작한다(누를 때 먹으면 오른쪽 Alt+Tab 같은 조합이 앱에 가지 않는다).
bool ModTap_IsLoneModifier(unsigned vk);
