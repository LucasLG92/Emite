#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <net/if.h>
#include <sys/random.h>
#include <avahi-client/publish.h>
#include <glib/gstdio.h>
#include <libsoup/soup.h>
#include <NetworkManager.h>

#include "nd-lan-share.h"
#include "nd-encoder-choice.h"
#include "nd-playlist-cache.h"
#include "nd-scale-cache.h"
#include "nd-video-bitrate.h"
#include "nd-video-frame-rate.h"
#include "nd-video-pipeline.h"
#include "nd-video-stats.h"

#define IDLE_ENCODER_SECONDS 30
#define STARTUP_TIMEOUT_SECONDS 20
#define INVITATION_NAME "pz.local"
#define ACCESS_CODE_DIGITS 4
#define ACCESS_CODE_SPACE 10000u
#define ATTEMPT_WINDOW G_TIME_SPAN_MINUTE
#define MAX_CLIENT_ATTEMPTS 5
#define MAX_SESSION_ATTEMPTS 30
#define HTTP_STATUS_TOO_MANY_REQUESTS 429

struct _NdLanShare
{
  GObject parent_instance;
  SoupServer *server;
  NdLanShare *producer;
  gboolean receiver_only;
  guint64 receiver_segments, highest_segment;
  gint64 last_segment;
  GPtrArray *projection_clients;
  GBytes *projection_png;
  GstElement *pipeline;
  GstElement *socket_sink; /* Borrowed from pipeline. */
  GInetAddressMask *network;
  AvahiEntryGroup *name_group;
  char *directory;
  char *base_path;
  char *url;
  char *host;
  char code[ACCESS_CODE_DIGITS + 1];
  GHashTable *failed_attempts;
  gint64 attempt_deadline;
  guint session_failures;
  guint port;
  guint bus_watch;
  NdLanCreateSource create_source;
  gpointer source_owner;
  guint idle_timer, startup_timer;
  gboolean defer_encoder, preparing;
  gint64 last_request, startup_deadline;
  GPtrArray *waiting;
  guint generation;
  guint64 sequence_base, next_sequence;
  NdPlaylistCache playlist_cache;
  GBytes *cached_segment;
  char *cached_name;
  GBytes *player_library;
};

G_DEFINE_TYPE (NdLanShare, nd_lan_share, G_TYPE_OBJECT)

static guint failed_signal, prepare_signal;

static NMIPAddress *
ipv4_address (NMActiveConnection *connection)
{
  if (!connection || nm_active_connection_get_state (connection) != NM_ACTIVE_CONNECTION_STATE_ACTIVATED)
    return NULL;

  const char *type = nm_active_connection_get_connection_type (connection);
  if (g_strcmp0 (type, NM_SETTING_WIRELESS_SETTING_NAME) != 0 &&
      g_strcmp0 (type, NM_SETTING_WIRED_SETTING_NAME) != 0)
    return NULL;

  NMIPConfig *config = nm_active_connection_get_ip4_config (connection);
  GPtrArray *addresses = config ? nm_ip_config_get_addresses (config) : NULL;
  return addresses && addresses->len ? g_ptr_array_index (addresses, 0) : NULL;
}

GInetAddress *
nd_lan_share_find_address (guint *prefix, guint *ifindex)
{
  g_autoptr(NMClient) client = nm_client_new (NULL, NULL);
  if (!client)
    return NULL;

  NMActiveConnection *connection = nm_client_get_primary_connection (client);
  NMIPAddress *address = ipv4_address (connection);
  const GPtrArray *connections = nm_client_get_active_connections (client);
  for (guint i = 0; !address && i < connections->len; i++)
    {
      connection = g_ptr_array_index (connections, i);
      address = ipv4_address (connection);
    }
  if (!address)
    return NULL;

  *prefix = nm_ip_address_get_prefix (address);
  const GPtrArray *devices = nm_active_connection_get_devices (connection);
  const char *iface = devices && devices->len ? nm_device_get_ip_iface (g_ptr_array_index (devices, 0)) : NULL;
  *ifindex = iface ? if_nametoindex (iface) : 0;
  return g_inet_address_new_from_string (nm_ip_address_get_address (address));
}

static gboolean
link_media_track (NdLanShare *self, GstElement *track, GstElement *hls,
                  const char *pad_name, GstElement *mux)
{
  if (!mux)
    return gst_element_link_pads (track, "src", hls, pad_name);

  g_autoptr(GstElement) tee = gst_element_factory_make ("tee", NULL);
  g_autoptr(GstElement) hls_queue = gst_element_factory_make ("queue", NULL);
  g_autoptr(GstElement) live_queue = gst_element_factory_make ("queue", NULL);
  if (!tee || !hls_queue || !live_queue)
    return FALSE;
  if (g_str_equal (pad_name, "video"))
    {
      nd_encoder_limit_encoded_queue (hls_queue);
      nd_encoder_limit_encoded_queue (live_queue);
    }
  gst_bin_add_many (GST_BIN (self->pipeline), gst_object_ref (tee),
                    gst_object_ref (hls_queue), gst_object_ref (live_queue), NULL);
  return gst_element_link (track, tee) && gst_element_link (tee, hls_queue) &&
         gst_element_link_pads (hls_queue, "src", hls, pad_name) &&
         gst_element_link_many (tee, live_queue, mux, NULL);
}

