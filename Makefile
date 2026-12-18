# RubraKey IME — 공개 저장소 빌드 (MinGW-w64 크로스 컴파일)
#   make            : dist/rubrakey.dll   (x64 TSF IME)
#   make win32      : dist/rubrakey32.dll (x86 — 32비트 앱용; TIP DLL은 호스트 비트수와 일치 필요)
#   make configapp  : dist/rubrakey.exe   (트레이 모니터링/설정 앱)
#   make cleanup    : dist/rubrakey-cleanup.exe (모든 판을 지우는 정리 도구 — 릴리스마다 함께 낸다)
# 내부 개발 타깃(네이티브 테스트·패키징 등)은 ops/private.mk 가 제공한다(공개 미러에서는 없으므로 무시).

CC = x86_64-w64-mingw32-gcc
CC32 = i686-w64-mingw32-gcc
CFLAGS = -Wall -Wextra -std=c2x -D_UNICODE -DUNICODE -O2
# -static/-static-libgcc: MinGW 런타임을 정적 포함 → IME DLL이 임의 호스트 프로세스에 자기완결 로드.
# -s: 배포용 심볼 스트립. --enable-stdcall-fixup: 32비트 .def 장식이름 별칭 경고 억제.
LDFLAGS = -shared -static -static-libgcc -s -Wl,--enable-stdcall-fixup -lole32 -loleaut32 -luuid -luiautomationcore -lcomctl32 -lcomdlg32 -lgdi32 -limm32 -ladvapi32

TARGET = dist/rubrakey.dll
SRCS = src/dllmain.c src/text_service.c src/register.c src/profile_langs.c src/lang_pick.c src/fsm.c src/layout.c src/edit_session.c src/commit_txn.c src/config.c src/langbar.c src/settings_ui.c src/settings_uia.c src/plugin_loader.c src/hanja_dict.c src/candidate_ui.c src/display_attr.c src/special_char.c src/hangul_layout.c src/chord.c src/chord_layout.c src/seq_layout.c src/jdict.c src/jlay.c src/klay_diag.c src/func_configure.c src/preedit_overlay.c src/code_input.c src/comp_path.c src/edit_verdict.c src/transition.c src/hanja_txn.c src/comp_inline.c src/comp_state.c src/compartment.c src/preserved_map.c src/preserved.c src/ui_element.c src/ui_client.c src/rbk_class.c src/popup_style.c src/popup_style_win.c src/cand_uia.c src/disk_version.c src/layout_icon_style.c src/icon_resample.c src/layout_icon.c
HEADERS = $(wildcard src/*.h)

# src/rubrakey.def: DllRegisterServer 등 진입점을 장식 없는 이름으로 export (32비트 regsvr32 필수)
DEF = src/rubrakey.def
# 리소스: 프로파일 아이콘 + 버전(VERSIONINFO). windres로 COFF 오브젝트 생성 후 링크.
RC = src/rubrakey.rc
RCDEP = src/rubrakey.rc src/rubrakey.ico src/version.h
WINDRES64 = x86_64-w64-mingw32-windres
WINDRES32 = i686-w64-mingw32-windres

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS) $(DEF) $(RCDEP)
	@mkdir -p dist
	$(WINDRES64) -I src $(RC) -O coff -o dist/rubrakey_res64.o
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(DEF) dist/rubrakey_res64.o $(LDFLAGS)

win32: dist/rubrakey32.dll
dist/rubrakey32.dll: $(SRCS) $(HEADERS) $(DEF) $(RCDEP)
	@mkdir -p dist
	$(WINDRES32) -I src -DRUBRAKEY_X86 $(RC) -O coff -o dist/rubrakey_res32.o
	$(CC32) $(CFLAGS) -o $@ $(SRCS) $(DEF) dist/rubrakey_res32.o $(LDFLAGS)

# 트레이 모니터링/설정 앱
APP_SRCS = src/tray_app.c src/setup_cmd.c src/install_acl.c src/config.c src/layout.c src/fsm.c src/hangul_layout.c src/hangul_parse.c \
           src/chord.c src/chord_layout.c src/chord_parse.c src/seq_layout.c src/seq_parse.c src/jdict.c src/jdict_build.c src/dict_import.c src/klc_import.c src/ngs_import.c src/utf8_write.c src/jlay.c src/jlay_build.c src/klay.c src/lowlay_lex.c src/lowlay_expr.c src/lowlay_parse.c src/rke_parse.c src/rke_write.c src/lowlay_check.c src/lowlay_build.c src/lowlay_chord.c src/klay_diag.c src/klay_src.c src/klay_cli.c src/plugin_loader.c src/settings_ui.c src/settings_uia.c src/ui_server.c src/disk_version.c src/popup_style.c src/popup_style_win.c src/rbk_class.c
configapp: dist/rubrakey.exe
dist/rubrakey.exe: $(APP_SRCS) src/rubrakey_app.rc src/rubrakey.ico src/version.h
	@mkdir -p dist
	$(WINDRES64) -I src src/rubrakey_app.rc -O coff -o dist/rubrakey_app_res.o
	$(CC) $(CFLAGS) -municode -mwindows -o $@ $(APP_SRCS) dist/rubrakey_app_res.o -static -static-libgcc -s -lgdi32 -lcomdlg32 -lcomctl32 -limm32 -lole32 -luuid -lshell32 -ladvapi32 -loleaut32 -luiautomationcore

# 정리 도구: 루브라키의 모든 판·설치기 없는 등록을 지운다. 루브라키 소스를 링크하지 않는 따로 된 GUI.
cleanup: dist/rubrakey-cleanup.exe
dist/rubrakey-cleanup.exe: src/cleanup_tool.c src/rubrakey_cleanup.rc src/rubrakey_cleanup.manifest src/rubrakey.ico src/version.h
	@mkdir -p dist
	$(WINDRES64) -I src src/rubrakey_cleanup.rc -O coff -o dist/rubrakey_cleanup_res.o
	$(CC) $(CFLAGS) -municode -mwindows -o $@ src/cleanup_tool.c dist/rubrakey_cleanup_res.o -static -static-libgcc -s -lmsi -lshell32 -lole32 -lcomctl32 -ladvapi32 -luser32 -lgdi32

# 빌드 산출물 + 재배포 데이터(redist/: 한자 데이터·자판)를 dist/에 모아 '설치할 파일들'을 만든다.
# 소스 빌드 사용자는 이 파일들을 관리자만 바꿀 수 있는 폴더에 복사하고 관리자로 rubrakey.exe --register.
stage: all win32 configapp
	cp redist/* dist/
	cp README.md README.ko.md LICENSE COPYRIGHT.md rke-format.md rke-format.ko.md dist/
	@echo "dist/ = the files to install: copy them to a folder only administrators can change, then run rubrakey.exe --register as administrator"

clean:
	rm -f $(TARGET) dist/rubrakey32.dll dist/rubrakey.exe dist/rubrakey-cleanup.exe dist/*_res*.o

.PHONY: all win32 configapp cleanup stage clean

# ── 내부 개발 타깃 (ops/private.mk 가 있으면 활성화) ────────────────────────────────────
-include ops/private.mk
