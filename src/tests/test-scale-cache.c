#include <gst/app/gstappsrc.h>
#include <gst/app/gstappsink.h>
#include "../nd-scale-cache.h"

static void
converted (GstElement *element, GstBuffer *buffer, gpointer data)
{
  g_atomic_int_inc ((gint *) data);
}

static void
push_gray (GstAppSrc *source, guint8 shade)
{
  GstBuffer *buffer = gst_buffer_new_allocate (NULL, 4, NULL);
  gst_buffer_memset (buffer, 0, shade, 4);
  g_assert_cmpint (gst_app_src_push_buffer (source, buffer), ==, GST_FLOW_OK);
}

static void
check_picture (GstAppSink *sink, guint8 expected, GstClockTime *last)
{
  guint seen = 0;
  for (guint i = 0; i < 35 && seen < 8; i++)
    {
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (sink, GST_SECOND);
      g_assert_nonnull (sample);
      GstBuffer *buffer = gst_sample_get_buffer (sample);
      if (GST_CLOCK_TIME_IS_VALID (*last))
        g_assert_cmpuint (GST_BUFFER_PTS (buffer), >, *last);
      *last = GST_BUFFER_PTS (buffer);
      guint8 shade;
      g_assert_cmpuint (gst_buffer_extract (buffer, 0, &shade, 1), ==, 1);
      if (shade == expected)
        seen++;
    }
  g_assert_cmpuint (seen, ==, 8);
}

static void
test_repeat (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (
    "appsrc name=input is-live=true format=time do-timestamp=true "
    "caps=video/x-raw,format=GRAY8,width=4,height=1,framerate=0/1 ! identity name=capture ! "
    "imagefreeze is-live=true allow-replace=true ! video/x-raw,framerate=30/1 ! "
    "identity name=convert signal-handoffs=true ! appsink name=out sync=false", &error);
  g_assert_no_error (error);
  g_autoptr(GstElement) capture = gst_bin_get_by_name (GST_BIN (pipeline), "capture");
  g_autoptr(GstElement) convert = gst_bin_get_by_name (GST_BIN (pipeline), "convert");
  g_autoptr(GstElement) input = gst_bin_get_by_name (GST_BIN (pipeline), "input");
  g_autoptr(GstElement) out = gst_bin_get_by_name (GST_BIN (pipeline), "out");
  gint conversions = 0;
  g_signal_connect (convert, "handoff", G_CALLBACK (converted), &conversions);
  nd_scale_cache_mark (capture);
  nd_scale_cache_attach (convert);
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  GstClockTime last = GST_CLOCK_TIME_NONE;
  push_gray (GST_APP_SRC (input), 17);
  check_picture (GST_APP_SINK (out), 17, &last);
  push_gray (GST_APP_SRC (input), 230);
  check_picture (GST_APP_SINK (out), 230, &last);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  g_assert_cmpint (g_atomic_int_get (&conversions), <=, 5);
}

static void
test_motion (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (
    "appsrc name=input format=time caps=video/x-raw,format=RGBx,width=64,height=32,framerate=60/1 ! "
    "identity name=capture ! videoconvert name=convert ! video/x-raw,format=BGRx ! appsink name=out sync=false", &error);
  g_assert_no_error (error);
  g_autoptr(GstElement) capture = gst_bin_get_by_name (GST_BIN (pipeline), "capture");
  g_autoptr(GstElement) convert = gst_bin_get_by_name (GST_BIN (pipeline), "convert");
  g_autoptr(GstElement) input = gst_bin_get_by_name (GST_BIN (pipeline), "input");
  g_autoptr(GstElement) out = gst_bin_get_by_name (GST_BIN (pipeline), "out");
  nd_scale_cache_mark (capture);
  nd_scale_cache_attach (convert);
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  for (guint i = 0; i < 60; i++)
    {
      GstClockTime pts = gst_util_uint64_scale (i, GST_SECOND, 60);
      guint8 pixels[64 * 32 * 4] = { i, 9, 217, 255 };
      GstBuffer *frame = gst_buffer_new_allocate (NULL, sizeof pixels, NULL);
      gst_buffer_fill (frame, 0, pixels, sizeof pixels);
      GST_BUFFER_PTS (frame) = pts;
      GST_BUFFER_OFFSET (frame) = i;
      GST_BUFFER_DURATION (frame) = gst_util_uint64_scale (i + 1, GST_SECOND, 60) - pts;
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (input), frame), ==, GST_FLOW_OK);
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (out), GST_SECOND);
      g_assert_nonnull (sample);
      GstBuffer *result = gst_sample_get_buffer (sample);
      guint8 pixel[3];
      g_assert_cmpuint (gst_buffer_extract (result, 0, pixel, sizeof pixel), ==, sizeof pixel);
      g_assert_cmpuint (pixel[0], ==, 217);
      g_assert_cmpuint (pixel[1], ==, 9);
      g_assert_cmpuint (pixel[2], ==, i);
      g_assert_cmpuint (GST_BUFFER_PTS (result), ==, pts);
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
}

static GstPadProbeReturn
count_conversion (GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
  g_atomic_int_inc ((gint *) data);
  return GST_PAD_PROBE_OK;
}

