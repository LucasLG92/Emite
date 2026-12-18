#pragma once

#include <gio/gio.h>
#include <gst/gst.h>

GSource *nd_bitrate_monitor_rtp (GstElement *encoder, guint ceiling,
                                 GObject *session, guint32 ssrc, GSocket *socket);
GSource *nd_bitrate_monitor_tcp (GstElement *encoder, guint ceiling, GSocket *socket);
void nd_bitrate_monitor_stop (GSource *source);
