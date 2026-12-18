#pragma once

#include <glib-object.h>

#define ND_VIDEO_DEFAULT_FPS 30u
#define ND_VIDEO_FAST_FPS 60u

static inline void
nd_video_frame_rate_set (GObject *object, guint fps)
{
  g_object_set_data (object, "pizarra-video-frame-rate", GUINT_TO_POINTER (fps));
}

static inline guint
nd_video_frame_rate_get (GObject *object)
{
  guint fps = GPOINTER_TO_UINT (g_object_get_data (object, "pizarra-video-frame-rate"));
  return fps == ND_VIDEO_FAST_FPS ? ND_VIDEO_FAST_FPS : ND_VIDEO_DEFAULT_FPS;
}