static gboolean
lan_encoder_available (gsize index, gpointer data)
{
  const char *const *names = data;
  return nd_encoder_ready (names[index], FALSE);
}

static gboolean
setup_pipeline (NdLanShare *self, GstElement *video, GstElement *audio, GError **error)
{
  /* Legacy AirPlay players buffer whole segments. Keep their live window at
   * three one-second segments, with an IDR at every segment boundary. */
  guint segment_seconds = self->receiver_only ? 1 : 2;
  guint fps = nd_video_frame_rate_get (G_OBJECT (video));
  guint kbps = nd_video_bitrate_get (G_OBJECT (video));
  const char *names[] = { "vah264enc", "vaapih264enc", "nvh264enc", "x264enc" };
  int selected = nd_encoder_choose (names, G_N_ELEMENTS (names), lan_encoder_available, names);
  if (selected < 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           "Falta un codificador H.264 funcional.");
      return FALSE;
    }
  const char *encoder_name = names[selected];
  gboolean nvenc = g_str_equal (encoder_name, "nvh264enc");
  gboolean x264 = g_str_equal (encoder_name, "x264enc");
  NdVideoProcessor processor;
  g_autoptr(GstElement) convert = nd_video_converter_new ("lan-convert", encoder_name, &processor);
  g_autoptr(GstElement) rate = gst_element_factory_make ("videorate", "lan-rate");
  g_autoptr(GstElement) filter = gst_element_factory_make ("capsfilter", "lan-format");
  g_autoptr(GstElement) encoder = nvenc ? nd_video_nvenc_new ("lan-encoder", kbps, segment_seconds * fps) :
    gst_element_factory_make (encoder_name, "lan-encoder");
  g_autoptr(GstElement) parser = gst_element_factory_make ("h264parse", "lan-h264");
  g_autoptr(GstElementFactory) splitmux = gst_element_factory_find ("splitmuxsink");
  g_autoptr(GstElementFactory) mpegts = gst_element_factory_find ("mpegtsmux");
  g_autoptr(GstElement) sink = splitmux && mpegts ? gst_element_factory_make ("hlssink2", "lan-hls") : NULL;
  if (!convert || !rate || !filter || !encoder || !parser || !sink)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           "Falta un codificador H.264 o un complemento HLS de GStreamer.");
      return FALSE;
    }

  if (x264)
    {
      gst_util_set_object_arg (G_OBJECT (encoder), "speed-preset", "veryfast");
      gst_util_set_object_arg (G_OBJECT (encoder), "tune", "zerolatency");
      g_object_set (encoder, "bitrate", kbps, "key-int-max", segment_seconds * fps, NULL);
    }
  else if (g_str_equal (encoder_name, "vah264enc"))
    g_object_set (encoder, "bitrate", kbps, "key-int-max", segment_seconds * fps,
                  "b-frames", 0u, NULL);
  else if (g_str_equal (encoder_name, "vaapih264enc"))
    g_object_set (encoder, "bitrate", kbps, "keyframe-period", segment_seconds * fps,
                  "prediction-type", 1, NULL);
  g_autoptr(GstCaps) caps = nd_video_raw_caps_new (1920, 1080, fps, processor);
  if (processor == ND_VIDEO_PROCESSOR_CPU)
    gst_caps_set_simple (caps, "format", G_TYPE_STRING, x264 ? "I420" : "NV12", NULL);
  g_object_set (filter, "caps", caps, NULL);
  nd_scale_cache_attach (convert);
  g_object_set (parser, "config-interval", -1, NULL);
  nd_video_stats_watch (encoder, video);

  g_autofree char *playlist = g_build_filename (self->directory, "video.m3u8", NULL);
  g_autofree char *pattern = g_strdup_printf ("segment%u-%%08d.ts", self->generation);
  g_autofree char *segments = g_build_filename (self->directory, pattern, NULL);
  g_object_set (sink, "playlist-location", playlist, "location", segments,
                "target-duration", segment_seconds, "playlist-length", self->receiver_only ? 3u : 6u, "max-files", 12u, NULL);

  self->pipeline = gst_pipeline_new ("pizarra-lan");
  gst_bin_add_many (GST_BIN (self->pipeline), video, gst_object_ref (convert), gst_object_ref (rate),
                    gst_object_ref (filter), gst_object_ref (encoder), gst_object_ref (parser),
                    gst_object_ref (sink), NULL);
  g_autoptr(GstElement) mux = self->receiver_only ? gst_element_factory_make ("mpegtsmux", NULL) : NULL;
  g_autoptr(GstElement) sockets = mux ? gst_element_factory_make ("multisocketsink", NULL) : NULL;
  gboolean linked = TRUE;
  if (sockets)
    {
      g_object_set (mux, "alignment", 7, NULL);
      g_object_set (sockets, "sync", FALSE, "async", FALSE, "buffers-max", 2048,
                    "timeout", (guint64) (8 * GST_SECOND), NULL);
      gst_bin_add_many (GST_BIN (self->pipeline), gst_object_ref (mux), gst_object_ref (sockets), NULL);
      linked = gst_element_link (mux, sockets);
      self->socket_sink = sockets;
    }
  else
    gst_clear_object (&mux);
  linked = linked && gst_element_link_many (video, convert, rate, filter, encoder, parser, NULL) &&
           link_media_track (self, parser, sink, "video", mux);

  if (linked && audio)
    {
      GstElement *aac = gst_parse_bin_from_description ("audioconvert ! audioresample ! "
        "avenc_aac bitrate=128000 ! aacparse", TRUE, error);
      if (!aac || (error && *error))
        {
          g_clear_pointer (&aac, gst_object_unref);
          return FALSE;
        }
      gst_bin_add_many (GST_BIN (self->pipeline), audio, aac, NULL);
      linked = gst_element_link (audio, aac) && link_media_track (self, aac, sink, "audio", mux);
    }
  if (!linked)
    g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "No se pudo preparar el vídeo para el enlace local.");
  return linked;
}

