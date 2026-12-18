#pragma once
#include <gst/gst.h>
#include "nd-pacing.h"
#include <gio/gio.h>

typedef gboolean (*NdEncoderProbe) (const char *, const char *, GCancellable *);
gboolean nd_encoder_profile_available (gboolean baseline);
void nd_encoder_scan_async (GObject *owner, gboolean wfd, NdEncoderProbe probe,
                            GCancellable *cancel, GAsyncReadyCallback ready);
gboolean nd_encoder_scan_finish (GAsyncResult *res);
gboolean nd_encoder_ready (const char *name, gboolean baseline);

static inline void
nd_encoder_apply_latency (GstElement *queue, GstElement *source)
{
  if (GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (source), "emite-profile")) == ND_PROFILE_LOW_LATENCY)
    g_object_set (queue, "max-size-buffers", 1u, "leaky", 2, NULL);
}

static inline void
nd_encoder_limit_encoded_queue (GstElement *queue)
{
  /* Keep encoded frames intact and preserve the existing time limit. */
  g_object_set (queue, "max-size-bytes", 4u * 1024u * 1024u, "leaky", 0, NULL);
}

static inline void
nd_encoder_limit_raw_queue (GstElement *queue)
{
  /* Keep the existing byte/time limits and block rather than drop frames. */
  g_object_set (queue, "max-size-buffers", 2u, "leaky", 0, NULL);
}

static inline void
nd_encoder_probe_handoff (GstElement *sink, GstBuffer *buffer, GstPad *pad, gpointer data)
{
  (void) sink;
  (void) buffer;
  (void) pad;
  g_atomic_int_inc ((gint *) data);
}

static inline gboolean
nd_encoder_probe_once (const char *name, const char *profile, GCancellable *cancel)
{
  /* Factory presence alone is not evidence that a driver can encode. Probe a
   * finite, private stream; no capture device, network or receiver is used. */
  if (g_strcmp0 (name, "vah264enc") && g_strcmp0 (name, "vaapih264enc") &&
      g_strcmp0 (name, "nvh264enc") && g_strcmp0 (name, "x264enc"))
    return FALSE;
  if (g_strcmp0 (profile, "high") && g_strcmp0 (profile, "baseline"))
    return FALSE;

  g_autofree char *description = g_strdup_printf (
    "videotestsrc num-buffers=8 ! video/x-raw,format=NV12,width=320,height=240,framerate=30/1 ! "
    "%s ! h264parse ! video/x-h264,profile=%s ! fakesink name=probe-sink sync=false signal-handoffs=true", name,
    g_str_equal (profile, "baseline") ? "{baseline,constrained-baseline}" : "high");
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (description, &error);
  if (!pipeline || error)
    return FALSE;
  g_autoptr(GstBus) bus = gst_element_get_bus (pipeline);
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (pipeline), "probe-sink");
  gint buffers = 0;
  if (sink)
    g_signal_connect (sink, "handoff", G_CALLBACK (nd_encoder_probe_handoff), &buffers);
  gboolean available = FALSE;
  if (!g_cancellable_is_cancelled (cancel) && bus && sink && gst_element_set_state (pipeline, GST_STATE_PLAYING) != GST_STATE_CHANGE_FAILURE)
    {
      gint64 deadline = g_get_monotonic_time () + 3 * G_TIME_SPAN_SECOND;
      while (!g_cancellable_is_cancelled (cancel) && g_get_monotonic_time () < deadline)
        {
          g_autoptr(GstMessage) message = gst_bus_timed_pop_filtered (
            bus, 30 * GST_MSECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
          if (message)
            {
              available = GST_MESSAGE_TYPE (message) == GST_MESSAGE_EOS && g_atomic_int_get (&buffers) > 0;
              break;
            }
        }
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
  return available;
}

/* Discovery can query the same profile several times. Cache only successful
 * probes briefly; never prevent recovery after a transient driver failure. */
static inline gboolean
nd_encoder_probe_cancellable (const char *name, const char *profile, GCancellable *cancel)
{
  static const char *const codecs[] = { "vah264enc", "vaapih264enc", "nvh264enc", "x264enc" };
  static GMutex lock;
  static gint64 valid_until[G_N_ELEMENTS (codecs)][2];
  int mode = g_strcmp0 (profile, "high") == 0 ? 0 : g_strcmp0 (profile, "baseline") == 0 ? 1 : -1;
  if (mode < 0)
    return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (codecs); i++)
    if (g_strcmp0 (codecs[i], name) == 0)
      {
        g_mutex_lock (&lock);
        gboolean cached = g_get_monotonic_time () < valid_until[i][mode];
        g_mutex_unlock (&lock);
        if (cached)
          return TRUE;
        g_autoptr(GstElementFactory) factory = gst_element_factory_find (name);
        if (!factory || !nd_encoder_probe_once (name, profile, cancel) || g_cancellable_is_cancelled (cancel))
          return FALSE;
        g_mutex_lock (&lock);
        valid_until[i][mode] = g_get_monotonic_time () + 60 * G_TIME_SPAN_SECOND;
        g_mutex_unlock (&lock);
        return TRUE;
      }
  return FALSE;
}

static inline gboolean
nd_encoder_probe (const char *name, const char *profile)
{
  return nd_encoder_probe_cancellable (name, profile, NULL);
}

static inline int
nd_encoder_preference (const char *name)
{
  if (g_strcmp0 (name, "vah264enc") == 0)
    return 0;
  if (g_strcmp0 (name, "vaapih264enc") == 0)
    return 1;
  if (g_strcmp0 (name, "nvh264enc") == 0)
    return 2;
  return 3;
}

static inline int
nd_encoder_choose (const char *const *names, gsize count,
                   gboolean (*available) (gsize, gpointer), gpointer data)
{
  for (int preference = 0; preference <= 3; preference++)
    for (gsize i = 0; i < count; i++)
      if (nd_encoder_preference (names[i]) == preference && available (i, data))
        return (int) i;
  return -1;
}
