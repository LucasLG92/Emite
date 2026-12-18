#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include "gst/rtsp-server/rtsp-media.h"
#pragma GCC diagnostic pop
#include "wfd-media.h"
#include "../nd-bitrate-monitor.h"
#include "../nd-video-bitrate.h"

struct _WfdMedia
{
  GstRTSPMedia parent_instance;
  GSource *bitrate_monitor;
};

G_DEFINE_TYPE (WfdMedia, wfd_media, GST_TYPE_RTSP_MEDIA)

WfdMedia *
wfd_media_new (void)
{
  return g_object_new (WFD_TYPE_MEDIA, NULL);
}

static void
wfd_media_finalize (GObject *object)
{
  WfdMedia *self = WFD_MEDIA (object);
  g_clear_pointer (&self->bitrate_monitor, nd_bitrate_monitor_stop);
  g_debug ("WfdMedia: Finalize");

  G_OBJECT_CLASS (wfd_media_parent_class)->finalize (object);
}

void
wfd_media_monitor_bitrate (WfdMedia *self, GSocket *socket)
{
  if (self->bitrate_monitor)
    return;

  GstRTSPMedia *media = GST_RTSP_MEDIA (self);
  g_autoptr(GstElement) element = gst_rtsp_media_get_element (media);
  g_autoptr(GstElement) encoder = gst_bin_get_by_name (GST_BIN (element), "wfd-encoder");
  if (!encoder || !nd_video_bitrate_is_automatic (G_OBJECT (encoder)))
    return;

  GstRTSPStream *stream = gst_rtsp_media_get_stream (media, 0);
  g_autoptr(GObject) session = gst_rtsp_stream_get_rtpsession (stream);
  guint32 ssrc = 0;
  gst_rtsp_stream_get_ssrc (stream, &ssrc);
  self->bitrate_monitor = nd_bitrate_monitor_rtp (encoder,
    nd_video_bitrate_get_ceiling (G_OBJECT (encoder)), session, ssrc, socket);
}

static void
wfd_media_unprepared (GstRTSPMedia *media)
{
  WfdMedia *self = WFD_MEDIA (media);
  GstRTSPMediaClass *parent = GST_RTSP_MEDIA_CLASS (wfd_media_parent_class);
  g_clear_pointer (&self->bitrate_monitor, nd_bitrate_monitor_stop);
  if (parent->unprepared)
    parent->unprepared (media);
}

static gboolean
wfd_media_setup_rtpbin (GstRTSPMedia *media, GstElement *rtpbin)
{
  g_object_set (rtpbin,
                "rtp-profile", 1, /* avp */
                "do-retransmission", TRUE,
                "ntp-time-source", 3, /* clock time */
                "max-misorder-time", 50,
                "buffer-mode", 0,
                "latency", 40,
                NULL);

  return TRUE;
}

static void
wfd_media_class_init (WfdMediaClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GstRTSPMediaClass *media_class = GST_RTSP_MEDIA_CLASS (klass);

  object_class->finalize = wfd_media_finalize;

  media_class->setup_rtpbin = wfd_media_setup_rtpbin;
  media_class->unprepared = wfd_media_unprepared;
}

static void
wfd_media_init (WfdMedia *self)
{
  gst_rtsp_media_set_stop_on_disconnect (GST_RTSP_MEDIA (self), TRUE);
}