static gboolean
segment_name (const char *name, guint64 *generation, guint64 *index)
{
  if (!g_str_has_prefix (name, "segment"))
    return FALSE;
  const char *digits = name + strlen ("segment");
  gsize n = strspn (digits, "0123456789");
  if (!n || n > 10 || digits[n] != '-')
    return FALSE;
  *generation = g_ascii_strtoull (digits, NULL, 10);
  digits += n + 1;
  n = strspn (digits, "0123456789");
  if (n < 8 || n > 10 || !g_str_equal (digits + n, ".ts"))
    return FALSE;
  *index = g_ascii_strtoull (digits, NULL, 10);
  return TRUE;
}

static gboolean
random_bytes (void *buffer, size_t size)
{
  ssize_t count;
  do
    count = getrandom (buffer, size, 0);
  while (count < 0 && errno == EINTR);
  return count >= 0 && (size_t) count == size;
}

static gboolean
generate_code (NdLanShare *self)
{
  guint32 value;
  do
    {
      if (!random_bytes (&value, sizeof value))
        return FALSE;
    }
  while (value >= G_MAXUINT32 - (G_MAXUINT32 % ACCESS_CODE_SPACE));
  g_snprintf (self->code, sizeof self->code, "%0*u", ACCESS_CODE_DIGITS, value % ACCESS_CODE_SPACE);
  return TRUE;
}

static guint
check_code (NdLanShare *self, GInetAddress *client, const char *input, guint *retry_after)
{
  char code[ACCESS_CODE_DIGITS + 1] = { 0 };
  guint digits = 0;
  for (const char *ch = input; *ch; ch++)
    {
      if (g_ascii_isspace (*ch) || *ch == '-')
        continue;
      if (!g_ascii_isdigit (*ch) || digits == ACCESS_CODE_DIGITS)
        return SOUP_STATUS_NOT_FOUND;
      code[digits++] = *ch;
    }
  if (digits != ACCESS_CODE_DIGITS)
    return SOUP_STATUS_NOT_FOUND;

  gint64 now = g_get_monotonic_time ();
  if (now >= self->attempt_deadline)
    {
      self->attempt_deadline = now + ATTEMPT_WINDOW;
      self->session_failures = 0;
      g_hash_table_remove_all (self->failed_attempts);
    }

  g_autofree char *address = g_inet_address_to_string (client);
  guint failures = GPOINTER_TO_UINT (g_hash_table_lookup (self->failed_attempts, address));
  if (failures >= MAX_CLIENT_ATTEMPTS || self->session_failures >= MAX_SESSION_ATTEMPTS)
    {
      *retry_after = (self->attempt_deadline - now + G_TIME_SPAN_SECOND - 1) / G_TIME_SPAN_SECOND;
      return HTTP_STATUS_TOO_MANY_REQUESTS;
    }

  if (g_str_equal (code, self->code))
    return SOUP_STATUS_OK;

  g_hash_table_replace (self->failed_attempts, g_steal_pointer (&address), GUINT_TO_POINTER (failures + 1));
  self->session_failures++;
  return SOUP_STATUS_NOT_FOUND;
}

static gboolean start_media (NdLanShare *self, GstElement *video, GstElement *audio, GError **error);

static void
release_media (NdLanShare *self)
{
  g_clear_handle_id (&self->bus_watch, g_source_remove);
  if (self->pipeline)
    gst_element_set_state (self->pipeline, GST_STATE_NULL);
  self->socket_sink = NULL;
  gst_clear_object (&self->pipeline);
  g_clear_pointer (&self->cached_segment, g_bytes_unref);
  g_clear_pointer (&self->cached_name, g_free);
  nd_playlist_cache_clear (&self->playlist_cache);
  if (self->directory && !self->producer)
    {
      g_autoptr(GDir) directory = g_dir_open (self->directory, 0, NULL);
      const char *name;
      while (directory && (name = g_dir_read_name (directory)))
        {
          g_autofree char *file = g_build_filename (self->directory, name, NULL);
          g_unlink (file);
        }
      g_rmdir (self->directory);
    }
  g_clear_pointer (&self->directory, g_free);
}

static gboolean
idle_encoder (gpointer data)
{
  NdLanShare *self = data;
  gint64 remaining = self->last_request + IDLE_ENCODER_SECONDS * G_TIME_SPAN_SECOND - g_get_monotonic_time ();
  self->idle_timer = 0;
  if (remaining > 0)
    self->idle_timer = g_timeout_add_seconds ((remaining + G_TIME_SPAN_SECOND - 1) / G_TIME_SPAN_SECOND,
                                              idle_encoder, self);
  else
    {
      release_media (self);
      g_clear_pointer (&self->player_library, g_bytes_unref);
      self->sequence_base = self->next_sequence;
      self->generation++;
    }
  return G_SOURCE_REMOVE;
}