static void
test_repeat_without_pts (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (
    "appsrc name=input format=time caps=video/x-raw,format=RGBx,width=64,height=32,framerate=30/1 ! "
    "videoconvert name=convert ! video/x-raw,format=BGRx ! appsink name=out sync=false", &error);
  g_assert_no_error (error);
  g_autoptr(GstElement) input = gst_bin_get_by_name (GST_BIN (pipeline), "input");
  g_autoptr(GstElement) convert = gst_bin_get_by_name (GST_BIN (pipeline), "convert");
  g_autoptr(GstElement) out = gst_bin_get_by_name (GST_BIN (pipeline), "out");
  g_autoptr(GstBuffer) frame = gst_buffer_new_allocate (NULL, 64 * 32 * 4, NULL);
  gst_buffer_memset (frame, 0, 37, 64 * 32 * 4);
  for (gsize i = 3; i < 64 * 32 * 4; i += 4)
    gst_buffer_memset (frame, i, 255, 1);
  nd_scale_cache_tag_frame (frame);
  gint conversions = 0;
  nd_scale_cache_attach (convert);
  g_autoptr(GstPad) sink = gst_element_get_static_pad (convert, "sink");
  gst_pad_add_probe (sink, GST_PAD_PROBE_TYPE_BUFFER, count_conversion, &conversions, NULL);
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  for (guint i = 0; i < 20; i++)
    {
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (input), gst_buffer_copy (frame)), ==, GST_FLOW_OK);
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (out), GST_SECOND);
      g_assert_nonnull (sample);
      GstBuffer *buffer = gst_sample_get_buffer (sample);
      guint8 shade = 0;
      g_assert_cmpuint (gst_buffer_extract (buffer, 0, &shade, 1), ==, 1);
      g_assert_cmpuint (shade, ==, 37);
      g_assert_false (GST_CLOCK_TIME_IS_VALID (GST_BUFFER_PTS (buffer)));
    }
  /* A different capture without PTS must never reuse the previous picture. */
  g_autoptr(GstBuffer) changed = gst_buffer_new_allocate (NULL, 64 * 32 * 4, NULL);
  gst_buffer_memset (changed, 0, 91, 64 * 32 * 4);
  for (gsize i = 3; i < 64 * 32 * 4; i += 4)
    gst_buffer_memset (changed, i, 255, 1);
  nd_scale_cache_tag_frame (changed);
  g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (input), gst_buffer_copy (changed)), ==, GST_FLOW_OK);
  g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (out), GST_SECOND);
  g_assert_nonnull (sample);
  guint8 shade = 0;
  g_assert_cmpuint (gst_buffer_extract (gst_sample_get_buffer (sample), 0, &shade, 1), ==, 1);
  g_assert_cmpuint (shade, ==, 91);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  g_assert_cmpint (g_atomic_int_get (&conversions), ==, 2);
}

static GstPadProbeReturn
strip_capture_tag (GstPad *pad, GstPadProbeInfo *info, gpointer data)
{
  GstBuffer *buffer = gst_buffer_make_writable (GST_PAD_PROBE_INFO_BUFFER (info));
  GST_PAD_PROBE_INFO_DATA (info) = buffer;
  g_autoptr(GstCaps) reference = gst_caps_new_empty_simple ("timestamp/x-emite-capture");
  GstReferenceTimestampMeta *meta = gst_buffer_get_reference_timestamp_meta (buffer, reference);
  if (meta)
    gst_buffer_remove_meta (buffer, &meta->parent);
  return GST_PAD_PROBE_OK;
}

static void
test_no_pts_without_output_tag (void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (
    "appsrc name=input format=time caps=application/octet-stream ! "
    "identity name=convert ! appsink name=out sync=false", &error);
  g_assert_no_error (error);
  g_autoptr(GstElement) input = gst_bin_get_by_name (GST_BIN (pipeline), "input");
  g_autoptr(GstElement) convert = gst_bin_get_by_name (GST_BIN (pipeline), "convert");
  g_autoptr(GstElement) out = gst_bin_get_by_name (GST_BIN (pipeline), "out");
  g_autoptr(GstPad) src = gst_element_get_static_pad (convert, "src");
  g_autoptr(GstPad) sink = gst_element_get_static_pad (convert, "sink");
  g_autoptr(GstBuffer) frame = gst_buffer_new_allocate (NULL, 4, NULL);
  nd_scale_cache_tag_frame (frame);
  gint conversions = 0;
  gst_pad_add_probe (src, GST_PAD_PROBE_TYPE_BUFFER, strip_capture_tag, NULL, NULL);
  nd_scale_cache_attach (convert);
  gst_pad_add_probe (sink, GST_PAD_PROBE_TYPE_BUFFER, count_conversion, &conversions, NULL);
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  for (guint i = 0; i < 3; i++)
    {
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (input), gst_buffer_copy (frame)), ==, GST_FLOW_OK);
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (out), GST_SECOND);
      g_assert_nonnull (sample);
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
  g_assert_cmpint (g_atomic_int_get (&conversions), ==, 3);
}

int
main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/emite/scale/repeated-frame", test_repeat);
  g_test_add_func ("/emite/scale/moving-frames", test_motion);
  g_test_add_func ("/emite/scale/repeated-frame-without-pts", test_repeat_without_pts);
  g_test_add_func ("/emite/scale/no-pts-without-output-tag", test_no_pts_without_output_tag);
  return g_test_run ();
}
