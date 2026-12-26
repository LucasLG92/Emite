#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <cairo.h>
#include <string.h>

#include "../nd-projection-card.h"
#include "../nd-scale-cache.h"

static void
wait_for_corner (GstAppSink *sink, gboolean white, GstClockTime *last_pts)
{
  gint64 deadline = g_get_monotonic_time () + 3 * G_TIME_SPAN_SECOND;
  while (g_get_monotonic_time () < deadline)
    {
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (sink, GST_SECOND);
      g_assert_nonnull (sample);
      GstBuffer *buffer = gst_sample_get_buffer (sample);
      GstClockTime pts = GST_BUFFER_PTS (buffer);
      if (GST_CLOCK_TIME_IS_VALID (*last_pts))
        g_assert_cmpuint (pts, >=, *last_pts);
      *last_pts = pts;
      guint8 luma;
      g_assert_cmpuint (gst_buffer_extract (buffer, 0, &luma, 1), ==, 1);
      if (white ? luma > 210 : luma < 55)
        return;
    }
  g_assert_not_reached ();
}

static void
privacy_video (void)
{
  g_assert_nonnull (nd_projection_card_pause);
  g_assert_nonnull (nd_projection_card_resume);
  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *capture = gst_element_factory_make ("videotestsrc", NULL);
  g_assert_nonnull (capture);
  g_object_set (capture, "is-live", TRUE, NULL);
  gst_util_set_object_arg (G_OBJECT (capture), "pattern", "white");
  GstElement *video = nd_projection_card_wrap (card, capture, 30);
  GstElement *out = gst_parse_bin_from_description (
    "videoconvertscale ! video/x-raw,format=GRAY8,width=128,height=72,framerate=30/1 ! "
    "appsink name=receiver sync=false max-buffers=1 drop=true", TRUE, NULL);
  g_assert_nonnull (out);
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (out), "receiver");
  gst_bin_add_many (GST_BIN (pipeline), video, out, NULL);
  g_assert_true (gst_element_link (video, out));
  g_assert_cmpint (gst_element_set_state (pipeline, GST_STATE_PLAYING), !=, GST_STATE_CHANGE_FAILURE);
  GstClockTime pts = GST_CLOCK_TIME_NONE;
  wait_for_corner (GST_APP_SINK (sink), TRUE, &pts);
  g_assert_true (nd_projection_card_pause (card));
  wait_for_corner (GST_APP_SINK (sink), FALSE, &pts);
  g_autoptr(GstSample) baseline = gst_app_sink_try_pull_sample (GST_APP_SINK (sink), GST_SECOND);
  g_assert_nonnull (baseline);
  GstBuffer *base = gst_sample_get_buffer (baseline);
  gsize base_size = gst_buffer_get_size (base);
  g_autofree guint8 *base_data = g_malloc (base_size);
  g_assert_cmpuint (gst_buffer_extract (base, 0, base_data, base_size), ==, base_size);
  g_assert_true (nd_projection_card_show (card, "http://127.0.0.1/demo", "localhost:8787", "0123", NULL));
  for (int action = 0; action < 2; action++)
    {
      if (action == 1)
        nd_projection_card_hide (card);
      for (int i = 0; i < 5; i++)
        {
          g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (sink), GST_SECOND);
          g_assert_nonnull (sample);
          GstBuffer *buffer = gst_sample_get_buffer (sample);
          g_assert_cmpuint (gst_buffer_get_size (buffer), ==, base_size);
          g_assert_cmpint (gst_buffer_memcmp (buffer, 0, base_data, base_size), ==, 0);
        }
    }
  nd_projection_card_resume (card);
  wait_for_corner (GST_APP_SINK (sink), TRUE, &pts);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (card);
}

typedef struct { const guint8 *data; gsize length, offset; } PngReader;

static cairo_status_t
read_png (void *closure, unsigned char *data, unsigned int length)
{
  PngReader *reader = closure;
  if (length > reader->length - reader->offset)
    return CAIRO_STATUS_READ_ERROR;
  memcpy (data, reader->data + reader->offset, length);
  reader->offset += length;
  return CAIRO_STATUS_SUCCESS;
}

