#include "nd-video-stats.h"
#include "nd-pacing.h"
#include <stdatomic.h>

struct _NdVideoStats
{
  GMutex lock;
  NdVideoSample sample;
  _Atomic guint64 repeated;
  _Atomic guint64 skipped;
};

NdVideoStats *
nd_video_stats_new (void)
{
  NdVideoStats *stats = g_atomic_rc_box_new0 (NdVideoStats);
  g_mutex_init (&stats->lock);
  atomic_init (&stats->repeated, 0);
  atomic_init (&stats->skipped, 0);
  return stats;
}

NdVideoStats *
nd_video_stats_ref (NdVideoStats *stats)
{
  return g_atomic_rc_box_acquire (stats);
}

static void
stats_free (gpointer data)
{
  NdVideoStats *stats = data;
  g_mutex_clear (&stats->lock);
}

void
nd_video_stats_unref (NdVideoStats *stats)
{
  g_atomic_rc_box_release_full (stats, stats_free);
}

void
nd_video_stats_bind (GstElement *source, NdVideoStats *stats)
{
  if (stats)
    g_object_set_data_full (G_OBJECT (source), "pizarra-video-stats",
                            nd_video_stats_ref (stats), (GDestroyNotify) nd_video_stats_unref);
}

static gpointer
stats_dup (gpointer data, gpointer user_data)
{
  return data ? nd_video_stats_ref (data) : NULL;
}

NdVideoStats *
nd_video_stats_dup_for_encoder (GstElement *encoder)
{
  return encoder ? g_object_dup_data (G_OBJECT (encoder), "pizarra-video-stats", stats_dup, NULL) : NULL;
}

static GstPadProbeReturn
capture_buffer (GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
  NdVideoStats *stats = data;
  guint buffers = GST_PAD_PROBE_INFO_TYPE (info) & GST_PAD_PROBE_TYPE_BUFFER_LIST ?
    gst_buffer_list_length (GST_PAD_PROBE_INFO_BUFFER_LIST (info)) : 1;
  g_mutex_lock (&stats->lock);
  stats->sample.capture_buffers += buffers;
  stats->sample.last_capture = g_get_monotonic_time ();
  g_mutex_unlock (&stats->lock);
  return GST_PAD_PROBE_OK;
}

void
nd_video_stats_watch_capture (GstElement *capture, NdVideoStats *stats)
{
  if (!stats)
    return;
  g_autoptr(GstPad) pad = gst_element_get_static_pad (capture, "src");
  gst_pad_add_probe (pad, GST_PAD_PROBE_TYPE_BUFFER | GST_PAD_PROBE_TYPE_BUFFER_LIST,
                     capture_buffer, nd_video_stats_ref (stats), (GDestroyNotify) nd_video_stats_unref);
}

static void
count_buffer (NdVideoSample *sample, GstBuffer *buffer)
{
  sample->bytes += gst_buffer_get_size (buffer);
  if (GST_BUFFER_PTS_IS_VALID (buffer) && !GST_BUFFER_FLAG_IS_SET (buffer, GST_BUFFER_FLAG_GAP))
    sample->frames++;
}

static GstPadProbeReturn
encoded (GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
  NdVideoStats *stats = data;
  GstPadProbeType type = GST_PAD_PROBE_INFO_TYPE (info);
  g_mutex_lock (&stats->lock);
  if (type & GST_PAD_PROBE_TYPE_BUFFER)
    count_buffer (&stats->sample, GST_PAD_PROBE_INFO_BUFFER (info));
  else if (type & GST_PAD_PROBE_TYPE_BUFFER_LIST)
    {
      GstBufferList *buffers = GST_PAD_PROBE_INFO_BUFFER_LIST (info);
      for (guint i = 0; i < gst_buffer_list_length (buffers); i++)
        count_buffer (&stats->sample, gst_buffer_list_get (buffers, i));
    }
  else
    {
      GstEvent *event = GST_PAD_PROBE_INFO_EVENT (info);
      if (GST_EVENT_TYPE (event) == GST_EVENT_CAPS)
        {
          GstCaps *caps;
          gst_event_parse_caps (event, &caps);
          const GstStructure *format = gst_caps_get_structure (caps, 0);
          gst_structure_get_int (format, "width", &stats->sample.width);
          gst_structure_get_int (format, "height", &stats->sample.height);
        }
    }
  g_mutex_unlock (&stats->lock);
  return GST_PAD_PROBE_OK;
}