static gboolean
touch_media (NdLanShare *self, GError **error)
{
  if (!self->create_source)
    return TRUE;
  self->last_request = g_get_monotonic_time ();
  if (self->defer_encoder)
    {
      /* Only authorized player and manifest requests reach this point. */
      if (!self->preparing)
        {
          self->preparing = TRUE;
          self->startup_deadline = self->last_request + STARTUP_TIMEOUT_SECONDS * G_TIME_SPAN_SECOND;
          g_signal_emit (self, prepare_signal, 0);
        }
      return TRUE;
    }
  if (self->pipeline)
    return TRUE;
  g_autoptr(GstElement) video = NULL, audio = NULL;
  if (!self->create_source (self->source_owner, &video, &audio, error) ||
      !start_media (self, video, audio, error))
    return FALSE;
  self->idle_timer = g_timeout_add_seconds (IDLE_ENCODER_SECONDS, idle_encoder, self);
  self->startup_deadline = self->last_request + STARTUP_TIMEOUT_SECONDS * G_TIME_SPAN_SECOND;
  return TRUE;
}

/* HLS players can retain their previous playlist across sleep. Keep media
 * sequence numbers increasing and identify the new encoder timeline. */
static char *
read_playlist (NdLanShare *self)
{
  if (!self->directory)
    return NULL;
  g_autofree char *path = g_build_filename (self->directory, "video.m3u8", NULL);
  return nd_playlist_cache_read (&self->playlist_cache, path, self->generation,
                                 self->sequence_base, &self->next_sequence);
}

static void
respond_playlist (SoupServerMessage *message, const char *playlist)
{
  if (playlist)
    {
      soup_server_message_set_response (message, "application/vnd.apple.mpegurl", SOUP_MEMORY_COPY,
                                        playlist, strlen (playlist));
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
    }
  else
    {
      soup_message_headers_append (soup_server_message_get_response_headers (message), "Retry-After", "1");
      soup_server_message_set_status (message, SOUP_STATUS_SERVICE_UNAVAILABLE, NULL);
    }
}

static void
finish_waiters (NdLanShare *self, const char *playlist)
{
  while (self->waiting && self->waiting->len)
    {
      g_autoptr(SoupServerMessage) msg = g_ptr_array_steal_index_fast (self->waiting, self->waiting->len - 1);
      g_signal_handlers_disconnect_by_data (msg, self);
      respond_playlist (msg, playlist);
      soup_server_message_unpause (msg);
    }
}

void
nd_lan_share_defer_encoder (NdLanShare *self)
{
  self->defer_encoder = TRUE;
}

void
nd_lan_share_encoder_ready (NdLanShare *self)
{
  if (!self->preparing)
    return;
  g_autoptr(NdLanShare) hold = g_object_ref (self);
  self->preparing = self->defer_encoder = FALSE;
  g_autoptr(GError) error = NULL;
  if (!touch_media (self, &error))
    {
      g_clear_handle_id (&self->startup_timer, g_source_remove);
      finish_waiters (self, NULL);
      g_signal_emit (self, failed_signal, 0, error ? error->message : "No se pudo iniciar el vídeo");
    }
}

static gboolean
first_playlist (gpointer data)
{
  g_autoptr(NdLanShare) self = g_object_ref (data);
  g_autofree char *playlist = read_playlist (self);
  if (!playlist && g_get_monotonic_time () < self->startup_deadline && self->waiting->len)
    return G_SOURCE_CONTINUE;
  self->startup_timer = 0;
  gboolean stalled = !playlist && self->waiting->len && self->next_sequence == self->sequence_base;
  finish_waiters (self, playlist);
  if (stalled)
    g_signal_emit (self, failed_signal, 0, "La captura del enlace no produjo vídeo a tiempo.");
  return G_SOURCE_REMOVE;
}

static void
viewer_disconnected (SoupServerMessage *message, NdLanShare *self)
{
  g_signal_handlers_disconnect_by_data (message, self);
  g_ptr_array_remove_fast (self->waiting, message);
}

static void
respond_bytes (SoupServerMessage *message, const char *mime, GBytes *bytes)
{
  soup_message_headers_set_content_type (soup_server_message_get_response_headers (message), mime, NULL);
  soup_message_body_append_bytes (soup_server_message_get_response_body (message), bytes);
  soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
}

/* libsoup handles the request and peer checks. GStreamer owns writes once the
 * unbounded response begins and drops clients that stop reading. */
static void
serve_continuous (NdLanShare *self, SoupServerMessage *message)
{
  SoupMessageHeaders *headers = soup_server_message_get_response_headers (message);
  soup_message_headers_set_content_type (headers, "video/mp2t", NULL);
  if (soup_server_message_get_method (message) == SOUP_METHOD_HEAD)
    {
      soup_server_message_set_status (message, SOUP_STATUS_OK, NULL);
      return;
    }
  guint viewers = 0;
  g_object_get (self->socket_sink, "num-handles", &viewers, NULL);
  GSocket *socket = soup_server_message_get_socket (message);
  int fd = socket && viewers < 3 ? fcntl (g_socket_get_fd (socket), F_DUPFD_CLOEXEC, 3) : -1;
  if (fd < 0)
    {
      soup_server_message_set_status (message, SOUP_STATUS_SERVICE_UNAVAILABLE, NULL);
      return;
    }
  g_autoptr(GSocket) duplicate = g_socket_new_from_fd (fd, NULL);
  if (!duplicate)
    {
      close (fd);
      soup_server_message_set_status (message, SOUP_STATUS_INTERNAL_SERVER_ERROR, NULL);
      return;
    }
  GIOStream *stream = soup_server_message_steal_connection (message);
  if (!stream)
    return;
  /* The duplicate owns the stolen stream, which keeps the original socket
   * alive until multisocketsink drops its reference to the duplicate. */
  g_object_set_data_full (G_OBJECT (duplicate), "emite-http-stream", stream, g_object_unref);
  g_socket_set_blocking (duplicate, FALSE);
  static const char response[] = "HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\n"
                                 "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
  if (g_socket_send (duplicate, response, sizeof response - 1, NULL, NULL) == sizeof response - 1)
    g_signal_emit_by_name (self->socket_sink, "add", duplicate);
}

