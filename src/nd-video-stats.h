#pragma once

#include <gst/gst.h>

typedef struct _NdVideoStats NdVideoStats;

typedef struct
{
  guint64 capture_buffers;
  gint64 last_capture;
  guint64 frames;
  guint64 bytes;
  gint width;
  gint height;
  /* Repeated inputs include those subsequently dropped by pacing. */
  guint64 repeated;
  guint64 skipped;
  char encoder[64];
  char device[96];
  /* Latest link observation: 0 unknown, 1 healthy, 2 congested, 3 severe. */
  gint quality;
} NdVideoSample;

NdVideoStats *nd_video_stats_new (void);
NdVideoStats *nd_video_stats_ref (NdVideoStats *stats);
void nd_video_stats_unref (NdVideoStats *stats);
void nd_video_stats_watch_capture (GstElement *capture, NdVideoStats *stats);
void nd_video_stats_bind (GstElement *source, NdVideoStats *stats);
gboolean nd_video_stats_is_still (GstElement *encoder);
void nd_video_stats_watch (GstElement *encoder, GstElement *source);
NdVideoSample nd_video_stats_sample (NdVideoStats *stats);
/* Return a new reference, safe even if the encoder is rebound concurrently. */
NdVideoStats *nd_video_stats_dup_for_encoder (GstElement *encoder);
void nd_video_stats_set_quality (NdVideoStats *stats, gint quality);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (NdVideoStats, nd_video_stats_unref)