typedef struct
{
  GstClockTime repeat_interval, change_interval;
  GstCaps *tag;
  GstClockTime last_pts, capture_id, changed_at;
  GstClockTime observed_pts, observed_id;
  NdVideoStats *stats;
  gint still;
} Pacing;

static void
free_pacing (gpointer data)
{
  Pacing *p = data;
  gst_caps_unref (p->tag);
  nd_video_stats_unref (p->stats);
}

static void
release_pacing (gpointer data)
{
  g_atomic_rc_box_release_full (data, free_pacing);
}

static gpointer
pacing_dup (gpointer data, gpointer user_data)
{
  return data ? g_atomic_rc_box_acquire (data) : NULL;
}

gboolean
nd_video_stats_is_still (GstElement *encoder)
{
  Pacing *p = g_object_dup_data (G_OBJECT (encoder), "emite-pacing", pacing_dup, NULL);
  gboolean still = p && g_atomic_int_get (&p->still);
  if (p)
    release_pacing (p);
  return still;
}

/* Runs on the serialized encoder input, after videorate. Missing tags are
 * never evidence of a duplicate. Do not inspect or map any pixel data. */
static GstPadProbeReturn
pace_input (GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
  Pacing *p = data;
  GstBuffer *buf = GST_PAD_PROBE_INFO_BUFFER (info);
  GstClockTime pts = GST_BUFFER_PTS (buf);
  GstReferenceTimestampMeta *meta = gst_buffer_get_reference_timestamp_meta (buf, p->tag);
  gboolean reset = !GST_CLOCK_TIME_IS_VALID (pts) || pts <= p->last_pts ||
                   GST_BUFFER_FLAG_IS_SET (buf, GST_BUFFER_FLAG_DISCONT);
  gboolean repeated = !reset && meta && GST_CLOCK_TIME_IS_VALID (meta->timestamp) &&
                      meta->timestamp == p->capture_id;
  if (GST_CLOCK_TIME_IS_VALID (pts) && GST_CLOCK_TIME_IS_VALID (p->observed_pts) &&
      pts > p->observed_pts && !GST_BUFFER_FLAG_IS_SET (buf, GST_BUFFER_FLAG_DISCONT) &&
      meta && GST_CLOCK_TIME_IS_VALID (meta->timestamp) && meta->timestamp == p->observed_id)
    atomic_fetch_add_explicit (&p->stats->repeated, 1, memory_order_relaxed);
  p->observed_pts = pts;
  p->observed_id = meta ? meta->timestamp : GST_CLOCK_TIME_NONE;
  if (!repeated)
    p->changed_at = pts;
  gboolean still = p->repeat_interval && repeated && pts - p->changed_at >= 2 * GST_SECOND;
  if (g_atomic_int_get (&p->still) != still)
    g_atomic_int_set (&p->still, still);
  if (!reset && pts - p->last_pts < (repeated ? p->repeat_interval : p->change_interval))
    {
      atomic_fetch_add_explicit (&p->stats->skipped, 1, memory_order_relaxed);
      return GST_PAD_PROBE_DROP;
    }
  p->last_pts = pts;
  p->capture_id = meta ? meta->timestamp : GST_CLOCK_TIME_NONE;
  return GST_PAD_PROBE_OK;
}