static void
serve (SoupServer *server, SoupServerMessage *message, const char *path,
       GHashTable *query, gpointer data)
{
  g_autoptr(NdLanShare) self = g_object_ref (data);
  GSocketAddress *remote = soup_server_message_get_remote_address (message);
  const char *method = soup_server_message_get_method (message);
  if (!G_IS_INET_SOCKET_ADDRESS (remote) ||
      !g_inet_address_mask_matches (self->network, g_inet_socket_address_get_address (G_INET_SOCKET_ADDRESS (remote))) ||
      (method != SOUP_METHOD_GET && method != SOUP_METHOD_HEAD))
    {
      soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
      return;
    }

  if (self->receiver_only)
    {
      const char *file = g_str_has_prefix (path, self->base_path) ? path + strlen (self->base_path) : "";
      if (self->socket_sink && g_str_equal (file, "live.ts"))
        {
          serve_continuous (self, message);
          return;
        }
      guint64 gen, index;
      if (!g_str_equal (file, "video.m3u8") && !segment_name (file, &gen, &index))
        {
          soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
          return;
        }
    }

  SoupMessageHeaders *headers = soup_server_message_get_response_headers (message);
  soup_message_headers_append (headers, "Cache-Control", "no-store");
  soup_message_headers_append (headers, "Referrer-Policy", "no-referrer");
  g_autofree char *private_policy = self->projection_clients ?
    g_strdup_printf ("; img-src blob:; connect-src 'self' ws://127.0.0.1:%u", self->port) : NULL;
  g_autofree char *policy = g_strconcat (
    "default-src 'none'; script-src 'self'; style-src 'self'; worker-src blob:; "
    "media-src 'self' blob:; frame-ancestors 'none'; form-action 'self'; base-uri 'self'",
    private_policy ? private_policy : "; connect-src 'self'", NULL);
  soup_message_headers_append (headers, "Content-Security-Policy", policy);

  const char *name;
  guint status = SOUP_STATUS_OK;
  const char *join_error = NULL;
  if (g_str_has_prefix (path, self->base_path))
    {
      name = path + strlen (self->base_path);
      if (!*name)
        name = "player.html";
    }
  else if (g_str_equal (path, "/") ||
           (strlen (path) == ACCESS_CODE_DIGITS + 1 && strspn (path + 1, "0123456789") == ACCESS_CODE_DIGITS))
    {
      const char *code = path[1] ? path + 1 : (query ? g_hash_table_lookup (query, "code") : NULL);
      if (code && *code)
        {
          guint retry_after = 0;
          status = check_code (self, g_inet_socket_address_get_address (G_INET_SOCKET_ADDRESS (remote)),
                               code, &retry_after);
          if (status == SOUP_STATUS_OK)
            {
              soup_server_message_set_redirect (message, SOUP_STATUS_SEE_OTHER, self->base_path);
              return;
            }
          if (status == HTTP_STATUS_TOO_MANY_REQUESTS)
            {
              g_autofree char *seconds = g_strdup_printf ("%u", retry_after);
              soup_message_headers_append (headers, "Retry-After", seconds);
              join_error = "Demasiados intentos. Espera hasta un minuto o entra con el QR.";
            }
          else
            join_error = "Código incorrecto o caducado. Pide el código de la emisión actual.";
        }
      name = "join.html";
    }
  else if (g_str_equal (path, "/join.css"))
    name = "join.css";
  else
    {
      soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
      return;
    }
  gboolean manifest = g_str_equal (name, "video.m3u8");
  if (self->create_source && (manifest || g_str_equal (name, "player.html")))
    {
      g_autoptr(GError) error = NULL;
      if (!touch_media (self, &error))
        {
          soup_server_message_set_status (message, SOUP_STATUS_SERVICE_UNAVAILABLE, NULL);
          g_signal_emit (self, failed_signal, 0, error->message);
          return;
        }
    }
  static const struct { const char *name; const char *mime; } assets[] = {
    { "join.html", "text/html; charset=utf-8" }, { "join.css", "text/css" },
    { "player.html", "text/html; charset=utf-8" }, { "player.css", "text/css" },
    { "player.js", "application/javascript" }, { "hls.js", "application/javascript" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (assets); i++)
    if (g_str_equal (name, assets[i].name))
      {
        g_autofree char *resource = g_strconcat ("/local/pizarra/lan/", name, NULL);
        gboolean library = g_str_equal (name, "hls.js");
        g_autoptr(GBytes) bytes = library && self->player_library ? g_bytes_ref (self->player_library) :
          g_resources_lookup_data (resource, 0, NULL);
        if (library && bytes && !self->player_library)
          self->player_library = g_bytes_ref (bytes);
        if (!bytes)
          break;
        gsize size;
        const char *body = g_bytes_get_data (bytes, &size);
        if (join_error || g_str_equal (name, "player.html"))
          {
            GString *page = g_string_new_len (body, size);
            if (join_error)
              {
                g_autofree char *error_html = g_strdup_printf (
                  "<p id=\"code-error\" class=\"field-error\" role=\"alert\">%s</p>", join_error);
                g_string_replace (page, "<!-- JOIN_ERROR -->", error_html, 1);
              }
            else
              {
                g_string_replace (page, "@STREAM_PATH@", self->base_path, 1);
                g_string_replace (page, "@PROJECTION@", self->projection_clients ? "data-projection" : "", 1);
              }
            size = page->len;
            soup_server_message_set_response (message, assets[i].mime, SOUP_MEMORY_TAKE,
                                              g_string_free (page, FALSE), size);
          }
        else
          respond_bytes (message, assets[i].mime, bytes);
        soup_server_message_set_status (message, status,
                                        status == HTTP_STATUS_TOO_MANY_REQUESTS ? "Too Many Requests" : NULL);
        return;
      }

  if (manifest)
    {
      g_autofree char *playlist = read_playlist (self->producer ? self->producer : self);
      if (playlist || !self->create_source || g_get_monotonic_time () >= self->startup_deadline)
        respond_playlist (message, playlist);
      else
        {
          soup_server_message_pause (message);
          g_ptr_array_add (self->waiting, g_object_ref (message));
          g_signal_connect (message, "disconnected", G_CALLBACK (viewer_disconnected), self);
          if (!self->startup_timer)
            self->startup_timer = g_timeout_add (150, first_playlist, self);
        }
      return;
    }
  guint64 generation, index;
  if (self->directory && segment_name (name, &generation, &index))
    {
      NdLanShare *media = self->producer ? self->producer : self;
      if (generation == media->generation && index >= media->next_sequence - media->sequence_base)
        g_free (read_playlist (media));
      if (generation != media->generation || index >= media->next_sequence - media->sequence_base)
        {
          soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
          return;
        }
      if (g_strcmp0 (media->cached_name, name) != 0)
        {
          g_autofree char *file = g_build_filename (self->directory, name, NULL);
          g_autoptr(GMappedFile) mapped = g_mapped_file_new (file, FALSE, NULL);
          if (!mapped)
            {
              soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
              return;
            }
          g_clear_pointer (&media->cached_segment, g_bytes_unref);
          g_free (media->cached_name);
          media->cached_segment = g_mapped_file_get_bytes (mapped);
          media->cached_name = g_strdup (name);
        }
      self->last_request = g_get_monotonic_time ();
      if (self->receiver_only && method == SOUP_METHOD_GET &&
          (!self->receiver_segments || index > self->highest_segment))
        {
          self->highest_segment = index;
          self->receiver_segments++;
          self->last_segment = self->last_request;
        }
      respond_bytes (message, "video/mp2t", media->cached_segment);
      return;
    }
  soup_server_message_set_status (message, SOUP_STATUS_NOT_FOUND, NULL);
}

static gboolean
pipeline_message (GstBus *bus, GstMessage *message, gpointer data)
{
  if (GST_MESSAGE_TYPE (message) == GST_MESSAGE_ERROR || GST_MESSAGE_TYPE (message) == GST_MESSAGE_EOS)
    {
      g_autoptr(NdLanShare) self = g_object_ref (data);
      g_autoptr(GError) error = NULL;
      if (GST_MESSAGE_TYPE (message) == GST_MESSAGE_ERROR)
        gst_message_parse_error (message, &error, NULL);
      g_signal_emit (self, failed_signal, 0, error ? error->message : "La captura terminó.");
    }
  return G_SOURCE_CONTINUE;
}

static NdLanShare *
new_endpoint (GInetAddress *address, guint prefix, GError **error)
{
  g_return_val_if_fail (g_inet_address_get_family (address) == G_SOCKET_FAMILY_IPV4 && prefix > 0 && prefix <= 32, NULL);
  g_autoptr(NdLanShare) self = g_object_new (nd_lan_share_get_type (), NULL);
  guint8 token[16];
  if (!random_bytes (token, sizeof token) || !generate_code (self))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "No se pudo crear el enlace de acceso.");
      return NULL;
    }
  g_autoptr(GString) base = g_string_new ("/");
  for (guint i = 0; i < sizeof token; i++)
    g_string_append_printf (base, "%02x", token[i]);
  g_string_append_c (base, '/');
  self->base_path = g_string_free (g_steal_pointer (&base), FALSE);

  guint8 subnet[4];
  const guint8 *ip = g_inet_address_to_bytes (address);
  for (guint i = 0; i < sizeof subnet; i++)
    subnet[i] = ip[i] & (0xff << CLAMP (8 - (gint) prefix + (gint) i * 8, 0, 8));
  g_autoptr(GInetAddress) network = g_inet_address_new_from_bytes (subnet, G_SOCKET_FAMILY_IPV4);
  self->network = g_inet_address_mask_new (network, prefix, error);
  if (!self->network)
    return NULL;

  self->server = soup_server_new (NULL, NULL);
  g_autoptr(GSocketAddress) bind_address = g_inet_socket_address_new (address, 8787);
  g_autoptr(GError) bind_error = NULL;
  if (!soup_server_listen (self->server, bind_address, 0, &bind_error))
    {
      if (!g_error_matches (bind_error, G_IO_ERROR, G_IO_ERROR_ADDRESS_IN_USE))
        {
          g_propagate_error (error, g_steal_pointer (&bind_error));
          return NULL;
        }
      g_clear_object (&bind_address);
      bind_address = g_inet_socket_address_new (address, 0);
      if (!soup_server_listen (self->server, bind_address, 0, error))
        return NULL;
    }
  soup_server_add_handler (self->server, NULL, serve, self, NULL);
  GSList *uris = soup_server_get_uris (self->server);
  self->host = g_inet_address_to_string (address);
  self->port = g_uri_get_port (uris->data);
  self->url = g_strdup_printf ("http://%s:%u%s", self->host, self->port, self->base_path);
  g_slist_free_full (uris, (GDestroyNotify) g_uri_unref);

  return g_steal_pointer (&self);
}

