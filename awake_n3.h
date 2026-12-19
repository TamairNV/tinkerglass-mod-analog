/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* N3 fw 01.00.0900 keep-awake: libew_gls.so exports the same MxPowerManagementIdleManager methods
 * as on Goggles 3 (verified symbol names and states 0/1/3 on build 29024), but the G3 stock_ui.c
 * offsets are not used. Hold the goggles busy while analog is on (no screensaver/sleep), posted on
 * the UI thread as Embedded Wizard objects are not thread-safe. Release only a hold we made, and
 * only when DJI has no other low-byte busy reason; clear stale ownership when analog ends outside
 * BUSY. Included by entry.c under TG_TUNE_LAYOUT == 2; host-tested in test/awake_test.c. */
#ifndef ANALOG_AWAKE_N3_H
#define ANALOG_AWAKE_N3_H

static const tg_display_api *g_awake_disp;
static volatile int g_awake_pending, g_awake_want, g_awake_held;
static volatile long long g_awake_posted_ms;
static int g_awake_ready, g_awake_warned;
#ifndef AWAKE_POST_STALE_MS
#define AWAKE_POST_STALE_MS 2000      /* a queued callback older than this is presumed lost with its UI */
#endif
static long long awake_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
static void *(*g_idle_get)(void *, void *);
static void *g_idle_global, *g_idle_class;
static int (*g_idle_state)(void *);
static int (*g_idle_why)(void *);
static void (*g_idle_busy)(void *), (*g_idle_leave)(void *);

/* tg_sym deliberately does not cache misses: retry until every required method is present. */
static void awake_try_init(void)
{
    if (g_awake_ready) return;
    if (!g_idle_get) *(void **)&g_idle_get = tg_sym("EwGetAutoObject");
    if (!g_idle_global) g_idle_global = tg_sym("DuPowerManagementgIdleManager");
    if (!g_idle_class) g_idle_class = tg_sym("__vmt_DuPowerManagementIdleManager");
    if (!g_idle_state) *(void **)&g_idle_state = tg_sym("MxPowerManagementIdleManager_OnGetState");
    if (!g_idle_why) *(void **)&g_idle_why = tg_sym("MxPowerManagementIdleManager_Busy");
    if (!g_idle_busy) *(void **)&g_idle_busy = tg_sym("MxPowerManagementIdleManager_onBecomeBusy");
    if (!g_idle_leave) *(void **)&g_idle_leave = tg_sym("MxPowerManagementIdleManager_onLeaveBusy");
    if (g_idle_get && g_idle_global && g_idle_class && g_idle_state && g_idle_why && g_idle_busy && g_idle_leave) {
        g_awake_ready = 1;
        if (g_awake_warned) TG_LOG(H, TG_INFO, "N3 idle manager symbols available again");
        return;
    }
    if (!g_awake_warned) {
        g_awake_warned = 1;
        TG_LOG(H, TG_WARN, "N3 idle manager symbols not available yet: keep-awake will retry");
    }
}

static void awake_apply(void *arg)
{
    (void)arg;
    static int last_state = -1, last_warn = -1;
    const int on = __atomic_load_n(&g_awake_want, __ATOMIC_ACQUIRE);
    awake_try_init();
    if (g_awake_ready) {
        void *idle = g_idle_get(g_idle_global, g_idle_class);
        if (idle) {
            const int state = g_idle_state(idle);
            if (state != last_state) {
                TG_LOG(H, TG_INFO, "N3 idle manager state %d (analog %d)", state, on);
                last_state = state;
            }
            if (on) {
                if (state == 0 || state == 1) {        /* ACTIVE or SCREENSAVER: confirmed N3 states */
                    g_idle_busy(idle);
                    const int after = g_idle_state(idle);
                    if (after == 3) {
                        if (state == 1) TG_LOG(H, TG_INFO, "N3 screensaver cleared (state 1 -> 3)");
                        last_warn = -1;
                        __atomic_store_n(&g_awake_held, 1, __ATOMIC_RELEASE);
                    } else if (after != last_warn) {
                        last_warn = after;
                        TG_LOG(H, TG_WARN, "N3 busy request left idle state %d", after);
                    }
                }
                /* state 3: already busy (keep our held flag if we set it); unknown/AWAY: do not guess */
            } else if (__atomic_load_n(&g_awake_held, __ATOMIC_ACQUIRE)) {
                const int why = g_idle_why(idle);
                if (state == 3 && !(why & 0xff)) g_idle_leave(idle);
                last_warn = -1;
                __atomic_store_n(&g_awake_held, 0, __ATOMIC_RELEASE);   /* stale ownership is cleared either way */
            }
        }
    }
    __atomic_store_n(&g_awake_pending, 0, __ATOMIC_RELEASE);
}

static void awake_step(int on)
{
    if (!g_awake_disp) g_awake_disp = H->service_get(TG_SERVICE_DISPLAY, 2);
    if (!g_awake_disp || !g_awake_disp->ui_post) return;
    __atomic_store_n(&g_awake_want, on, __ATOMIC_RELEASE);
    /* While digital and not holding a busy reason there is nothing to do: no UI work. */
    if (!on && !__atomic_load_n(&g_awake_held, __ATOMIC_ACQUIRE)) return;
    const long long now = awake_now_ms();
    if (__atomic_load_n(&g_awake_pending, __ATOMIC_ACQUIRE)) {
        /* A callback lost with a restarted UI must not silence keep-awake: post again once it is old. */
        if (now - __atomic_load_n(&g_awake_posted_ms, __ATOMIC_RELAXED) < AWAKE_POST_STALE_MS) return;
        __atomic_store_n(&g_awake_posted_ms, now, __ATOMIC_RELAXED);
        g_awake_disp->ui_post(awake_apply, NULL);
        return;
    }
    __atomic_store_n(&g_awake_posted_ms, now, __ATOMIC_RELAXED);
    if (__atomic_exchange_n(&g_awake_pending, 1, __ATOMIC_ACQ_REL)) return;
    if (g_awake_disp->ui_post(awake_apply, NULL) < 0) __atomic_store_n(&g_awake_pending, 0, __ATOMIC_RELEASE);
}

#endif /* ANALOG_AWAKE_N3_H */
