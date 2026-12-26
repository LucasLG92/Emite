#include <glib.h>
#include "../nd-encoder-choice.h"
#include "../cc/cc-x264.h"
#include "../nd-video-pipeline.h"
#include "../nd-pacing.h"

static void
test_cast_software (void)
{
  g_autoptr(GstElement) encoder = gst_element_factory_make ("x264enc", NULL);
  if (!encoder)
    {
      g_test_skip ("x264enc not installed");
      return;
    }
  for (guint fps = 30; fps <= 60; fps += 30)
    {
      guint refs, threads, bitrate, key_interval;
      cc_configure_x264 (encoder, 4250, fps);
      g_object_get (encoder, "ref", &refs, "threads", &threads, "bitrate", &bitrate,
                    "key-int-max", &key_interval, NULL);
      g_assert_cmpuint (refs, ==, 2);
      g_assert_cmpuint (threads, >, 0);
      g_assert_cmpuint (threads, <=, fps == 30 ? 4 : 6);
      g_assert_cmpuint (threads, <=, g_get_num_processors ());
      g_assert_cmpuint (bitrate, ==, 4250);
      g_assert_cmpuint (key_interval, ==, 60);
    }
}

static void
test_lan_software (void)
{
  g_autoptr(GstElement) encoder = gst_element_factory_make ("x264enc", NULL);
  if (!encoder)
    {
      g_test_skip ("x264enc not installed");
      return;
    }
  for (guint fps = 30; fps <= 60; fps += 30)
    for (guint seconds = 1; seconds <= 2; seconds++)
      {
        guint threads, bitrate, interval;
        nd_video_configure_lan_x264 (encoder, 5000, fps, seconds);
        g_object_get (encoder, "threads", &threads, "bitrate", &bitrate,
                      "key-int-max", &interval, NULL);
        g_assert_cmpuint (threads, ==, MIN (g_get_num_processors (), fps == 30 ? 4u : 6u));
        g_assert_cmpuint (interval, ==, fps * seconds);
        g_assert_cmpuint (bitrate, ==, 5000);
      }
}

static void
test_dma_caps (void)
{
  g_autoptr(GstCaps) va = nd_video_raw_caps_new (1920, 1080, 30, ND_VIDEO_PROCESSOR_VAAPI);
  g_autoptr(GstCaps) cpu = nd_video_raw_caps_new (1920, 1080, 30, ND_VIDEO_PROCESSOR_CPU);
  g_autoptr(GstCaps) dma = gst_caps_from_string ("video/x-raw(memory:DMABuf),format=DMA_DRM,drm-format=NV12:0x0100000000000002");
  g_assert_true (gst_caps_can_intersect (va, dma));
  g_assert_false (gst_caps_can_intersect (cpu, dma));
  g_assert_true (gst_caps_features_contains (gst_caps_get_features (va, 0), "memory:VAMemory"));
}

static void
test_latest_frame (void)
{
  g_autoptr(GstElement) queue = gst_element_factory_make ("queue", NULL);
  g_autoptr(GstElement) src = gst_element_factory_make ("fakesrc", NULL);
  nd_pacing_set (src, ND_PROFILE_LOW_LATENCY);
  nd_encoder_apply_latency (queue, src);
  guint buffers = 0;
  gint leaky = 0;
  g_object_get (queue, "max-size-buffers", &buffers, "leaky", &leaky, NULL);
  g_assert_cmpuint (buffers, ==, 1);
  g_assert_cmpint (leaky, ==, 2);
}

static void
test_encoded_queue_bounded (void)
{
  g_autoptr(GstElement) queue = gst_element_factory_make ("queue", NULL);
  g_assert_nonnull (queue);
  nd_encoder_limit_encoded_queue (queue);
  guint bytes = 0;
  gint leaky = -1;
  g_object_get (queue, "max-size-bytes", &bytes, "leaky", &leaky, NULL);
  g_assert_cmpuint (bytes, ==, 4 * 1024 * 1024);
  g_assert_cmpint (leaky, ==, 0);
}

static void
test_raw_queue_bounded (void)
{
  g_autoptr(GstElement) queue = gst_element_factory_make ("queue", NULL);
  g_assert_nonnull (queue);
  nd_encoder_limit_raw_queue (queue);
  guint buffers = 0;
  gint leaky = -1;
  g_object_get (queue, "max-size-buffers", &buffers, "leaky", &leaky, NULL);
  g_assert_cmpuint (buffers, ==, 2);
  g_assert_cmpint (leaky, ==, 0);
}

static gboolean
fake_available (gsize index, gpointer data)
{
  const gboolean *available = data;
  return available[index];
}

static void
test_selection_fallback (void)
{
  const char *names[] = { "nvh264enc", "x264enc", "vah264enc", "vaapih264enc" };
  gboolean available[] = { TRUE, TRUE, TRUE, TRUE };
  g_assert_cmpint (nd_encoder_choose (names, G_N_ELEMENTS (names), fake_available, available), ==, 2);
  available[2] = FALSE;
  g_assert_cmpint (nd_encoder_choose (names, G_N_ELEMENTS (names), fake_available, available), ==, 3);
  available[3] = FALSE;
  g_assert_cmpint (nd_encoder_choose (names, G_N_ELEMENTS (names), fake_available, available), ==, 0);
  available[0] = FALSE;
  g_assert_cmpint (nd_encoder_choose (names, G_N_ELEMENTS (names), fake_available, available), ==, 1);
  available[1] = FALSE;
  g_assert_cmpint (nd_encoder_choose (names, G_N_ELEMENTS (names), fake_available, available), ==, -1);
}