/* A second listener has its own PIN and QR token. Both serve the same HLS
 * segments, so revoking the student link never restarts Chrome's player. */
NdLanShare *
nd_lan_share_new_audience (NdLanShare *producer, GInetAddress *address, guint prefix, GError **error)
{
  g_autoptr(NdLanShare) self = new_endpoint (address, prefix, error);
  if (!self)
    return NULL;
  self->producer = g_object_ref (producer);
  self->directory = g_strdup (producer->directory);
  return g_steal_pointer (&self);
}

static gboolean
start_media (NdLanShare *self, GstElement *video, GstElement *audio, GError **error)
{
  self->directory = g_dir_make_tmp ("pizarra-lan-XXXXXX", error);
  if (!self->directory || !setup_pipeline (self, video, audio, error))
    return FALSE;
  g_autoptr(GstBus) bus = gst_element_get_bus (self->pipeline);
  self->bus_watch = gst_bus_add_watch (bus, pipeline_message, self);
  if (gst_element_set_state (self->pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "No se pudo iniciar el codificador de vídeo.");
      return FALSE;
    }
  return TRUE;
}

NdLanShare *
nd_lan_share_new (GInetAddress *address, guint prefix, GstElement *video, GstElement *audio, GError **error)
{
  g_autoptr(NdLanShare) self = new_endpoint (address, prefix, error);
  if (!self || !start_media (self, video, audio, error))
    return NULL;
  return g_steal_pointer (&self);
}

