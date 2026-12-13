// commit_txn.c — 확정 요청/완료 상태 기계와 캐럿 이동 판정 (WinAPI 무의존, RFC-0025 T1/C3).
#include "commit_txn.h"
#include <limits.h>
#include <string.h>

static void CopyTrunc(wchar_t *dst, size_t cap, const wchar_t *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = L'\0'; return; }
    size_t i = 0;
    for (; i + 1 < cap && src[i] != L'\0'; i++) dst[i] = src[i];
    if (i + 1 == cap && src[i] != L'\0' && i > 0 && dst[i - 1] >= 0xD800 && dst[i - 1] <= 0xDBFF)
        i--;   // 잘린 끝이 상위 서로게이트면 함께 비운다
    dst[i] = L'\0';
}

CommitOutcome CommitTxn_Classify(bool reqFailed, bool isAsync, bool ran, bool execFailed) {
    if (ran) return execFailed ? COMMIT_EXEC_FAILED : COMMIT_SYNC_OK;
    if (reqFailed) return COMMIT_REJECTED;
    if (isAsync) return COMMIT_ASYNC_PENDING;
    return COMMIT_EXEC_FAILED;
}

void CommitPending_Init(CommitPending *p) {
    if (!p) return;
    memset(p, 0, sizeof *p);
}

void CommitPending_Clear(CommitPending *p, CommitRefFn releaseCtx) {
    if (!p) return;
    if (p->ctx && releaseCtx) releaseCtx(p->ctx);
    p->ctx = NULL;
    p->hwnd = NULL;
    p->gen = 0;
    p->text[0] = L'\0';
}

void CommitPending_Set(CommitPending *p, const wchar_t *text, void *hwnd, void *ctx, unsigned gen,
                       CommitRefFn addRefCtx, CommitRefFn releaseCtx) {
    if (!p) return;
    if (!text || !text[0] || (!hwnd && !ctx)) {
        CommitPending_Clear(p, releaseCtx);
        return;
    }
    if (ctx && addRefCtx) addRefCtx(ctx);   // 같은 ctx 재등록 시 refcount 0 도달 방지
    CommitPending_Clear(p, releaseCtx);
    CopyTrunc(p->text, RBK_COMMIT_CAP, text);
    p->hwnd = hwnd;
    p->ctx = ctx;
    p->gen = gen;
}

bool CommitPending_Matches(const CommitPending *p, const void *focusHwnd, const void *curCtx, unsigned curGen) {
    if (!p || !p->text[0] || !curCtx) return false;
    if (p->gen != curGen) return false;
    if (p->hwnd) return focusHwnd == p->hwnd;
    if (p->ctx) return curCtx == p->ctx;
    return false;
}

bool CommitPending_Take(CommitPending *p, const void *focusHwnd, const void *curCtx, unsigned curGen,
                        wchar_t *outBuf, size_t outCap, CommitRefFn releaseCtx) {
    if (!CommitPending_Matches(p, focusHwnd, curCtx, curGen)) return false;
    CopyTrunc(outBuf, outCap, p->text);
    CommitPending_Clear(p, releaseCtx);
    return outBuf && outBuf[0] != L'\0';
}

void CommitSession_Init(CommitSessionCore *c, const wchar_t *text, unsigned targetGen, unsigned opId,
                        CommitCompleteFn onComplete, void *user, void *ctx) {
    if (!c) return;
    memset(c, 0, sizeof *c);
    CopyTrunc(c->text, RBK_COMMIT_CAP, text);
    c->targetGen = targetGen;
    c->opId = opId;
    c->active = true;
    c->onComplete = onComplete;
    c->user = user;
    c->ctx = ctx;
}

long CommitSession_OnDoEdit(CommitSessionCore *c, bool insertSucceeded, long hrInsert) {
    if (!c) return 0;
    if (c->ran) return c->hrExec;   // 중복 DoEditSession 방어: 재삽입·중복 통지 금지
    c->ran = true;
    c->insertOk = insertSucceeded;
    c->hrExec = insertSucceeded ? 0 : (hrInsert < 0 ? hrInsert : -1);
    if (c->requestReturned && c->active && !c->completed) {
        c->completed = true;
        if (c->onComplete) c->onComplete(c->user, c->ctx, c->text, c->targetGen, c->opId, insertSucceeded);
    }
    return c->hrExec;
}

CommitOutcome CommitSession_OnRequestReturn(CommitSessionCore *c, bool reqFailed, bool isAsync, long hrSession) {
    if (!c) return COMMIT_EXEC_FAILED;
    c->requestReturned = true;
    bool execFailed = c->ran ? !c->insertOk : (hrSession < 0);
    CommitOutcome out = CommitTxn_Classify(reqFailed, isAsync, c->ran, execFailed);
    if (out != COMMIT_ASYNC_PENDING) c->completed = true;
    return out;
}

void CommitSession_OnRelease(CommitSessionCore *c) {
    if (!c) return;
    if (c->requestReturned && c->active && !c->completed) {
        c->completed = true;
        if (c->onComplete) c->onComplete(c->user, c->ctx, c->text, c->targetGen, c->opId, false);
    }
}

static bool ExceedsSlack(long a, long b, long slack) {
    if (slack < 0) return true;
    if (a >= b) {
        if (b >= 0 || a <= LONG_MAX + b) return (a - b) > slack;
        return true;
    }
    if (a >= 0 || b <= LONG_MAX + a) return (b - a) > slack;
    return true;
}

bool CaretMove_ShouldCancel(bool candVisible, bool anchorValid, unsigned curCandGen, unsigned probeGen,
                            const void *curCandCtx, const void *probeCtx,
                            long anchorLeft, long anchorTop, long caretLeft, long caretTop, long slack) {
    if (!candVisible || !anchorValid) return false;
    if (curCandGen != probeGen) return false;
    if (curCandCtx && curCandCtx != probeCtx) return false;
    return ExceedsSlack(caretLeft, anchorLeft, slack) || ExceedsSlack(caretTop, anchorTop, slack);
}