static guint8
png_pixel (GBytes *png, int x, int y)
{
  PngReader reader = { 0 };
  reader.data = g_bytes_get_data (png, &reader.length);
  cairo_surface_t *surface = cairo_image_surface_create_from_png_stream (read_png, &reader);
  g_assert_cmpint (cairo_surface_status (surface), ==, CAIRO_STATUS_SUCCESS);
  guint32 pixel;
  memcpy (&pixel, cairo_image_surface_get_data (surface) + y * cairo_image_surface_get_stride (surface) + x * 4, 4);
  cairo_surface_destroy (surface);
  return pixel & 0xff;
}

static void
privacy_png (void)
{
  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GBytes) qr = NULL;
  g_autoptr(GBytes) paused = NULL;
  g_autoptr(GBytes) resumed = NULL;
  g_assert_true (nd_projection_card_show (card, "http://127.0.0.1/demo", "localhost:8787", "0123", &qr));
  g_assert_cmpuint (png_pixel (qr, 90, 145), >, 210);
  g_assert_true (nd_projection_card_pause (card));
  g_assert_true (nd_projection_card_show (card, "http://127.0.0.1/demo", "localhost:8787", "0123", &paused));
  g_assert_cmpuint (png_pixel (paused, 90, 145), <, 55);
  nd_projection_card_resume (card);
  g_assert_true (nd_projection_card_show (card, "http://127.0.0.1/demo", "localhost:8787", "0123", &resumed));
  g_assert_cmpuint (png_pixel (resumed, 90, 145), >, 210);
  nd_projection_card_unref (card);
}

static gboolean
audio_has_signal (GstSample *sample)
{
  GstBuffer *buffer = gst_sample_get_buffer (sample);
  GstMapInfo map;
  g_assert_true (gst_buffer_map (buffer, &map, GST_MAP_READ));
  gboolean signal = FALSE;
  for (gsize i = 0; i + sizeof (float) <= map.size; i += sizeof (float))
    {
      float value;
      memcpy (&value, map.data + i, sizeof value);
      if (value > .001f || value < -.001f)
        { signal = TRUE; break; }
    }
  gst_buffer_unmap (buffer, &map);
  return signal;
}

static void
wait_for_audio (GstAppSink *sink, gboolean signal)
{
  gint64 deadline = g_get_monotonic_time () + 3 * G_TIME_SPAN_SECOND;
  while (g_get_monotonic_time () < deadline)
    {
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (sink, GST_SECOND);
      g_assert_nonnull (sample);
      if (audio_has_signal (sample) == signal)
        return;
    }
  g_assert_not_reached ();
}

static void
privacy_audio (void)
{
  g_assert_nonnull (nd_projection_card_watch_audio);
  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch (
    "audiotestsrc is-live=true ! audio/x-raw,format=F32LE,channels=1 ! "
    "volume name=v ! appsink name=s sync=false max-buffers=1 drop=true "
    "audiotestsrc is-live=true ! audio/x-raw,format=F32LE,channels=1 ! "
    "volume name=v2 ! appsink name=s2 sync=false max-buffers=1 drop=true "
    "audiotestsrc is-live=true ! audio/x-raw,format=F32LE,channels=1 ! "
    "volume name=v3 ! appsink name=s3 sync=false max-buffers=1 drop=true", &error);
  g_assert_no_error (error);
  g_autoptr(GstElement) volume = gst_bin_get_by_name (GST_BIN (pipeline), "v");
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (pipeline), "s");
  g_autoptr(GstElement) v2 = gst_bin_get_by_name (GST_BIN (pipeline), "v2");
  g_autoptr(GstElement) v3 = gst_bin_get_by_name (GST_BIN (pipeline), "v3");
  g_autoptr(GstElement) s2 = gst_bin_get_by_name (GST_BIN (pipeline), "s2");
  g_autoptr(GstElement) s3 = gst_bin_get_by_name (GST_BIN (pipeline), "s3");
  g_assert_nonnull (volume);
  g_assert_nonnull (v2);
  g_assert_nonnull (v3);
  g_assert_nonnull (s2);
  g_assert_nonnull (s3);
  g_object_set (v2, "mute", TRUE, NULL);
  nd_projection_card_watch_audio (card, volume);
  nd_projection_card_watch_audio (card, v2);
  nd_projection_card_watch_audio (card, volume); /* Duplicate registration. */
  g_assert_cmpint (gst_element_set_state (pipeline, GST_STATE_PLAYING), !=, GST_STATE_CHANGE_FAILURE);
  wait_for_audio (GST_APP_SINK (sink), TRUE);
  wait_for_audio (GST_APP_SINK (s2), FALSE);
  wait_for_audio (GST_APP_SINK (s3), TRUE);
  g_assert_true (nd_projection_card_pause (card));
  nd_projection_card_watch_audio (card, v3);
  g_assert_true (nd_projection_card_pause (card)); /* Must not overwrite saved mutes. */
  wait_for_audio (GST_APP_SINK (sink), FALSE);
  wait_for_audio (GST_APP_SINK (s2), FALSE);
  wait_for_audio (GST_APP_SINK (s3), FALSE);
  nd_projection_card_resume (card);
  nd_projection_card_resume (card);
  wait_for_audio (GST_APP_SINK (sink), TRUE);
  wait_for_audio (GST_APP_SINK (s2), FALSE);
  wait_for_audio (GST_APP_SINK (s3), TRUE);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (card);
}

