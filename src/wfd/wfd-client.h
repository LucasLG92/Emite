#pragma once

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include <gst/rtsp-server/rtsp-client.h>
#pragma GCC diagnostic pop
#include "wfd-resolution.h"

G_BEGIN_DECLS

#define WFD_TYPE_CLIENT (wfd_client_get_type ())
#define WFD_CLIENT_GET_CLASS(obj)    (G_TYPE_INSTANCE_GET_CLASS ((obj), WFD_TYPE_CLIENT, WfdClientClass))

G_DECLARE_FINAL_TYPE (WfdClient, wfd_client, WFD, CLIENT, GstRTSPClient)

WfdClient * wfd_client_new (guint preferred_fps);
const WfdResolution *wfd_client_get_selected_resolution (WfdClient *self);
gboolean wfd_client_selected_high (WfdClient *self);
gboolean wfd_client_allows_skipping (WfdClient *self);
void wfd_client_query_support (WfdClient *self);
void wfd_client_trigger_method (WfdClient   *self,
                                const gchar *method);


G_END_DECLS
