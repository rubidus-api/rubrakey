// profile_langs.h — 입력기를 어느 언어로 등록하나 (RFC-0027).
//   설치기가 고른 언어를 HKLM\SOFTWARE\RubraKey\Languages 에 적고(값 이름 = 언어 코드, DWORD 1),
//   등록하는 쪽(register.c)이 그 값으로 언어별 TSF 프로필을 등록·해제한다. 이 파일은 순수 판단만 — 시험이 돈다.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define PROFILE_LANGS_KEY L"SOFTWARE\\RubraKey\\Languages"

typedef struct {
    const wchar_t *code;     // 레지스트리 값 이름이자 설정의 언어 이름 ("ko", "en")
    unsigned short langid;   // Windows LANGID
} ProfileLang;

enum { PROFILE_LANG_KO = 0, PROFILE_LANG_EN = 1, PROFILE_LANG_COUNT = 2 };

extern const ProfileLang g_profileLangs[PROFILE_LANG_COUNT];

// 값 이름 → 언어 번호, 모르는 이름은 -1 (대소문자 무시).
int ProfileLangs_Index(const wchar_t *code);

// LANGID → 언어 번호, 우리 것이 아니면 -1.
int ProfileLangs_IndexOfLangId(unsigned short langid);

// 설치기가 적은 값들(이름과 DWORD)로 등록할 언어 비트(1u << 번호)를 정한다.
//   값이 0 이거나 모르는 이름은 무시한다. 고른 언어가 하나도 없으면 한국어 하나 — 키가 없던 옛 설치와 같고,
//   언어를 모두 뺀 설치에서도 입력기가 사라지지 않는다 (RFC-0027 §3).
unsigned ProfileLangs_Mask(const wchar_t *const *names, const unsigned *values, size_t n);
