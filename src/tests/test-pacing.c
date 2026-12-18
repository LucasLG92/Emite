#include "../nd-pacing.h"
#include "../nd-video-stats.h"
#include "../nd-scale-cache.h"
#include <gst/app/gstappsrc.h>

static void
check_policy (void)
{
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_DOCENTE, 1), ==, 66000000);
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_DOCENTE, 0), ==, 0);
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_ECO, 0), ==, 65000000);
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_LOW_LATENCY, 0), ==, 0);
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_BALANCED, 1), ==, 0);
  g_assert_cmpuint (nd_pacing_interval (ND_PROFILE_MEDIA, 1), ==, 0);
  g_assert_cmpuint (nd_content_rate (1500, 1), ==, 1500);
  g_assert_cmpuint (nd_content_rate (6000, 1), ==, 2500);
  g_assert_cmpuint (nd_content_rate (6000, 0), ==, 6000);
  g_assert_cmpuint (nd_pacing_interval (999, 1), ==, 0);
}

static NdVideoSample
simulate (guint profile, gboolean change, gboolean marked)
{
  g_autoptr(GstElement) pipe = gst_parse_launch (
    "appsrc name=input format=time caps=video/x-raw,format=BGRA,width=64,height=64,framerate=30/1 ! "
    "videoconvertscale ! videorate drop-only=true ! video/x-raw,format=NV12,width=32,height=32,framerate=30/1 ! "
    "identity name=encoder ! fakesink sync=false", NULL);
  g_autoptr(GstElement) src = gst_bin_get_by_name (GST_BIN (pipe), "input");
  g_autoptr(GstElement) enc = gst_bin_get_by_name (GST_BIN (pipe), "encoder");
  g_autoptr(NdVideoStats) stats = nd_video_stats_new ();
  nd_video_stats_bind (src, stats);
  nd_pacing_set (src, profile);
  nd_video_stats_watch (enc, src);
  gst_element_set_state (pipe, GST_STATE_PLAYING);
  g_autoptr(GstBuffer) frame = gst_buffer_new_allocate (NULL, 64*64*4, NULL);
  gst_buffer_memset (frame, 0, 0, 64*64*4);
  if (marked && !change)
    nd_scale_cache_tag_frame (frame);
  for (guint i = 0; i < 90; i++)
    {
      GstBuffer *b = gst_buffer_copy (frame);
      if (marked && change)
        nd_scale_cache_tag_frame (b);
      GST_BUFFER_PTS (b) = gst_util_uint64_scale (i, GST_SECOND, 30);
      GST_BUFFER_DURATION (b) = GST_SECOND / 30;
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (src), b), ==, GST_FLOW_OK);
    }
  gst_app_src_end_of_stream (GST_APP_SRC (src));
  g_autoptr(GstBus) bus = gst_element_get_bus (pipe);
  g_autoptr(GstMessage) msg = gst_bus_timed_pop_filtered (bus, 5 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
  g_assert_nonnull (msg);
  g_assert_cmpint (GST_MESSAGE_TYPE (msg), ==, GST_MESSAGE_EOS);
  gboolean quiet = profile == ND_PROFILE_DOCENTE && !change && marked;
  g_assert_cmpint (nd_video_stats_is_still (enc), ==, quiet);
  gst_element_set_state (pipe, GST_STATE_NULL);
  return nd_video_stats_sample (stats);
}

static void
check_encoder_stats_binding (void)
{
  g_autoptr(GstElement) source = gst_element_factory_make ("identity", NULL);
  g_autoptr(GstElement) encoder = gst_element_factory_make ("identity", NULL);
  g_autoptr(NdVideoStats) stats = nd_video_stats_new ();
  nd_video_stats_bind (source, stats);
  nd_video_stats_watch (encoder, source);
  g_assert_true (g_object_get_data (G_OBJECT (encoder), "pizarra-video-stats") == stats);
  g_autoptr(NdVideoStats) retained = nd_video_stats_dup_for_encoder (encoder);
  g_assert_true (retained == stats);
  g_clear_object (&source);
  g_clear_object (&encoder);
  nd_video_stats_set_quality (retained, 2);
  g_assert_cmpint (nd_video_stats_sample (retained).quality, ==, 2);
}

