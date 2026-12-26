#include "nd-scale-cache.h"

/* Only frame copies carrying our capture ID are eligible. Buffer pool storage
 * alone is not an identity: PipeWire can reuse it for different pictures. */
static GstCaps *
capture_reference (void)
{
  static GstCaps *reference;
  if (g_once_init_enter (&reference))
    g_once_init_leave (&reference, gst_caps_new_empty_simple ("timestamp/x-emite-capture"));
  return reference;
}

void
nd_scale_cache_tag_frame (GstBuffer *frame)
{
  gst_buffer_add_reference_timestamp_meta (frame, capture_reference (), gst_util_get_timestamp (), GST_CLOCK_TIME_NONE);
}

/* A pan changes the pixels without changing caps or the PipeWire frame.
 * Give the derived view its own identity. Repeated copies still share it. */
GstBuffer *
nd_scale_cache_crop (GstBuffer *buffer, GstClockTime *original_id, GstClockTime *cropped_id)
{
  GstReferenceTimestampMeta *meta = gst_buffer_get_reference_timestamp_meta (buffer, capture_reference ());
  if (!meta)
    return buffer;
  if (meta->timestamp != *original_id)
    {
      *original_id = meta->timestamp;
      *cropped_id = gst_util_get_timestamp ();
    }
  buffer = gst_buffer_make_writable (buffer);
  meta = gst_buffer_get_reference_timestamp_meta (buffer, capture_reference ());
  if (meta)
    meta->timestamp = *cropped_id;
  return buffer;
}

static GstPadProbeReturn
mark_frame (GstPad *pad, GstPadProbeInfo *probe, gpointer data)
{
  GstBuffer *buf = gst_buffer_make_writable (GST_PAD_PROBE_INFO_BUFFER (probe));
  GST_PAD_PROBE_INFO_DATA (probe) = buf;
  nd_scale_cache_tag_frame (buf);
  return GST_PAD_PROBE_OK;
}

void
nd_scale_cache_mark (GstElement *capture)
{
  g_autoptr(GstPad) src = gst_element_get_static_pad (capture, "src");
  gst_pad_add_probe (src, GST_PAD_PROBE_TYPE_BUFFER, mark_frame, NULL, NULL);
}

typedef struct
{
  GMutex lock;
  GstBuffer *converted;
  GstClockTime capture_id, pending_pts;
  gboolean pending;
} ScaleCache;

static void
clear_cache (gpointer data)
{
  ScaleCache *cache = data;
  gst_clear_buffer (&cache->converted);
  g_mutex_clear (&cache->lock);
}

static void
release_cache (gpointer data)
{
  g_atomic_rc_box_release_full (data, clear_cache);
}

static GstPadProbeReturn
remember_output (GstPad *pad, GstPadProbeInfo *probe, gpointer data)
{
  ScaleCache *cache = data;
  g_mutex_lock (&cache->lock);
  if (GST_PAD_PROBE_INFO_TYPE (probe) & GST_PAD_PROBE_TYPE_BUFFER)
    {
      GstBuffer *out = GST_PAD_PROBE_INFO_BUFFER (probe);
      GstReferenceTimestampMeta *meta = NULL;
      /* A missing PTS cannot identify an output. Only use the capture tag
       * when it survives conversion; otherwise leave the cache empty. */
      if (cache->pending && !GST_CLOCK_TIME_IS_VALID (cache->pending_pts))
        meta = gst_buffer_get_reference_timestamp_meta (out, capture_reference ());
      if (cache->pending &&
          ((GST_CLOCK_TIME_IS_VALID (cache->pending_pts) && GST_BUFFER_PTS (out) == cache->pending_pts) ||
           (meta && meta->timestamp == cache->capture_id)))
        {
          gst_buffer_replace (&cache->converted, out);
          cache->pending = FALSE;
          cache->pending_pts = GST_CLOCK_TIME_NONE;
        }
    }
  else
    {
      GstEventType event = GST_EVENT_TYPE (GST_PAD_PROBE_INFO_EVENT (probe));
      if (event == GST_EVENT_RECONFIGURE || event == GST_EVENT_CAPS || event == GST_EVENT_SEGMENT ||
          event == GST_EVENT_FLUSH_START || event == GST_EVENT_STREAM_START)
        {
          gst_clear_buffer (&cache->converted);
          cache->pending = FALSE;
          cache->pending_pts = GST_CLOCK_TIME_NONE;
        }
    }
  g_mutex_unlock (&cache->lock);
  return GST_PAD_PROBE_OK;
}

static GstPadProbeReturn
reuse_output (GstPad *pad, GstPadProbeInfo *probe, gpointer data)
{
  ScaleCache *cache = data;
  if (!(GST_PAD_PROBE_INFO_TYPE (probe) & GST_PAD_PROBE_TYPE_BUFFER))
    return remember_output (pad, probe, data);
  GstBuffer *in = GST_PAD_PROBE_INFO_BUFFER (probe);
  GstReferenceTimestampMeta *meta = gst_buffer_get_reference_timestamp_meta (in, capture_reference ());
  GstBuffer *out = NULL;
  g_mutex_lock (&cache->lock);
  if (meta && cache->converted && meta->timestamp == cache->capture_id &&
      !GST_BUFFER_FLAG_IS_SET (in, GST_BUFFER_FLAG_DISCONT))
    out = gst_buffer_copy (cache->converted);
  else
    {
      gst_clear_buffer (&cache->converted);
      cache->capture_id = meta ? meta->timestamp : GST_CLOCK_TIME_NONE;
      cache->pending = meta != NULL;
      cache->pending_pts = meta ? GST_BUFFER_PTS (in) : GST_CLOCK_TIME_NONE;
    }
  g_mutex_unlock (&cache->lock);
  if (!out)
    return GST_PAD_PROBE_OK;

  /* Keep the encoder's original clock and the converter's negotiated memory
   * type, strides and color metadata. No pixel copy or GPU upload is needed. */
  gst_buffer_copy_into (out, in, GST_BUFFER_COPY_TIMESTAMPS, 0, -1);
  GST_BUFFER_FLAG_UNSET (out, GST_BUFFER_FLAG_DISCONT);
  g_autoptr(GstElement) converter = gst_pad_get_parent_element (pad);
  g_autoptr(GstPad) src = gst_element_get_static_pad (converter, "src");
  GST_PAD_PROBE_INFO_FLOW_RETURN (probe) = gst_pad_push (src, out);
  gst_buffer_unref (in);
  return GST_PAD_PROBE_HANDLED;
}

void
nd_scale_cache_attach (GstElement *converter)
{
  ScaleCache *cache = g_atomic_rc_box_new0 (ScaleCache);
  cache->pending_pts = GST_CLOCK_TIME_NONE;
  g_mutex_init (&cache->lock);
  g_autoptr(GstPad) src = gst_element_get_static_pad (converter, "src");
  g_autoptr(GstPad) sink = gst_element_get_static_pad (converter, "sink");
  gst_pad_add_probe (src, GST_PAD_PROBE_TYPE_BUFFER | GST_PAD_PROBE_TYPE_EVENT_BOTH |
                          GST_PAD_PROBE_TYPE_EVENT_FLUSH, remember_output,
                     g_atomic_rc_box_acquire (cache), release_cache);
  gst_pad_add_probe (sink, GST_PAD_PROBE_TYPE_BUFFER | GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
                           GST_PAD_PROBE_TYPE_EVENT_FLUSH, reuse_output, cache, release_cache);
}
