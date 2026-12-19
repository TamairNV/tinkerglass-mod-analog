/* N3 keep-awake logic (awake_n3.h) on the host: fake idle manager, display UI queue and symbols.
 * Same scenarios as the hardware handover harness, each in a fresh child process. */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define TG_TUNE_LAYOUT 2
#define TG_SERVICE_DISPLAY 1
#define AWAKE_POST_STALE_MS 20
#define TG_LOG(...) ((void)0)
typedef struct { int (*ui_post)(void (*)(void *), void *); } tg_display_api;

static int state, reasons, busy, leaves, available = 1, reject, defer, posts;
static void (*queued[8])(void *);
static int nqueued;
static void flush(void)
{
    while (nqueued) {
        void (*f)(void *) = queued[0];
        memmove(queued, queued + 1, (size_t)(--nqueued) * sizeof *queued);
        f(NULL);
    }
}
static void *object(void *x, void *y) { (void)x; (void)y; return &state; }
static int status(void *p) { (void)p; return state; }
static int why(void *p) { (void)p; return reasons; }
static void enter(void *p) { (void)p; busy++; state = 3; }
static void leave(void *p) { (void)p; leaves++; state = 0; }
static void *tg_sym(const char *name)
{
    if (!available) return NULL;
    if (!strcmp(name, "EwGetAutoObject")) return (void *)object;
    if (!strcmp(name, "MxPowerManagementIdleManager_OnGetState")) return (void *)status;
    if (!strcmp(name, "MxPowerManagementIdleManager_onBecomeBusy")) return (void *)enter;
    if (!strcmp(name, "MxPowerManagementIdleManager_onLeaveBusy")) return (void *)leave;
    if (!strcmp(name, "MxPowerManagementIdleManager_Busy")) return (void *)why;
    if (!strcmp(name, "DuPowerManagementgIdleManager") || !strcmp(name, "__vmt_DuPowerManagementIdleManager")) return &state;
    return NULL;
}
static int post(void (*fn)(void *), void *arg)
{
    posts++;
    if (reject) return -1;
    if (defer) { queued[nqueued++] = fn; return 0; }
    fn(arg);
    return 0;
}
static tg_display_api display = { post };
static void *service(int id, int v) { (void)id; (void)v; return &display; }
static struct { void *(*service_get)(int, int); } host = { service }, *H = &host;

#include "../awake_n3.h"

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

static int case_normal_on_off(void)
{
    int fails = 0;
    awake_step(1); awake_step(1); awake_step(0);
    CHECK(busy == 1 && leaves == 1, "one busy and one leave");
    return fails;
}
static int case_screensaver_recur(void)
{
    int fails = 0;
    awake_step(1); state = 1; awake_step(1);
    CHECK(busy == 2 && state == 3, "re-busy after the screensaver returns");
    return fails;
}
static int case_post_rejected(void)
{
    int fails = 0;
    reject = 1; awake_step(1); reject = 0; awake_step(1);
    CHECK(busy == 1 && state == 3, "retried after the queue rejected the post");
    return fails;
}
static int case_delayed_symbols(void)
{
    int fails = 0;
    available = 0; awake_step(1); available = 1;
    for (int i = 0; i < 80; i++) awake_step(1);
    CHECK(busy == 1 && state == 3, "recovered once the symbols appeared");
    return fails;
}
static int case_other_busy_reason(void)
{
    int fails = 0;
    awake_step(1); reasons = 1; awake_step(0);
    CHECK(busy == 1 && leaves == 0, "another DJI busy reason is never cleared");
    return fails;
}
static int case_stale_hold(void)
{
    int fails = 0;
    awake_step(1); state = 0; awake_step(0); state = 3; reasons = 1; awake_step(0);
    CHECK(leaves == 0, "stale ownership does not leave someone else's busy state");
    return fails;
}
static int case_already_busy(void)
{
    int fails = 0;
    state = 3; reasons = 1; awake_step(1); awake_step(0);
    CHECK(busy == 0 && leaves == 0, "a busy state we never took is left alone");
    return fails;
}
static int case_queued_on_off(void)
{
    int fails = 0;
    defer = 1; awake_step(1); awake_step(0); flush(); defer = 0;
    CHECK(busy == 0 && leaves == 0, "on then off queued together never becomes busy");
    awake_step(1);
    CHECK(busy == 1, "and can still become busy afterwards");
    return fails;
}
static int case_queued_off_on(void)
{
    int fails = 0;
    awake_step(1); defer = 1; awake_step(0); awake_step(1); flush(); defer = 0;
    CHECK(busy == 1 && leaves == 0 && state == 3, "off then on queued together keeps the hold");
    return fails;
}
static int case_queue_rejected_on(void)
{
    int fails = 0;
    reject = 1; awake_step(1); reject = 0; awake_step(1);
    CHECK(busy == 1 && state == 3, "a rejected post is retried");
    return fails;
}
static int case_lost_callback(void)
{
    int fails = 0;
    defer = 1; awake_step(1); nqueued = 0;          /* the UI restarted and dropped the queued callback */
    usleep((AWAKE_POST_STALE_MS + 15) * 1000);
    awake_step(1); flush(); defer = 0;
    CHECK(busy == 1 && state == 3, "a lost callback is re-posted once it is stale");
    return fails;
}
static int case_lost_busy_state(void)
{
    int fails = 0;
    awake_step(1); state = 0; awake_step(1);
    CHECK(busy == 2 && state == 3, "a hold dropped by DJI is taken again while analog is on");
    return fails;
}
static int case_service_restart(void)
{
    int fails = 0;
    awake_step(1); awake_step(0); awake_step(1);
    CHECK(busy == 2 && leaves == 1 && state == 3, "stop and restart releases, then holds again");
    return fails;
}
static int case_digital_no_work(void)
{
    int fails = 0;
    awake_step(1); awake_step(0);
    const int p0 = posts;
    for (int i = 0; i < 50; i++) awake_step(0);
    CHECK(leaves == 1 && posts == p0, "no UI posts while digital and not holding");
    return fails;
}

static const struct { const char *name; int (*fn)(void); } CASES[] = {
    { "normal-on-off", case_normal_on_off },
    { "screensaver-recur", case_screensaver_recur },
    { "post-rejected", case_post_rejected },
    { "delayed-symbols", case_delayed_symbols },
    { "other-busy-reason", case_other_busy_reason },
    { "stale-hold", case_stale_hold },
    { "already-busy", case_already_busy },
    { "queued-on-off", case_queued_on_off },
    { "queued-off-on", case_queued_off_on },
    { "queue-rejected-on", case_queue_rejected_on },
    { "lost-callback", case_lost_callback },
    { "lost-busy-state", case_lost_busy_state },
    { "service-restart", case_service_restart },
    { "digital-no-work", case_digital_no_work },
};

int main(void)
{
    int failed = 0;
    const int n = (int)(sizeof CASES / sizeof *CASES);
    for (int i = 0; i < n; i++) {
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) _exit(CASES[i].fn() ? 1 : 0);
        int st = 0;
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
            printf("FAIL %s\n", CASES[i].name);
            failed++;
        }
    }
    printf("%d of %d keep-awake scenarios pass\n", n - failed, n);
    return failed != 0;
}
