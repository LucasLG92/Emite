#include "../nd-switch.h"
#include <gst/app/gstappsink.h>

static GstElement *pattern (const char *name)
{
  GstElement *source = gst_element_factory_make ("videotestsrc", NULL);
  g_object_set (source, "is-live", TRUE, NULL);
  gst_util_set_object_arg (G_OBJECT (source), "pattern", name);
  return source;
}

static int pixel (GstElement *sink)
{
  g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample (GST_APP_SINK (sink), GST_SECOND);
  g_assert_nonnull (sample);
  guint8 value = 0;
  gst_buffer_extract (gst_sample_get_buffer (sample), 0, &value, 1);
  return value;
}

int main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_autoptr(GstElement) pipeline = gst_pipeline_new (NULL);
  GstElement *slot = nd_switch_new (pattern ("black"));
  GstElement *sink = gst_element_factory_make ("appsink", NULL);
  g_object_set (sink, "sync", FALSE, "max-buffers", 2u, NULL);
  gst_bin_add_many (GST_BIN (pipeline), slot, sink, NULL);
  g_autoptr(GstCaps) caps = gst_caps_from_string ("video/x-raw,format=I420,width=64,height=48,framerate=30/1");
  g_assert_true (gst_element_link_filtered (slot, sink, caps));
  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  g_assert_cmpint (pixel (sink), <, 40);
  for (int i=0; i<4; i++)
    {
      gboolean white = !(i%2);
      g_assert_true (nd_switch_replace (slot, pattern (white ? "white" : "black")));
      int v = 0;
      for (int j=0; j<4; j++) v = pixel (sink);
      g_assert_true (white ? v>220 : v<40);
      g_assert_cmpuint (GST_BIN_NUMCHILDREN (slot), ==, 1);
    }
  gst_element_set_state (pipeline, GST_STATE_NULL);
  return 0;
}
