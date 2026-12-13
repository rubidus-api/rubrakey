#pragma once
// commit_txn.h — 확정 요청/완료 분리, 문자열 보류(세대 제한), 캐럿 probe 세대 검증 (RFC-0025 T1/C3, 순수 C23).
#include <stdbool.h>
#include <stddef.h>
#include <wchar.h>

#define RBK_COMMIT_CAP 192   // SeqResult.committed[192] / SeqState.conv[192] 와 같은 상한

typedef enum CommitOutcome {
    COMMIT_SYNC_OK = 0,       // 동기 실행으로 삽입 완료
    COMMIT_ASYNC_PENDING = 1, // 비동기 접수됨 (DoEditSession 완료/해제 콜백이 책임)
    COMMIT_REJECTED = 2,      // 요청 자체가 거절됨 (DoEditSession 미실행)
    COMMIT_EXEC_FAILED = 3    // 실행되었으나 삽입 실패, 또는 미실행 종료
} CommitOutcome;

// 요청 반환값(reqFailed/isAsync)과 실제 실행 상태(ran/execFailed)로 결과를 분리한다.
CommitOutcome CommitTxn_Classify(bool reqFailed, bool isAsync, bool ran, bool execFailed);

typedef void (*CommitRefFn)(void *ctx);

typedef struct CommitPending {
    wchar_t  text[RBK_COMMIT_CAP];
    void    *hwnd;
    void    *ctx;
    unsigned gen;
} CommitPending;

void CommitPending_Init(CommitPending *p);
void CommitPending_Clear(CommitPending *p, CommitRefFn releaseCtx);
void CommitPending_Set(CommitPending *p, const wchar_t *text, void *hwnd, void *ctx, unsigned gen,
                       CommitRefFn addRefCtx, CommitRefFn releaseCtx);
bool CommitPending_Matches(const CommitPending *p, const void *focusHwnd, const void *curCtx, unsigned curGen);
bool CommitPending_Take(CommitPending *p, const void *focusHwnd, const void *curCtx, unsigned curGen,
                        wchar_t *outBuf, size_t outCap, CommitRefFn releaseCtx);

typedef void (*CommitCompleteFn)(void *user, void *ctx, const wchar_t *text, unsigned gen, unsigned opId, bool ok);

typedef struct CommitSessionCore {
    wchar_t          text[RBK_COMMIT_CAP];
    unsigned         targetGen;
    unsigned         opId;
    bool             ran;
    bool             completed;
    bool             requestReturned;
    bool             active;
    bool             insertOk;
    long             hrExec;
    CommitCompleteFn onComplete;
    void            *user;
    void            *ctx;
} CommitSessionCore;

void          CommitSession_Init(CommitSessionCore *c, const wchar_t *text, unsigned targetGen, unsigned opId,
                                 CommitCompleteFn onComplete, void *user, void *ctx);
long          CommitSession_OnDoEdit(CommitSessionCore *c, bool insertSucceeded, long hrInsert);
CommitOutcome CommitSession_OnRequestReturn(CommitSessionCore *c, bool reqFailed, bool isAsync, long hrSession);
void          CommitSession_OnRelease(CommitSessionCore *c);

// C3 & §3: 후보창 세대·소유 문맥·오버플로우 없는 좌표 차이 검사.
bool CaretMove_ShouldCancel(bool candVisible, bool anchorValid, unsigned curCandGen, unsigned probeGen,
                            const void *curCandCtx, const void *probeCtx,
                            long anchorLeft, long anchorTop, long caretLeft, long caretTop, long slack);