/* Use the route to this receiver, including on hosts with a second NIC or VPN.
 * Connecting a UDP socket selects the local address without sending a packet. */
NdLanShare *
nd_lan_share_new_receiver (GInetAddress *peer, GstElement *video, GstElement *audio, GError **error)
{
  g_autoptr(GSocket) route = g_socket_new (G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_DATAGRAM,
                                           G_SOCKET_PROTOCOL_UDP, error);
  g_autoptr(GSocketAddress) remote = g_inet_socket_address_new (peer, 7000);
  if (!route || !g_socket_connect (route, remote, NULL, error))
    return NULL;
  g_autoptr(GSocketAddress) local = g_socket_get_local_address (route, error);
  if (!local)
    return NULL;
  GInetAddress *address = g_inet_socket_address_get_address (G_INET_SOCKET_ADDRESS (local));
  g_autoptr(NdLanShare) self = new_endpoint (address, 32, error);
  if (!self)
    return NULL;
  g_clear_object (&self->network);
  self->network = g_inet_address_mask_new (peer, 32, error);
  self->receiver_only = TRUE;
  if (!self->network || !start_media (self, video, audio, error))
    return NULL;
  return g_steal_pointer (&self);
}

gboolean
nd_lan_share_continuous_bytes (NdLanShare *self, guint64 *bytes)
{
  if (!self->socket_sink)
    return FALSE;
  if (bytes)
    g_object_get (self->socket_sink, "bytes-served", bytes, NULL);
  return TRUE;
}

guint64
nd_lan_share_receiver_progress (NdLanShare *self, gint64 *last)
{
  if (last)
    *last = self->last_segment;
  return self->receiver_segments;
}

NdLanShare *
nd_lan_share_new_invitation (GInetAddress *address, guint prefix, NdLanCreateSource create_source,
                             gpointer owner, GError **error)
{
  NdLanShare *self = new_endpoint (address, prefix, error);
  if (self)
    {
      self->create_source = create_source;
      self->source_owner = owner;
      self->waiting = g_ptr_array_new_with_free_func (g_object_unref);
    }
  return self;
}

static void
projection_send (NdLanShare *self, SoupWebsocketConnection *client)
{
  if (soup_websocket_connection_get_state (client) != SOUP_WEBSOCKET_STATE_OPEN)
    return;
  if (self->projection_png)
    soup_websocket_connection_send_message (client, SOUP_WEBSOCKET_DATA_BINARY, self->projection_png);
  else
    soup_websocket_connection_send_text (client, "hide");
}

static void
projection_closed (SoupWebsocketConnection *client, NdLanShare *self)
{
  g_ptr_array_remove_fast (self->projection_clients, client);
}

