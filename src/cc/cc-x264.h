#pragma once
#include "../nd-video-pipeline.h"

static inline void
cc_configure_x264 (GstElement *encoder, guint target_kbps, guint fps)
{
  gst_preset_load_preset (GST_PRESET (encoder), "Zero Latency");
  gst_preset_load_preset (GST_PRESET (encoder), "Profile High");
  /* Auto threading can create many slices on a high-core laptop. Keep
   * extra parallelism at 60 fps without reserving a large reference pool. */
  g_object_set (encoder,
                "threads", nd_video_x264_threads (fps),
                "ref", 2u,
                "speed-preset", (guint) 1,
                "tune", 0x00000004,
                "bitrate", target_kbps,
                "key-int-max", 60u,
                NULL);
}