static void
test_software_probe (void)
{
  g_autoptr(GstElementFactory) encoder = gst_element_factory_find ("x264enc");
  g_autoptr(GstElementFactory) parser = gst_element_factory_find ("h264parse");
  if (!encoder || !parser)
    {
      g_test_skip ("x264enc/h264parse not installed");
      return;
    }
  g_assert_true (nd_encoder_probe ("x264enc", "high"));
  g_assert_true (nd_encoder_probe ("x264enc", "baseline"));
  g_assert_false (nd_encoder_probe ("x264enc", "unsupported"));
}

static void
test_probe_rejects_non_encoders (void)
{
  g_assert_false (nd_encoder_probe ("identity", "high"));
  g_assert_false (nd_encoder_probe ("nonexistent-encoder-test", "high"));
}

static void
test_preference (void)
{
  g_assert_cmpint (nd_encoder_preference ("vah264enc"), <, nd_encoder_preference ("nvh264enc"));
  g_assert_cmpint (nd_encoder_preference ("vaapih264enc"), <, nd_encoder_preference ("nvh264enc"));
  g_assert_cmpint (nd_encoder_preference ("nvh264enc"), <, nd_encoder_preference ("x264enc"));
}

static GThread *caller;
static gboolean finished, cancelled;
static gint in_probe, overlap, callbacks;

static gboolean
slow_probe (const char *name, const char *profile, GCancellable *cancel)
{
  if (g_atomic_int_add (&in_probe, 1))
    g_atomic_int_set (&overlap, 1);
  for (int i = 0; i < 100 && !g_cancellable_is_cancelled (cancel); i++)
    g_usleep (1000);
  /* Even after cancellation the driver needs to release its context. */
  g_usleep (40000);
  g_atomic_int_add (&in_probe, -1);
  return TRUE;
}

static void
restart_done (GObject *owner, GAsyncResult *res, gpointer data)
{
  gboolean expected = !g_cancellable_is_cancelled (g_task_get_cancellable (G_TASK (res)));
  g_assert_cmpint (nd_encoder_scan_finish (res), ==, expected);
  callbacks++;
}

static void
test_restart (void)
{
  g_autoptr(GCancellable) first = g_cancellable_new ();
  g_autoptr(GCancellable) next = g_cancellable_new ();
  nd_encoder_scan_async (NULL, FALSE, slow_probe, first, restart_done);
  for (int i = 0; i < 1000 && !g_atomic_int_get (&in_probe); i++)
    g_usleep (1000);
  g_assert_cmpint (g_atomic_int_get (&in_probe), ==, 1);
  g_cancellable_cancel (first);
  nd_encoder_scan_async (NULL, FALSE, slow_probe, next, restart_done);
  while (callbacks < 2)
    g_main_context_iteration (NULL, TRUE);
  g_assert_cmpint (g_atomic_int_get (&overlap), ==, 0);
  g_assert_true (nd_encoder_profile_available (FALSE));
  g_assert_false (nd_encoder_profile_available (TRUE));
}

static gboolean
baseline_only (const char *name, const char *profile, GCancellable *cancel)
{
  g_assert_true (g_thread_self () != caller);
  g_usleep (10000);
  return g_str_equal (name, "vah264enc") && g_str_equal (profile, "baseline");
}

static void
scanned (GObject *owner, GAsyncResult *result, gpointer data)
{
  g_assert_true (g_thread_self () == caller);
  g_assert_cmpint (nd_encoder_scan_finish (result), ==, !cancelled);
  finished = TRUE;
}

static void
test_scan (void)
{
  caller = g_thread_self ();
  for (int i = 0; i < 2; i++)
    {
      g_autoptr(GCancellable) cancel = g_cancellable_new ();
      finished = FALSE;
      cancelled = i;
      nd_encoder_scan_async (NULL, !cancelled, baseline_only, cancel, scanned);
      if (cancelled)
        g_cancellable_cancel (cancel);
      g_assert_false (finished);
      while (!finished)
        g_main_context_iteration (NULL, TRUE);
      g_assert_true (nd_encoder_profile_available (TRUE));
      g_assert_false (nd_encoder_profile_available (FALSE));
      g_assert_true (nd_encoder_ready ("vah264enc", TRUE));
      g_assert_false (nd_encoder_ready ("vah264enc", FALSE));
    }
}

int
main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/encoder/encoded-queue-bounded", test_encoded_queue_bounded);
  g_test_add_func ("/encoder/raw-queue-bounded", test_raw_queue_bounded);
  g_test_add_func ("/encoder/selection-fallback", test_selection_fallback);
  g_test_add_func ("/encoder/preference", test_preference);
  g_test_add_func ("/encoder/dma", test_dma_caps);
  g_test_add_func ("/encoder/latest", test_latest_frame);
  g_test_add_func ("/encoder/async-baseline-cancel", test_scan);
  g_test_add_func ("/encoder/cancel-restart", test_restart);
  g_test_add_func ("/encoder/software-probe", test_software_probe);
  g_test_add_func ("/encoder/lan-software", test_lan_software);
  g_test_add_func ("/encoder/cast-software", test_cast_software);
  g_test_add_func ("/encoder/probe-rejects-non-encoders", test_probe_rejects_non_encoders);
  return g_test_run ();
}