static void
projection_connected (SoupServer *server, SoupServerMessage *message, const char *path,
                      SoupWebsocketConnection *client, gpointer data)
{
  NdLanShare *self = data;
  g_ptr_array_add (self->projection_clients, g_object_ref (client));
  g_signal_connect_object (client, "closed", G_CALLBACK (projection_closed), self, 0);
  projection_send (self, client);
}

void
nd_lan_share_enable_projection (NdLanShare *self)
{
  /* Only the private player mirrored by Chrome receives the card. */
  g_return_if_fail (g_str_equal (self->host, "127.0.0.1") && !self->projection_clients);
  self->projection_clients = g_ptr_array_new_with_free_func (g_object_unref);
  g_autofree char *path = g_strconcat (self->base_path, "projection", NULL);
  g_autofree char *origin = g_strdup_printf ("http://127.0.0.1:%u", self->port);
  soup_server_add_websocket_handler (self->server, path, origin, NULL, projection_connected, self, NULL);
}

void
nd_lan_share_set_projection (NdLanShare *self, GBytes *png)
{
  g_return_if_fail (self->projection_clients);
  g_clear_pointer (&self->projection_png, g_bytes_unref);
  self->projection_png = png ? g_bytes_ref (png) : NULL;
  for (guint i = 0; i < self->projection_clients->len; i++)
    projection_send (self, g_ptr_array_index (self->projection_clients, i));
}

const char *
nd_lan_share_get_url (NdLanShare *self)
{
  return self->url;
}

guint
nd_lan_share_get_port (NdLanShare *self)
{
  return self->port;
}

const char *
nd_lan_share_get_code (NdLanShare *self)
{
  return self->code;
}

static void
invitation_name_state (AvahiEntryGroup *group, AvahiEntryGroupState state, void *data)
{
  if (state == AVAHI_ENTRY_GROUP_COLLISION || state == AVAHI_ENTRY_GROUP_FAILURE)
    g_debug ("The short Emite name could not be published on this network");
}

void
nd_lan_share_publish_name (NdLanShare *self, AvahiClient *client, guint ifindex)
{
  AvahiAddress address;
  if (!client || !ifindex || !avahi_address_parse (self->host, AVAHI_PROTO_INET, &address))
    return;

  self->name_group = avahi_entry_group_new (client, invitation_name_state, NULL);
  if (self->name_group &&
      (avahi_entry_group_add_address (self->name_group, ifindex, AVAHI_PROTO_INET,
                                      AVAHI_PUBLISH_NO_REVERSE, INVITATION_NAME, &address) < 0 ||
       avahi_entry_group_commit (self->name_group) < 0))
    g_clear_pointer (&self->name_group, avahi_entry_group_free);
}

const char *
nd_lan_share_get_name (NdLanShare *self)
{
  return self->name_group && avahi_entry_group_get_state (self->name_group) == AVAHI_ENTRY_GROUP_ESTABLISHED ?
    INVITATION_NAME : NULL;
}

char *
nd_lan_share_invitation (NdLanShare *self, const char *hostname)
{
  return g_strdup_printf ("http://%s:%u/%s", hostname ? hostname : self->host,
                          self->port, self->code);
}

gboolean
nd_lan_share_is_ready (NdLanShare *self)
{
  g_autofree char *playlist = g_build_filename (self->directory, "video.m3u8", NULL);
  g_autofree char *body = NULL;
  if (!g_file_get_contents (playlist, &body, NULL, NULL))
    return FALSE;
  const char *entry = body;
  for (guint i = 0; i < 3; i++, entry++)
    if (!(entry = strstr (entry, "#EXTINF:")))
      return FALSE;
  return TRUE;
}

static void
nd_lan_share_finalize (GObject *object)
{
  NdLanShare *self = ND_LAN_SHARE (object);
  if (self->projection_clients)
    for (guint i = 0; i < self->projection_clients->len; i++)
      {
        SoupWebsocketConnection *client = g_ptr_array_index (self->projection_clients, i);
        g_signal_handlers_disconnect_by_data (client, self);
        if (soup_websocket_connection_get_state (client) == SOUP_WEBSOCKET_STATE_OPEN)
          soup_websocket_connection_close (client, SOUP_WEBSOCKET_CLOSE_GOING_AWAY, NULL);
      }
  g_clear_pointer (&self->projection_clients, g_ptr_array_unref);
  g_clear_pointer (&self->projection_png, g_bytes_unref);
  finish_waiters (self, NULL);
  if (self->server)
    soup_server_disconnect (self->server);
  g_clear_object (&self->server);
  g_clear_pointer (&self->name_group, avahi_entry_group_free);
  g_clear_handle_id (&self->idle_timer, g_source_remove);
  g_clear_handle_id (&self->startup_timer, g_source_remove);
  g_clear_pointer (&self->waiting, g_ptr_array_unref);
  g_clear_pointer (&self->player_library, g_bytes_unref);
  release_media (self);
  g_clear_object (&self->producer);
  g_free (self->base_path);
  g_free (self->url);
  g_free (self->host);
  g_hash_table_unref (self->failed_attempts);
  g_clear_object (&self->network);
  G_OBJECT_CLASS (nd_lan_share_parent_class)->finalize (object);
}

static void
nd_lan_share_class_init (NdLanShareClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = nd_lan_share_finalize;
  prepare_signal = g_signal_new ("prepare-encoder", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
  failed_signal = g_signal_new ("failed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
nd_lan_share_init (NdLanShare *self)
{
  self->failed_attempts = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}
