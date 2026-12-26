#pragma once

#include <avahi-client/client.h>
#include <gio/gio.h>
#include <gst/gst.h>

G_DECLARE_FINAL_TYPE (NdLanShare, nd_lan_share, ND, LAN_SHARE, GObject)

typedef gboolean (*NdLanCreateSource) (gpointer owner, GstElement **video, GstElement **audio, GError **error);
NdLanShare *nd_lan_share_new_invitation (GInetAddress *address, guint prefix,
                                        NdLanCreateSource create_source, gpointer owner, GError **error);
void nd_lan_share_defer_encoder (NdLanShare *self);
void nd_lan_share_encoder_ready (NdLanShare *self);
GInetAddress *nd_lan_share_find_address (guint *prefix, guint *ifindex);
NdLanShare *nd_lan_share_new (GInetAddress *address, guint prefix,
                             GstElement *video, GstElement *audio, GError **error);
NdLanShare *nd_lan_share_new_receiver (GInetAddress *peer, GstElement *video, GstElement *audio, GError **error);
gboolean nd_lan_share_continuous_bytes (NdLanShare *self, guint64 *bytes);
guint64 nd_lan_share_receiver_progress (NdLanShare *self, gint64 *last);
NdLanShare *nd_lan_share_new_audience (NdLanShare *producer, GInetAddress *address, guint prefix, GError **error);
void nd_lan_share_enable_projection (NdLanShare *self);
void nd_lan_share_set_projection (NdLanShare *self, GBytes *png);
const char *nd_lan_share_get_url (NdLanShare *self);
guint nd_lan_share_get_port (NdLanShare *self);
const char *nd_lan_share_get_code (NdLanShare *self);
void nd_lan_share_publish_name (NdLanShare *self, AvahiClient *client, guint ifindex);
const char *nd_lan_share_get_name (NdLanShare *self);
char *nd_lan_share_invitation (NdLanShare *self, const char *hostname);
gboolean nd_lan_share_is_idle (NdLanShare *self);
gboolean nd_lan_share_is_ready (NdLanShare *self);