static void
check_repeated_after_drop (void)
{
  g_autoptr(GstElement) pipe = gst_parse_launch (
    "appsrc name=input format=time ! identity name=encoder ! fakesink sync=false", NULL);
  g_autoptr(GstElement) source = gst_bin_get_by_name (GST_BIN (pipe), "input");
  g_autoptr(GstElement) encoder = gst_bin_get_by_name (GST_BIN (pipe), "encoder");
  g_autoptr(NdVideoStats) stats = nd_video_stats_new ();
  nd_video_stats_bind (source, stats);
  nd_pacing_set (source, ND_PROFILE_ECO);
  nd_video_stats_watch (encoder, source);
  gst_element_set_state (pipe, GST_STATE_PLAYING);
  g_autoptr(GstBuffer) a = gst_buffer_new ();
  g_autoptr(GstBuffer) b = gst_buffer_new ();
  nd_scale_cache_tag_frame (a);
  nd_scale_cache_tag_frame (b);
  for (guint i = 0; i < 3; i++)
    {
      GstBuffer *frame = gst_buffer_copy (i ? b : a);
      GST_BUFFER_PTS (frame) = i * 33333333ull;
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (source), frame), ==, GST_FLOW_OK);
    }
  gst_app_src_end_of_stream (GST_APP_SRC (source));
  g_autoptr(GstBus) bus = gst_element_get_bus (pipe);
  g_autoptr(GstMessage) msg = gst_bus_timed_pop_filtered (bus, 5 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
  g_assert_nonnull (msg);
  g_assert_cmpint (GST_MESSAGE_TYPE (msg), ==, GST_MESSAGE_EOS);
  gst_element_set_state (pipe, GST_STATE_NULL);
  NdVideoSample sample = nd_video_stats_sample (stats);
  g_assert_cmpuint (sample.repeated, ==, 1);
  g_assert_cmpuint (sample.skipped, ==, 1);
  g_assert_cmpuint (sample.frames, ==, 2);
}

static void
check_quality (void)
{
  g_autoptr(NdVideoStats) stats = nd_video_stats_new ();
  g_assert_cmpint (nd_video_stats_sample (stats).quality, ==, 0);
  for (gint quality = 1; quality <= 3; quality++)
    {
      nd_video_stats_set_quality (stats, quality);
      g_assert_cmpint (nd_video_stats_sample (stats).quality, ==, quality);
    }
  nd_video_stats_set_quality (stats, 0);
  g_assert_cmpint (nd_video_stats_sample (stats).quality, ==, 0);
}

static void
check_frames (void)
{
  NdVideoSample still = simulate (ND_PROFILE_DOCENTE, FALSE, TRUE);
  g_assert_cmpuint (still.frames, ==, 45);
  g_assert_cmpuint (still.repeated, ==, 89);
  g_assert_cmpuint (still.skipped, ==, 45);
  g_assert_cmpstr (still.encoder, ==, "identity");
  g_assert_cmpstr (still.device, ==, "");
  g_assert_cmpint (still.quality, ==, 0);
  NdVideoSample changed = simulate (ND_PROFILE_DOCENTE, TRUE, TRUE);
  g_assert_cmpuint (changed.frames, ==, 90);
  g_assert_cmpuint (changed.repeated, ==, 0);
  g_assert_cmpuint (changed.skipped, ==, 0);
  NdVideoSample unknown = simulate (ND_PROFILE_DOCENTE, FALSE, FALSE);
  g_assert_cmpuint (unknown.frames, ==, 90);
  g_assert_cmpuint (unknown.repeated, ==, 0);
  g_assert_cmpuint (unknown.skipped, ==, 0);
  NdVideoSample eco = simulate (ND_PROFILE_ECO, TRUE, TRUE);
  g_assert_cmpuint (eco.frames, ==, 45);
  g_assert_cmpuint (eco.skipped, ==, 45);
  NdVideoSample balanced = simulate (ND_PROFILE_BALANCED, FALSE, TRUE);
  g_assert_cmpuint (balanced.frames, ==, 90);
  g_assert_cmpuint (balanced.repeated, ==, 89);
  g_assert_cmpuint (balanced.skipped, ==, 0);
}

int main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/rendimiento/perfiles", check_policy);
  g_test_add_func ("/rendimiento/vinculo-codificador", check_encoder_stats_binding);
  g_test_add_func ("/rendimiento/calidad", check_quality);
  g_test_add_func ("/rendimiento/repetido-tras-salto", check_repeated_after_drop);
  g_test_add_func ("/rendimiento/fotogramas", check_frames);
  return g_test_run ();
}
