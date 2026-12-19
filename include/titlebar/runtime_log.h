/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void titlebar_debug_event(int level, const char* key, const char* format, ...);
void titlebar_boot_stage(const char* stage, int rc, int aux) noexcept;

/* System toasts, as in PrefBar: events at or below `level` (0 off, 1 errors, 2 +warnings,
 * 3 +milestones, 4 +trace) raise a toast, and `startup` enables the one-time
 * "TitleBar V<x> by X1NONs" toast. Safe to call repeatedly with the current settings. */
void titlebar_notify_configure(int level, int startup);

/* Lets the startup toast fire on time even when no event is being logged. */
void titlebar_notify_tick(void);

#ifdef __cplusplus
}
#endif