static void
privacy_audio_lifetime (void)
{
  NdProjectionCard *card = nd_projection_card_new ();
  GstElement *pipeline = gst_parse_launch ("audiotestsrc ! volume name=v ! fakesink", NULL);
  g_assert_nonnull (pipeline);
  GstElement *volume = gst_bin_get_by_name (GST_BIN (pipeline), "v");
  g_assert_nonnull (volume);
  GWeakRef weak_pipeline, weak_volume;
  g_weak_ref_init (&weak_pipeline, G_OBJECT (pipeline));
  g_weak_ref_init (&weak_volume, G_OBJECT (volume));
  nd_projection_card_watch_audio (card, volume);
  g_assert_true (nd_projection_card_pause (card));
  gst_object_unref (volume);
  gst_object_unref (pipeline);
  g_autoptr(GObject) remaining_pipeline = g_weak_ref_get (&weak_pipeline);
  g_autoptr(GObject) remaining_volume = g_weak_ref_get (&weak_volume);
  g_assert_null (remaining_pipeline);
  g_assert_null (remaining_volume);
  nd_projection_card_resume (card);
  nd_projection_card_unref (card);
  g_weak_ref_clear (&weak_pipeline);
  g_weak_ref_clear (&weak_volume);
}

static void
round_trip (void)
{
  g_autoptr(GstElementFactory) test_source = gst_element_factory_find ("videotestsrc");
  if (!test_source)
    {
      g_test_skip ("videotestsrc no está instalado");
      return;
    }

  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *capture = gst_element_factory_create (test_source, NULL);
  g_object_set (capture, "is-live", TRUE, NULL);
  gst_util_set_object_arg (G_OBJECT (capture), "pattern", "white");
  GstElement *video = nd_projection_card_wrap (card, capture, 30);
  GstElement *out = gst_parse_bin_from_description (
    "videoconvertscale ! video/x-raw,format=GRAY8,width=128,height=72,framerate=30/1 ! "
    "appsink name=receiver sync=false", TRUE, NULL);
  g_assert_nonnull (out);
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (out), "receiver");
  gst_bin_add_many (GST_BIN (pipeline), video, out, NULL);
  g_assert_true (gst_element_link (video, out));
  g_assert_cmpint (gst_element_set_state (pipeline, GST_STATE_PLAYING), !=, GST_STATE_CHANGE_FAILURE);

  GstClockTime pts = GST_CLOCK_TIME_NONE;
  wait_for_corner (GST_APP_SINK (sink), TRUE, &pts);
  for (int i = 0; i < 2; i++)
    {
      g_assert_true (nd_projection_card_show (card, "http://127.0.0.1/demo", "localhost:8787", "0123", NULL));
      wait_for_corner (GST_APP_SINK (sink), FALSE, &pts);
      nd_projection_card_hide (card);
      wait_for_corner (GST_APP_SINK (sink), TRUE, &pts);
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (card);
}

