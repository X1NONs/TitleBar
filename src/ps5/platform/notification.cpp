/*
 * System toast sender. Same request layout etaHEN / OnionHEN use (0xC30 bytes). The API is
 * weak-linked: if the loader cannot resolve it the toast is skipped instead of breaking the
 * whole payload.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "titlebar/notification.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

struct TitlebarNotifyRequest {
    std::int32_t type;            /* 0x00 */
    std::int32_t req_id;          /* 0x04 */
    std::int32_t priority;        /* 0x08 */
    std::int32_t msg_id;          /* 0x0C */
    std::int32_t target_id;       /* 0x10 */
    std::int32_t user_id;         /* 0x14 */
    std::int32_t unk1;            /* 0x18 */
    std::int32_t unk2;            /* 0x1C */
    std::int32_t app_id;          /* 0x20 */
    std::int32_t error_num;       /* 0x24 */
    std::int32_t unk3;            /* 0x28 */
    char use_icon_image_uri;      /* 0x2C */
    char message[1024];           /* 0x2D */
    char uri[1024];               /* 0x42D */
    char unkstr[1024];            /* 0x82D */
};
static_assert(sizeof(TitlebarNotifyRequest) == 0xC30, "notification request layout");

extern "C" int sceKernelSendNotificationRequest(
    int, TitlebarNotifyRequest*, std::size_t, int) __attribute__((weak));

extern "C" void titlebar_notify_send(const char* message) {
    if (!message || !sceKernelSendNotificationRequest)
        return;
    TitlebarNotifyRequest request;
    std::memset(&request, 0, sizeof(request));
    std::snprintf(request.message, sizeof(request.message), "%s", message);
    request.type = 0;
    request.target_id = -1;
    request.use_icon_image_uri = 1;
    std::snprintf(request.uri, sizeof(request.uri), "cxml://psnotification/tex_icon_system");
    (void)sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}
