#include "../nd-lan-share.h"
#include "../nd-projection-card.h"
#include "../nd-encoder-choice.h"
#include "../nd-video-stats.h"
#include <libsoup/soup.h>

static guint probes, starts, viewers;
static GMainLoop *loop;
static NdVideoStats *stats;
static NdProjectionCard *card;

static gboolean
make_source (gpointer data, GstElement **video, GstElement **audio, GError **error)
{
  starts++;
  GstElement *src = gst_parse_bin_from_description (
    "videotestsrc is-live=true pattern=ball ! capsfilter caps=video/x-raw,format=BGRx,width=640,height=360,framerate=30/1",
    TRUE, error);
  if (!src)
    return FALSE;
  *video = gst_object_ref_sink (nd_projection_card_wrap (card, src, 30));
  nd_video_stats_bind (*video, stats);
  *audio = NULL;
  return TRUE;
}

static void
ready (GObject *object, GAsyncResult *result, gpointer data)
{
  g_assert_true (nd_encoder_scan_finish (result));
  nd_lan_share_encoder_ready (ND_LAN_SHARE (object));
}

static gboolean
probe_software (const char *name, const char *profile, GCancellable *cancel)
{
  return g_str_equal (name, "x264enc") && nd_encoder_probe_cancellable (name, profile, cancel);
}

static void
prepare (NdLanShare *share, gpointer data)
{
  probes++;
  nd_encoder_scan_async (G_OBJECT (share), FALSE, probe_software, data, ready);
}

static void
player_loaded (GObject *client, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = soup_session_send_and_read_finish (SOUP_SESSION (client), result, &error);
  g_assert_no_error (error);
  g_assert_cmpuint (soup_message_get_status (SOUP_MESSAGE (data)), ==, SOUP_STATUS_OK);
  g_assert_nonnull (g_strstr_len (g_bytes_get_data (bytes, NULL), g_bytes_get_size (bytes), "player.js"));
  g_assert_cmpuint (probes + starts, ==, 0);
  g_main_loop_quit (loop);
}

static void
response (GObject *client, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = soup_session_send_and_read_finish (SOUP_SESSION (client), result, &error);
  g_assert_no_error (error);
  gsize size;
  const char *body = g_bytes_get_data (bytes, &size);
  g_assert_nonnull (g_strstr_len (body, size, "#EXTINF:"));
  if (++viewers == 2)
    g_main_loop_quit (loop);
}

static void
assert_still_encoding (void)
{
  guint64 before = nd_video_stats_sample (stats).frames;
  gint64 deadline = g_get_monotonic_time () + 3 * G_USEC_PER_SEC;
  while (nd_video_stats_sample (stats).frames < before + 8 && g_get_monotonic_time () < deadline)
    {
      g_main_context_iteration (NULL, FALSE);
      g_usleep (5000);
    }
  g_assert_cmpuint (nd_video_stats_sample (stats).frames, >=, before + 8);
}

static gboolean
timeout_cb (gpointer data)
{
  g_error ("No local playlist after 15 s");
  return G_SOURCE_REMOVE;
}

int main (int argc, char **argv)
{
  gst_init (&argc, &argv);
  g_test_init (&argc, &argv, NULL);
  const char *required[] = { "hlssink2", "x264enc", "videotestsrc", "h264parse", "mpegtsmux", NULL };
  for (int i = 0; required[i]; i++)
    {
      g_autoptr(GstElementFactory) plugin = gst_element_factory_find (required[i]);
      if (!plugin) return 77;
    }
  card = nd_projection_card_new ();
  stats = nd_video_stats_new ();
  loop = g_main_loop_new (NULL, FALSE);
  g_autoptr(GCancellable) cancel = g_cancellable_new ();
  g_autoptr(GInetAddress) addr = g_inet_address_new_loopback (G_SOCKET_FAMILY_IPV4);
  g_autoptr(NdLanShare) share = nd_lan_share_new_invitation (addr, 8, make_source, NULL, NULL);
  g_assert_nonnull (share);
  nd_lan_share_defer_encoder (share);
  g_assert_true (nd_lan_share_is_idle (share));
  g_signal_connect (share, "prepare-encoder", G_CALLBACK (prepare), cancel);
  g_autoptr(SoupSession) client = soup_session_new ();
  soup_session_set_proxy_resolver (client, NULL);
  g_autofree char *url = g_strconcat (nd_lan_share_get_url (share), "video.m3u8", NULL);
  g_assert_true (g_str_has_prefix (url, "http://127.0.0.1:"));
  g_autoptr(SoupMessage) page = soup_message_new ("GET", nd_lan_share_get_url (share));
  soup_session_send_and_read_async (client, page, 0, cancel, player_loaded, page);
  guint page_timeout = g_timeout_add_seconds (5, timeout_cb, NULL);
  g_main_loop_run (loop);
  g_source_remove (page_timeout);
  g_assert_cmpuint (probes + starts, ==, 0);
  for (int i=0; i<2; i++)
    {
      g_autoptr(SoupMessage) request = soup_message_new ("GET", url);
      soup_session_send_and_read_async (client, request, 0, cancel, response, NULL);
    }
  guint timeout = g_timeout_add_seconds (15, timeout_cb, NULL);
  g_main_loop_run (loop);
  g_source_remove (timeout);
  g_assert_false (nd_lan_share_is_idle (share));
  g_assert_cmpuint (probes, ==, 1);
  g_assert_cmpuint (starts, ==, 1);
  g_assert_cmpuint (viewers, ==, 2);
  NdVideoSample sample = nd_video_stats_sample (stats);
  g_assert_cmpuint (sample.frames, >, 0);
  g_print ("Viewers: %u, probes: %u, pipelines: %u, frames: %lu\n", viewers, probes, starts, sample.frames);
  nd_projection_card_set_zoom (card, TRUE);
  assert_still_encoding ();
  g_assert_true (nd_projection_card_freeze (card));
  assert_still_encoding ();
  nd_projection_card_resume (card);
  nd_projection_card_set_zoom (card, FALSE);
  assert_still_encoding ();
  g_assert_cmpuint (starts, ==, 1);
  g_clear_object (&share);
  nd_projection_card_unref (card);
  nd_video_stats_unref (stats);
  g_main_loop_unref (loop);
  return 0;
}