void
nd_video_stats_watch (GstElement *encoder, GstElement *source)
{
  g_autoptr(NdVideoStats) stats = nd_video_stats_dup_for_encoder (source);
  if (!stats)
    return;
  nd_video_stats_bind (encoder, stats);
  GstElementFactory *factory = gst_element_get_factory (encoder);
  const char *name = factory ? gst_plugin_feature_get_name (GST_PLUGIN_FEATURE (factory)) : "";
  g_autofree char *device = NULL;
  /* The active VA element exposes its already selected render node. Do not
   * enumerate adapters, instantiate other elements or query any GPU. */
  GParamSpec *device_path = g_object_class_find_property (G_OBJECT_GET_CLASS (encoder), "device-path");
  if (device_path && G_IS_PARAM_SPEC_STRING (device_path) && (device_path->flags & G_PARAM_READABLE))
    g_object_get (encoder, "device-path", &device, NULL);
  else if (g_str_has_prefix (name, "nv") &&
           (device_path = g_object_class_find_property (G_OBJECT_GET_CLASS (encoder), "cuda-device-id")) &&
           G_IS_PARAM_SPEC_UINT (device_path) && (device_path->flags & G_PARAM_READABLE))
    {
      guint id;
      g_object_get (encoder, "cuda-device-id", &id, NULL);
      device = g_strdup_printf ("CUDA %u", id);
    }
  g_mutex_lock (&stats->lock);
  g_strlcpy (stats->sample.encoder, name, sizeof stats->sample.encoder);
  g_strlcpy (stats->sample.device, device ? device : "", sizeof stats->sample.device);
  stats->sample.quality = 0;
  g_mutex_unlock (&stats->lock);

  guint profile = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (source), "emite-profile"));
  {
      g_autoptr(GstPad) sink = gst_element_get_static_pad (encoder, "sink");
      if (sink)
        {
          Pacing *p = g_atomic_rc_box_new0 (Pacing);
          p->tag = gst_caps_new_empty_simple ("timestamp/x-emite-capture");
          p->repeat_interval = nd_pacing_interval (profile, TRUE);
          p->change_interval = nd_pacing_interval (profile, FALSE);
          p->stats = nd_video_stats_ref (stats);
          p->last_pts = GST_CLOCK_TIME_NONE;
          p->observed_pts = GST_CLOCK_TIME_NONE;
          p->observed_id = GST_CLOCK_TIME_NONE;
          g_object_set_data_full (G_OBJECT (encoder), "emite-pacing", p, release_pacing);
          gst_pad_add_probe (sink, GST_PAD_PROBE_TYPE_BUFFER, pace_input,
                             g_atomic_rc_box_acquire (p), release_pacing);
        }
    }
  g_autoptr(GstPad) pad = gst_element_get_static_pad (encoder, "src");
  if (pad)
    gst_pad_add_probe (pad, GST_PAD_PROBE_TYPE_BUFFER | GST_PAD_PROBE_TYPE_BUFFER_LIST |
                            GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM,
                       encoded, nd_video_stats_ref (stats), (GDestroyNotify) nd_video_stats_unref);
}

void
nd_video_stats_set_quality (NdVideoStats *stats, gint quality)
{
  if (!stats)
    return;
  g_return_if_fail (quality >= 0 && quality <= 3);
  g_mutex_lock (&stats->lock);
  stats->sample.quality = quality;
  g_mutex_unlock (&stats->lock);
}

NdVideoSample
nd_video_stats_sample (NdVideoStats *stats)
{
  if (!stats)
    return (NdVideoSample) {0};
  g_mutex_lock (&stats->lock);
  NdVideoSample sample = stats->sample;
  sample.repeated = atomic_load_explicit (&stats->repeated, memory_order_relaxed);
  sample.skipped = atomic_load_explicit (&stats->skipped, memory_order_relaxed);
  g_mutex_unlock (&stats->lock);
  return sample;
}
