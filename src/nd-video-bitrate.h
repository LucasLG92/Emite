#pragma once

#include <glib-object.h>

#define ND_VIDEO_BITRATE_DEFAULT 6000u
#define ND_VIDEO_BITRATE_AUTO_START 4000u
#define ND_VIDEO_BITRATE_AUTO_MAX 8000u

/* Keep the user's bitrate with the source for this capture session, including
 * when the receiver negotiates its format on a GStreamer worker thread. */
static inline void
nd_video_bitrate_set (GObject *object, guint kbps)
{
  g_object_set_data (object, "pizarra-video-bitrate", GUINT_TO_POINTER (kbps));
}

static inline guint
nd_video_bitrate_get (GObject *object)
{
  guint kbps = GPOINTER_TO_UINT (g_object_get_data (object, "pizarra-video-bitrate"));
  return kbps ? kbps : ND_VIDEO_BITRATE_DEFAULT;
}

static inline void
nd_video_bitrate_set_automatic (GObject *object, gboolean automatic)
{
  g_object_set_data (object, "pizarra-video-bitrate-auto", GINT_TO_POINTER (automatic));
}

static inline gboolean
nd_video_bitrate_is_automatic (GObject *object)
{
  return GPOINTER_TO_INT (g_object_get_data (object, "pizarra-video-bitrate-auto"));
}

static inline void
nd_video_bitrate_set_ceiling (GObject *object, guint kbps)
{
  g_object_set_data (object, "pizarra-video-bitrate-ceiling", GUINT_TO_POINTER (kbps));
}

static inline guint
nd_video_bitrate_get_ceiling (GObject *object)
{
  guint kbps = GPOINTER_TO_UINT (g_object_get_data (object, "pizarra-video-bitrate-ceiling"));
  return kbps ? kbps : ND_VIDEO_BITRATE_AUTO_MAX;
}
