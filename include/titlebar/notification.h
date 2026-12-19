/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Show a system toast. Does nothing if the loader cannot resolve the notification API. */
void titlebar_notify_send(const char* message);

#ifdef __cplusplus
}
#endif
