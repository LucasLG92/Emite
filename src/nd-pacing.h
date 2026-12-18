#pragma once
#include <gst/gst.h>

typedef enum {
  ND_PROFILE_CUSTOM, ND_PROFILE_ECO, ND_PROFILE_DOCENTE, ND_PROFILE_BALANCED,
  ND_PROFILE_MEDIA, ND_PROFILE_LOW_LATENCY
} NdPerformanceProfile;

guint64 nd_pacing_interval (guint profile, guint repeated);

guint nd_content_rate (guint network_kbps, guint still);

static inline void
nd_pacing_set (GstElement *source, guint profile)
{
  g_object_set_data (G_OBJECT (source), "emite-profile", GUINT_TO_POINTER (profile));
}