static guint8
send_picture (GstElement *input, GstElement *sink, guint frame, guint8 center, guint8 edge)
{
  GstBuffer *b = gst_buffer_new_allocate (NULL, 64 * 48 * 4, NULL);
  gst_buffer_memset (b, 0, edge, 64 * 48 * 4);
  for (int y = 12; y < 36; y++)
    gst_buffer_memset (b, (y * 64 + 16) * 4, center, 32 * 4);
  GST_BUFFER_PTS (b) = gst_util_uint64_scale (frame, GST_SECOND, 30);
  GST_BUFFER_DURATION (b) = GST_SECOND / 30;
  g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (input), b), ==, GST_FLOW_OK);
  g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (sink), 2 * GST_SECOND);
  g_assert_nonnull (sample);
  GstBuffer *received = gst_sample_get_buffer (sample);
  g_assert_cmpuint (GST_BUFFER_PTS (received), ==, gst_util_uint64_scale (frame, GST_SECOND, 30));
  guint8 corner = 0;
  g_assert_cmpuint (gst_buffer_extract (received, 0, &corner, 1), ==, 1);
  return corner;
}

static void
zoom_regions (void)
{
  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *src = gst_element_factory_make ("appsrc", NULL);
  g_autoptr(GstCaps) caps = gst_caps_from_string ("video/x-raw,format=BGRx,width=64,height=48,framerate=30/1");
  g_object_set (src, "caps", caps, "format", GST_FORMAT_TIME, NULL);
  GstElement *video = nd_projection_card_wrap (card, src, 30);
  GstElement *out = gst_parse_bin_from_description (
    "videoconvertscale name=resize ! video/x-raw,format=BGRx,width=64,height=48 ! appsink name=remote sync=false",
    TRUE, NULL);
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (out), "remote");
  g_autoptr(GstElement) resize = gst_bin_get_by_name (GST_BIN (out), "resize");
  nd_scale_cache_attach (resize);
  gst_bin_add_many (GST_BIN (pipeline), video, out, NULL);
  g_assert_true (gst_element_link (video, out));
  gst_element_set_state (pipeline, GST_STATE_PLAYING);

  /* Pan over one stationary capture. All nine views have identical caps. */
  g_autoptr(GstBuffer) input = gst_buffer_new_allocate (NULL, 64 * 48 * 4, NULL);
  for (int y = 0; y < 48; y++)
    for (int x = 0; x < 4; x++)
      gst_buffer_memset (input, (y * 64 + x * 16) * 4, 10 + 15 * (x + 4 * (y / 12)), 16 * 4);
  nd_scale_cache_tag_frame (input);
  for (guint i = 0; i < 11; i++)
    {
      if (i == 9)
        g_assert_true (nd_projection_card_freeze (card));
      if (i == 10)
        nd_projection_card_resume (card);
      nd_projection_card_set_region (card, i < 9 ? i + 1 : 1);
      GstBuffer *copy = gst_buffer_copy (input);
      GST_BUFFER_PTS (copy) = gst_util_uint64_scale (i, GST_SECOND, 30);
      GST_BUFFER_DURATION (copy) = GST_SECOND / 30;
      g_assert_cmpint (gst_app_src_push_buffer (GST_APP_SRC (src), copy), ==, GST_FLOW_OK);
      g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (sink), 2 * GST_SECOND);
      g_assert_nonnull (sample);
      guint8 value;
      g_assert_cmpuint (gst_buffer_extract (gst_sample_get_buffer (sample), 0, &value, 1), ==, 1);
      guint zone = i == 9 ? 8 : i == 10 ? 0 : i;
      g_assert_cmpuint (value, ==, 10 + 15 * (zone % 3 + 4 * (zone / 3)));
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (card);
}

static void
shared_pause (void)
{
  NdProjectionCard *display = nd_projection_card_new ();
  NdProjectionCard *audience = nd_projection_card_new ();
  g_assert_true (nd_projection_card_pause_pair (display, audience));
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *sinks[2];
  for (int i = 0; i < 2; i++)
    {
      GstElement *src = gst_element_factory_make ("videotestsrc", NULL);
      g_object_set (src, "is-live", TRUE, NULL);
      GstElement *video = nd_projection_card_wrap (i ? audience : display, src, 30);
      sinks[i] = gst_element_factory_make ("appsink", NULL);
      g_object_set (sinks[i], "sync", FALSE, "max-buffers", 1u, "drop", TRUE, NULL);
      gst_bin_add_many (GST_BIN (pipeline), video, sinks[i], NULL);
      g_assert_true (gst_element_link (video, sinks[i]));
    }
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  g_autoptr(GstSample) a = gst_app_sink_try_pull_sample (GST_APP_SINK (sinks[0]), 2 * GST_SECOND);
  g_autoptr(GstSample) b = gst_app_sink_try_pull_sample (GST_APP_SINK (sinks[1]), 2 * GST_SECOND);
  g_assert_nonnull (a);
  g_assert_nonnull (b);
  GstBuffer *first = gst_sample_get_buffer (a);
  GstBuffer *second = gst_sample_get_buffer (b);
  g_assert_cmpuint (gst_buffer_get_size (first), ==, 1280 * 720 * 4);
  g_assert_true (first != second);
  g_assert_true (gst_buffer_peek_memory (first, 0) == gst_buffer_peek_memory (second, 0));
  nd_projection_card_resume (display);
  g_autoptr(GBytes) paused = NULL;
  g_assert_true (nd_projection_card_show (audience, "http://127.0.0.1/demo", "localhost:8787", "0123", &paused));
  g_assert_cmpuint (png_pixel (paused, 90, 145), <, 55);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (display);
  nd_projection_card_unref (audience);
}

