/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Start the single metadata-to-renderer publisher thread. */
int titlebar_overlay_start(void);

/* Returns non-zero while the publisher thread is active. */
int titlebar_overlay_is_running(void);

/* Non-zero once a touchpad-hold "close" request has published its final hidden packets;
 * the controller then exits the process. */
int titlebar_overlay_close_done(void);

#ifdef __cplusplus
}
#endif