static void
zoom_freeze (void)
{
  NdProjectionCard *card = nd_projection_card_new ();
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *src = gst_element_factory_make ("appsrc", NULL);
  g_autoptr(GstCaps) caps = gst_caps_from_string ("video/x-raw,format=BGRx,width=64,height=48,framerate=30/1");
  g_object_set (src, "caps", caps, "format", GST_FORMAT_TIME, NULL);
  GstElement *video = nd_projection_card_wrap (card, src, 30);
  GstElement *out = gst_parse_bin_from_description (
    "videoconvertscale ! video/x-raw,format=BGRx,width=64,height=48 ! appsink name=remote sync=false", TRUE, NULL);
  g_autoptr(GstElement) sink = gst_bin_get_by_name (GST_BIN (out), "remote");
  g_autoptr(GstElement) volume = gst_element_factory_make ("volume", NULL);
  nd_projection_card_watch_audio (card, volume);
  gst_bin_add_many (GST_BIN (pipeline), video, out, NULL);
  g_assert_true (gst_element_link (video, out));
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  g_assert_cmpuint (send_picture (src, sink, 0, 220, 10), ==, 10);
  nd_projection_card_set_zoom (card, TRUE);
  g_assert_cmpuint (send_picture (src, sink, 1, 220, 10), ==, 220);
  g_assert_true (nd_projection_card_freeze (card));
  gboolean mute = FALSE;
  g_object_get (volume, "mute", &mute, NULL);
  g_assert_true (mute);
  g_assert_cmpuint (send_picture (src, sink, 2, 55, 30), ==, 220);
  g_assert_cmpuint (send_picture (src, sink, 3, 110, 88), ==, 220);
  nd_projection_card_resume (card);
  /* No new frame has reached the filter yet. Zoom must survive resume. */
  g_assert_true (nd_projection_card_can_zoom (card));
  g_object_get (volume, "mute", &mute, NULL);
  g_assert_false (mute);
  g_assert_cmpuint (send_picture (src, sink, 4, 55, 30), ==, 55);
  nd_projection_card_set_zoom (card, FALSE);
  g_assert_cmpuint (send_picture (src, sink, 5, 55, 30), ==, 30);
  g_assert_true (nd_projection_card_freeze (card));
  g_assert_cmpuint (send_picture (src, sink, 6, 200, 250), ==, 30);
  g_assert_true (nd_projection_card_pause (card));
  g_assert_cmpuint (send_picture (src, sink, 7, 200, 250), <, 25);
  nd_projection_card_resume (card);
  g_assert_cmpuint (send_picture (src, sink, 8, 200, 250), ==, 250);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  nd_projection_card_unref (card);
}

int
main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/emite/proyeccion/zoom-congelar", zoom_freeze);
  g_test_add_func ("/emite/proyeccion/zonas-zoom", zoom_regions);
  g_test_add_func ("/emite/proyeccion/privacidad-compartida", shared_pause);
  g_test_add_func ("/emite/proyeccion/mostrar-y-volver", round_trip);
  g_test_add_func ("/emite/proyeccion/privacidad-video", privacy_video);
  g_test_add_func ("/emite/proyeccion/privacidad-audio", privacy_audio);
  g_test_add_func ("/emite/proyeccion/privacidad-png", privacy_png);
  g_test_add_func ("/emite/proyeccion/privacidad-audio-lifetime", privacy_audio_lifetime);
  return g_test_run ();
}
