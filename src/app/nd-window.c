/* gnome-nd-window.c
 *
 * Copyright 2018 Benjamin Berg <bberg@redhat.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <gst/gst.h>
#include <libportal-gtk4/portal-gtk4.h>
#include <avahi-common/malloc.h>
#include <avahi-gobject/ga-service-browser.h>
#include <avahi-gobject/ga-service-resolver.h>
#include <glib/gstdio.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <qrencode.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
#include "nd-window.h"
#include "nd-sharing.h"
#include "nd-cc-provider.h"
#include "nd-cc-sink.h"
#include "nd-dummy-provider.h"
#include "nd-lan-share.h"
#include "nd-projection-card.h"
#include "nd-meta-provider.h"
#include "nd-meta-sink.h"
#include "nd-nm-device-registry.h"
#include "nd-sink-list-model.h"
#include "nd-video-bitrate.h"
#include "nd-pacing.h"
#include "nd-classroom.h"
#include "nd-tray.h"
#include "nd-switch.h"
#include "nd-encoder-choice.h"
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include "nd-video-frame-rate.h"
#include "nd-video-stats.h"
#include "nd-scale-cache.h"
#include "nd-session-log.h"
#include "gnome-network-displays-config.h"
#include "nd-wfd-mice-provider.h"
#include "nd-wfd-p2p-sink.h"

#define CONNECT_TIMEOUT_SECONDS 60
#define MIRACAST_PEER_HELPER "/usr/lib/emite/miracast-peer"
#define LAN_FIREWALL_HELPER "/usr/lib/emite/lan-firewall"
#define AIRPLAY_FIREWALL_HELPER "/usr/lib/emite/airplay-firewall"

typedef struct
{
  int fd;
  guint32 node;
  guint bitrate_kbps;
  guint frame_rate;
  guint profile;
  gboolean automatic_bitrate;
  gboolean synthetic, switchable;
  GWeakRef slot;
  NdVideoStats *stats;
  NdProjectionCard *projection;
} ScreenSource;

typedef struct
{
  NdWindow *window;
  GCancellable *cancellable;
} CaptureRequest;

typedef enum
{
  SESSION_CONNECTING,
  SESSION_STREAMING,
  SESSION_INVITING,
  SESSION_ERROR,
} SessionView;

enum
{
  METRIC_FPS,
  METRIC_BITRATE,
  METRIC_SIZE,
  METRIC_DURATION,
  METRIC_COUNT,
};

#define BITRATE_HISTORY_LENGTH 24

typedef struct
{
  char *name;
  char *address;
  char *device_id;
  gboolean live_video;
  guint port;
} AirplayTarget;

/* Keep existing preferences and AirPlay pairings in place on upgrades. */
static char *
emite_config_path (const char *name)
{
  const char *root = g_get_user_config_dir ();
  g_autofree char *old = g_build_filename (root, "pizarra", name, NULL);
  char *path = g_build_filename (root, "emite", name, NULL);
  if (!g_file_test (path, G_FILE_TEST_EXISTS) && g_file_test (old, G_FILE_TEST_IS_REGULAR))
    {
      g_free (path);
      return g_steal_pointer (&old);
    }
  return path;
}

static void
airplay_target_free (AirplayTarget *target)
{
  g_free (target->name);
  g_free (target->address);
  g_free (target->device_id);
  g_free (target);
}

struct _NdWindow
{
  AdwApplicationWindow parent_instance;

  NdSharing1 *sharing;
  NdMetaProvider *provider;
  NdNMDeviceRegistry *registry;
  GaClient *avahi;
  GaServiceBrowser *airplay_browser;
  GHashTable *airplay_resolvers;
  NdSinkListModel *displays;

  XdpPortal *portal;
  XdpSession *session;
  gboolean capture_started;
  GCancellable *request;
  GSubprocess *arroz_helper;
  GSubprocess *lan_firewall;
  GSubprocess *airplay_firewall;
  GSubprocess *airplay;
  GSubprocess *cast_tab;
  AirplayTarget *airplay_target;
  AdwAlertDialog *airplay_pin;
  char *airplay_motor;
  char *cast_helper;
  gboolean airplay_streaming;
  NdLanShare *airplay_video;
  gboolean video_playing, video_hls, video_requested_hls;
  guint64 video_bytes;
  gint64 video_delivery;
  guint video_tick;
  gint64 video_deadline;
  NdLanShare *lan_share; /* Student-facing endpoint. */
  NdLanShare *cast_preview; /* Chrome-only loopback endpoint. */
  char *lan_host;
  guint lan_ready_id;
  gint64 lan_deadline;
  NdSink *selected;
  NdSink *stream;
  gulong source_handler, audio_handler;
  guint timeout;
  gboolean test_mode;
  gboolean lan_requested;
  gboolean browser_requested;
  gboolean chrome_cast;
  gboolean retry_browser_requested;
  gboolean compatible_profile;
  gboolean retry_compatible;
  gboolean link_available;
  gboolean closing;
  XdpOutputType capture_output;
  guint32 capture_node;

  GtkStack *stack;
  AdwBreakpoint *compact;
  AdwToastOverlay *toasts;
  GtkListBox *list;
  GtkListBox *airplay_list;
  GtkListBox *manual_list;
  GtkListBoxRow *destination;
  GtkListBoxRow *invite_destination;
  GtkLabel *destination_label;
  GtkLabel *source_summary, *session_audio;
  AdwButtonContent *begin_content;
  GtkToggleButton *window_source;
  GtkWidget *source_workspace;
  GtkButton *begin_button;
  GtkToggleButton *screen_source;
  GtkWidget *empty;
  GtkWidget *network_help;
  GtkWidget *settings_button;
  GtkToggleButton *light_choice, *dark_choice;
  AdwPreferencesDialog *settings;
  GtkSwitch *audio;
  GtkWidget *browser_option;
  GtkSwitch *browser_switch;
  GtkWidget *live_browser_option;
  GtkSwitch *live_browser_switch;
  AdwComboRow *video_quality;
  AdwComboRow *video_frame_rate;
  AdwComboRow *performance;
  GKeyFile *options;
  char *options_path;
  AdwSwitchRow *battery, *remember_audio;
  gboolean on_battery, paused, frozen;
  guint zoom_region;
  GtkMenuButton *region_button, *mini_region;
  GtkWidget *zoom_button, *hold_button, *mini_zoom, *mini_hold;
  NdTray *tray;
  GtkWidget *pause_button, *mini_button, *change_button, *monitor_toggle;
  GtkLabel *resource_label, *quality_label, *codec_label;
  NdUsage usage;
  GtkWindow *mini;
  GtkButton *mini_pause;
  GtkLabel *mini_status;
  char *normal_heading;
  guint effective_profile;
  GCancellable *change_request;
  XdpSession *pending_session;
  gboolean changing;
  ScreenSource *live_source;
  AdwSwitchRow *reconnect;
  guint reconnect_timer;
  guint trim_idle;
  NdSink *reconnect_sink;
  gboolean retried;
  GtkWidget *session_panel;
  GtkStack *session_symbol;
  GtkImage *session_icon;
  GtkLabel *session_heading;
  GtkLabel *session_title;
  GtkLabel *session_description;
  GtkLabel *session_target;
  GtkLabel *session_source;
  GtkLabel *session_protocol;
  GtkButton *session_button;
  GtkWidget *recovery;
  GtkWidget *retry_button;
  GtkWidget *compatible_button;
  GtkWidget *chrome_retry_button;
  GtkWidget *chrome_panel;
  GtkWidget *link_button;
  GtkWidget *metrics;
  GtkDrawingArea *bitrate_history;
  GtkLabel *metric_values[METRIC_COUNT];
  NdVideoStats *video_stats;
  NdVideoSample last_video_sample;
  NdSessionLog *log;
  guint log_timer;
  GtkWidget *freeze_button;
  gint64 airplay_diag_at;
  gint64 airplay_counters[5];
  guint metrics_timeout;
  gint64 metrics_started;
  gint64 metrics_sampled;
  gint64 airplay_sampled;
  guint airplay_fps, airplay_kbps, airplay_width, airplay_height;
  double bitrate_samples[BITRATE_HISTORY_LENGTH];
  guint bitrate_sample_count;
  GtkWidget *lan_links;
  GtkPicture *lan_qr;
  GtkButton *project_button;
  NdProjectionCard *projection, *audience_privacy;
  gboolean projecting_card;
  char *airplay_card_dir;
  char *airplay_card_file;
  GtkLabel *lan_code;
  GtkEntry *lan_web;
  GtkButton *lan_copy_vlc;
  GtkButton *lan_allow;
};

G_DEFINE_TYPE (NdWindow, gnome_nd_window, ADW_TYPE_APPLICATION_WINDOW)

static GtkWidget *make_session_page (NdWindow *self, AdwBreakpoint *compact);
static void end_session (NdWindow *self, const char *reason);
static void session_button_clicked (GtkButton *button, NdWindow *self);
static void hide_projection_card (NdWindow *self);
static void refresh_controls (NdWindow *self);
static void change_window (GtkButton *button, NdWindow *self);
static void cancel_change (NdWindow *self);
static void screen_source_unref (gpointer data);
static void update_stream_state (NdWindow *self);
static void start_browser_share (NdWindow *self);
static void start_airplay (NdWindow *self);
static void start_cast_tab (NdWindow *self);
static gboolean switch_to_tab_mirroring (NdWindow *self);
static GtkWidget *left_label (const char *text, const char *style);
static GtkWidget *action_row (const char *title, const char *subtitle, const char *icon);
static guint local_interface_for (GInetAddress *address);

/* Measurements describe the sender and protocol acknowledgements. A quiet
 * PipeWire source is also normal while a window remains unchanged. */
static gboolean
sample_log (gpointer data)
{
  NdWindow *self = data;
  gint64 now = g_get_monotonic_time ();
  if (self->airplay_video && self->video_hls)
    nd_session_log_write (self->log, "AIRPLAY vídeo directo: fragmentos=%" G_GUINT64_FORMAT " reproducción=%d",
                          nd_lan_share_receiver_progress (self->airplay_video, NULL), self->video_playing);
  else if (self->airplay_video)
    nd_session_log_write (self->log, "AIRPLAY vídeo continuo: bytes=%" G_GUINT64_FORMAT " reproducción=%d",
                          self->video_bytes, self->video_playing);
  if (self->airplay_target && !self->airplay_target->live_video)
    {
      const gint64 *v = self->airplay_counters;
      nd_session_log_write (self->log, "AIRPLAY captura=%" G_GINT64_FORMAT " codificados=%" G_GINT64_FORMAT
                            " enviados=%" G_GINT64_FORMAT " feedback_ok=%" G_GINT64_FORMAT
                            " feedback_error=%" G_GINT64_FORMAT " motor_hace_ms=%" G_GINT64_FORMAT
                            " fps=%d kbps=%d video=%ux%u",
                            v[0], v[1], v[2], v[3], v[4],
                            self->airplay_diag_at ? (now - self->airplay_diag_at) / 1000 : -1,
                            self->airplay_sampled ? (int) self->airplay_fps : -1,
                            self->airplay_sampled ? (int) self->airplay_kbps : -1,
                            self->airplay_width, self->airplay_height);
    }
  else if (self->video_stats)
    {
      NdVideoSample sample = nd_video_stats_sample (self->video_stats);
      g_autofree char *delivery = NULL;
      if (self->stream && ND_IS_CC_SINK (self->stream))
        delivery = nd_cc_sink_describe_delivery (ND_CC_SINK (self->stream));
      nd_session_log_write (self->log, "VIDEO captura=%" G_GUINT64_FORMAT
                            " captura_hace_ms=%" G_GINT64_FORMAT " codificados=%" G_GUINT64_FORMAT
                            " bytes_codificados=%" G_GUINT64_FORMAT " video=%dx%d%s%s",
                            sample.capture_buffers, sample.last_capture ? (now - sample.last_capture) / 1000 : -1,
                            sample.frames, sample.bytes, sample.width, sample.height,
                            delivery ? " " : "", delivery ? delivery : "");
    }
  return G_SOURCE_CONTINUE;
}

static void
mark_freeze (GtkButton *button, NdWindow *self)
{
  gboolean saved = nd_session_log_write (self->log, "MARCA: imagen congelada observada por el usuario");
  if (saved)
    sample_log (self);
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new (saved ?
    "Momento marcado en el registro" : "No se pudo escribir en el registro"));
}

static void
save_options (NdWindow *self)
{
  if (!nd_options_save (self->options, self->options_path))
    adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se han podido guardar las preferencias"));
}

static void
options_changed (GObject *object, GParamSpec *spec, NdWindow *self)
{
  if (self->closing)
    return;
  if (self->performance)
    {
      g_key_file_set_integer (self->options, "video", "profile", adw_combo_row_get_selected (self->performance));
      g_key_file_set_integer (self->options, "video", "quality", adw_combo_row_get_selected (self->video_quality));
      g_key_file_set_integer (self->options, "video", "fps", adw_combo_row_get_selected (self->video_frame_rate));
      g_key_file_set_integer (self->options, "video", "power", adw_switch_row_get_active (self->battery));
      g_key_file_set_integer (self->options, "video", "remember", adw_switch_row_get_active (self->remember_audio));
    }
  if (nd_option (self->options, "remember", 1, 0))
    g_key_file_set_integer (self->options, "video", "audio", gtk_switch_get_active (self->audio));
  else if (object == G_OBJECT (self->audio))
    return;
  else
    g_key_file_remove_key (self->options, "video", "audio", NULL);
  save_options (self);
}

static void
show_diagnostics (NdWindow *self, const NdVideoSample *sample, double captured)
{
  if (!gtk_expander_get_expanded (GTK_EXPANDER (self->monitor_toggle)))
    {
      self->usage.last = 0;
      return;
    }
  nd_usage_read (&self->usage);
  g_autofree char *cpu = self->usage.percent < 0 ? g_strdup ("…") :
    g_strdup_printf ("%.1f %%", self->usage.percent);
  g_autofree char *usage = g_strdup_printf ("Emite · CPU %s · RAM %.1f MiB (RSS) · %s", cpu,
    self->usage.rss, self->on_battery ? "Batería al inicio" : "Sin descarga al inicio");
  gtk_label_set_text (self->resource_label, usage);
  if (self->lan_requested && self->lan_share && nd_lan_share_is_idle (self->lan_share))
    {
      gtk_label_set_text (self->codec_label, "En espera · codificador apagado");
      gtk_label_set_text (self->quality_label, "La emisión se activa al reproducir el enlace.");
      return;
    }
  const char *engine = sample->encoder;
  const char *backend = g_str_has_prefix (engine, "nv") ? "NVIDIA" :
    g_str_has_prefix (engine, "va") ? "VA-API" :
    (g_str_has_prefix (engine, "x264") || g_str_has_prefix (engine, "vp8") ||
     g_str_has_prefix (engine, "openh264")) ? "CPU" : "Vídeo";
  g_autofree char *detail = *engine ? g_strdup_printf (
    "%s · %s%s%s\nCaptura %.1f fps · Codificados %" G_GUINT64_FORMAT
    " · Repetidos %" G_GUINT64_FORMAT " · Omitidos %" G_GUINT64_FORMAT,
    backend, engine, *sample->device ? " · " : "", sample->device, captured,
    sample->frames, sample->repeated, sample->skipped) :
    g_strdup (self->video_stats ? "Sin datos del codificador todavía" : "Motor externo · sin métricas internas");
  gtk_label_set_text (self->codec_label, detail);
  const char *link = sample->quality == 1 ? "Red estable" :
    sample->quality == 2 ? "Red congestionada · prueba el perfil Ahorro" :
    sample->quality == 3 ? "Congestión alta · acerca el equipo al punto de acceso o usa cable" :
    "Red · sin datos suficientes";
  gtk_label_set_text (self->quality_label, link);
}

static gboolean
refresh_metrics (gpointer data)
{
  NdWindow *self = data;
  GdkSurface *surface = gtk_native_get_surface (GTK_NATIVE (self));
  if (!gtk_widget_get_mapped (GTK_WIDGET (self)) ||
      (GDK_IS_TOPLEVEL (surface) && (gdk_toplevel_get_state (GDK_TOPLEVEL (surface)) & GDK_TOPLEVEL_STATE_MINIMIZED)))
    return G_SOURCE_CONTINUE;
  gint64 now = g_get_monotonic_time ();
  if (self->zoom_region && !self->paused && self->projection && self->audience_privacy &&
      (!nd_projection_card_can_zoom (self->projection) || !nd_projection_card_can_zoom (self->audience_privacy)))
    {
      self->zoom_region = 0;
      nd_projection_card_set_zoom (self->projection, FALSE);
      nd_projection_card_set_zoom (self->audience_privacy, FALSE);
      refresh_controls (self);
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("Zoom no disponible para este formato de captura."));
    }
  guint duration = (now - self->metrics_started) / G_TIME_SPAN_SECOND;
  g_autofree char *elapsed = duration >= 3600 ?
    g_strdup_printf ("%u:%02u:%02u", duration / 3600, duration / 60 % 60, duration % 60) :
    g_strdup_printf ("%02u:%02u", duration / 60, duration % 60);
  gtk_label_set_text (self->metric_values[METRIC_DURATION], elapsed);

  double fps = 0, mbps = 0;
  gint width = 0, height = 0;
  gboolean measured = FALSE;
  if (self->video_stats)
    {
      NdVideoSample sample = nd_video_stats_sample (self->video_stats);
      double interval = (double) (now - self->metrics_sampled) / G_TIME_SPAN_SECOND;
      if (interval <= 0)
        return G_SOURCE_CONTINUE;
      show_diagnostics (self, &sample, (sample.capture_buffers - self->last_video_sample.capture_buffers) / interval);
      fps = (sample.frames - self->last_video_sample.frames) / interval;
      mbps = (sample.bytes - self->last_video_sample.bytes) * 8.0 / (1000000 * interval);
      width = sample.width;
      height = sample.height;
      measured = sample.frames > 0;
      self->last_video_sample = sample;
      self->metrics_sampled = now;
    }
  else if (self->airplay_sampled)
    {
      fps = self->airplay_fps;
      mbps = self->airplay_kbps / 1000.0;
      width = self->airplay_width;
      height = self->airplay_height;
      measured = now - self->airplay_sampled < 3 * G_TIME_SPAN_SECOND;
    }

  if (!self->video_stats)
    show_diagnostics (self, &(NdVideoSample) {0}, 0);
  if (self->lan_requested && self->lan_share && nd_lan_share_is_idle (self->lan_share))
    {
      measured = FALSE;
      width = height = 0;
    }
  g_autofree char *rate = measured ? g_strdup_printf ("%.1f", fps) : NULL;
  g_autofree char *bitrate = measured ? g_strdup_printf ("%.2f Mb/s", mbps) : NULL;
  g_autofree char *size = width > 0 && height > 0 ? g_strdup_printf ("%d × %d", width, height) : NULL;
  gtk_label_set_text (self->metric_values[METRIC_FPS], rate ? rate : "—");
  gtk_label_set_text (self->metric_values[METRIC_BITRATE], bitrate ? bitrate : "—");
  gtk_label_set_text (self->metric_values[METRIC_SIZE], size ? size : "—");

  if (measured)
    {
      if (self->bitrate_sample_count == BITRATE_HISTORY_LENGTH)
        {
          memmove (self->bitrate_samples, self->bitrate_samples + 1,
                   (BITRATE_HISTORY_LENGTH - 1) * sizeof self->bitrate_samples[0]);
          self->bitrate_sample_count--;
        }
      self->bitrate_samples[self->bitrate_sample_count++] = mbps;
      gtk_widget_queue_draw (GTK_WIDGET (self->bitrate_history));
    }
  return G_SOURCE_CONTINUE;
}

static void
sync_metrics_timer (GtkWidget *widget, NdWindow *self)
{
  if (self->closing || !gtk_widget_get_mapped (widget) || !nd_sharing1_get_active (self->sharing))
    {
      g_clear_handle_id (&self->metrics_timeout, g_source_remove);
      return;
    }
  if (!self->metrics_timeout && self->metrics_started)
    {
      self->last_video_sample = nd_video_stats_sample (self->video_stats);
      self->metrics_sampled = g_get_monotonic_time ();
      self->metrics_timeout = g_timeout_add_seconds (1, refresh_metrics, self);
    }
}

static void
start_metrics (NdWindow *self)
{
  if (self->metrics_started)
    return;
  self->usage = (NdUsage) {0};
  gtk_label_set_text (self->resource_label, "Midiendo consumo…");
  gtk_label_set_text (self->codec_label, "");
  gtk_label_set_text (self->quality_label, "");
  self->metrics_started = self->metrics_sampled = g_get_monotonic_time ();
  self->last_video_sample = nd_video_stats_sample (self->video_stats);
  self->bitrate_sample_count = 0;
  gtk_widget_queue_draw (GTK_WIDGET (self->bitrate_history));
  for (guint i = 0; i < METRIC_COUNT; i++)
    gtk_label_set_text (self->metric_values[i], i == METRIC_DURATION ? "00:00" : "—");
  sync_metrics_timer (GTK_WIDGET (self->metrics), self);
}

static gboolean
is_arroz_receiver (NdSink *sink)
{
  if (!ND_IS_WFD_P2P_SINK (sink))
    return FALSE;

  NdWFDP2PSink *p2p = ND_WFD_P2P_SINK (sink);
  NMWifiP2PPeer *peer = nd_wfd_p2p_sink_get_peer (p2p);
  const char *address = nm_wifi_p2p_peer_get_hw_address (peer);
  /* No local device allowlist is shipped in the public build. */
  const char *configured_peer = "";
  return *configured_peer && address && g_ascii_strcasecmp (address, configured_peer) == 0 &&
         g_strcmp0 (nm_wifi_p2p_peer_get_name (peer), "el receptor configurado") == 0 &&
         g_strcmp0 (nm_device_get_iface (nd_wfd_p2p_sink_get_device (p2p)), "p2p-dev-wlan0") == 0;
}

static void
open_chrome (GtkButton *button, NdWindow *self)
{
  if (!self->chrome_cast || !self->cast_preview)
    return;

  g_autofree char *chrome = g_find_program_in_path ("google-chrome-stable");
  g_auto(GStrv) env = g_environ_unsetenv (g_get_environ (), "LD_LIBRARY_PATH");
  const char *args[] = { chrome, "--new-window", nd_lan_share_get_url (self->cast_preview), NULL };
  if (!chrome || !g_spawn_async (NULL, (char **) args, env, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL))
    adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo abrir Google Chrome"));
}

static gboolean
session_live (NdWindow *self)
{
  return !self->closing && self->sharing && nd_sharing1_get_active (self->sharing);
}

static gboolean
privacy_supported (NdWindow *self)
{
  return session_live (self) && self->projection && self->audience_privacy &&
         (!self->airplay_target || self->airplay_video);
}

static const char *region_icons[] = { "▦", "↖", "↑", "↗", "←", "⊙", "→", "↙", "↓", "↘" };
static const char *region_names[] = {
  "Zona de zoom", "Arriba a la izquierda", "Arriba", "Arriba a la derecha",
  "Izquierda", "Centro", "Derecha", "Abajo a la izquierda", "Abajo", "Abajo a la derecha"
};

static void
update_view_buttons (NdWindow *self, GtkWidget *zoom, GtkMenuButton *menu, GtkWidget *hold, gboolean supported)
{
  gtk_widget_set_visible (zoom, supported);
  gtk_widget_set_visible (GTK_WIDGET (menu), supported);
  gtk_widget_set_sensitive (GTK_WIDGET (menu), !self->paused && !self->changing && !self->projecting_card);
  gtk_menu_button_set_label (menu, region_icons[self->zoom_region]);
  g_autofree char *tip = g_strdup_printf ("Zona de zoom · %s · Ctrl+Mayús+flechas",
                                         self->zoom_region ? region_names[self->zoom_region] : "Elegir zona");
  gtk_widget_set_tooltip_text (GTK_WIDGET (menu), tip);
  gtk_accessible_update_property (GTK_ACCESSIBLE (menu), GTK_ACCESSIBLE_PROPERTY_LABEL, tip, -1);
  GtkGrid *grid = g_object_get_data (G_OBJECT (menu), "emite-grid");
  for (guint i = 0; i < 9; i++)
    {
      GtkWidget *cell = gtk_grid_get_child_at (grid, i % 3, i / 3);
      if (self->zoom_region == i + 1)
        gtk_widget_add_css_class (cell, "suggested-action");
      else
        gtk_widget_remove_css_class (cell, "suggested-action");
    }
  gtk_widget_set_visible (hold, supported);
  gtk_widget_set_sensitive (zoom, !self->paused && !self->changing && !self->projecting_card);
  gtk_widget_set_sensitive (hold, (!self->paused || self->frozen) && !self->changing && !self->projecting_card);
  gtk_button_set_label (GTK_BUTTON (zoom), self->zoom_region ? "Volver a 1×" : "Zoom 2×");
  gtk_button_set_label (GTK_BUTTON (hold), self->frozen ? "Reanudar" : "Congelar");
  gtk_widget_set_tooltip_text (zoom, "Ampliar el centro o volver al tamaño normal · Clic central o Ctrl+Mayús+Z");
  gtk_widget_set_tooltip_text (hold, self->frozen ? "Volver al directo · Ctrl+Mayús+F" :
                               "Dejar la última imagen fija y silenciar el audio · Ctrl+Mayús+F");
}

static void
refresh_controls (NdWindow *self)
{
  gboolean active = session_live (self);
  gboolean supported = privacy_supported (self);
  const char *text = self->frozen ? "Ocultar" : self->paused ? "Reanudar" : "Privacidad";
  if (self->paused)
    gtk_widget_add_css_class (self->session_panel, "protected");
  else
    gtk_widget_remove_css_class (self->session_panel, "protected");
  gboolean audio = gtk_switch_get_active (self->audio);
  gtk_label_set_text (self->session_audio, !active ? "—" : !audio ? "Desactivado" :
                      self->paused ? "Silenciado" : "Solicitado");
  if (self->paused)
    gtk_widget_add_css_class (self->pause_button, "suggested-action");
  else
    gtk_widget_remove_css_class (self->pause_button, "suggested-action");
  update_view_buttons (self, self->zoom_button, self->region_button, self->hold_button, supported);
  gtk_widget_set_visible (self->pause_button, supported);
  gtk_widget_set_visible (self->mini_button, active);
  gtk_widget_set_sensitive (self->pause_button, !self->changing);
  gtk_button_set_label (GTK_BUTTON (self->pause_button), text);
  gtk_widget_set_tooltip_text (self->pause_button, self->paused && !self->frozen ?
                               "Volver a mostrar la fuente · Ctrl+Mayús+P" :
                               "Ocultar imagen y silenciar audio · Ctrl+Mayús+P");
  gtk_widget_set_sensitive (GTK_WIDGET (self->project_button), !self->paused);
  gtk_widget_set_sensitive (self->live_browser_option, !self->changing);
  gtk_widget_set_visible (self->change_button, supported && self->live_source && self->stream && !self->lan_share &&
                          !self->browser_requested && !self->chrome_cast && self->session &&
                          self->capture_output == XDP_OUTPUT_WINDOW);
  gtk_widget_set_sensitive (self->change_button, !self->changing && !self->frozen);
  gtk_widget_set_sensitive (self->mini_button, !self->changing);
  g_autofree char *zoom_title = self->zoom_region ?
    g_strdup_printf ("Zoom 2× · %s", region_names[self->zoom_region]) : NULL;
  if (active)
    gtk_label_set_text (self->session_heading, self->frozen ? "Imagen congelada" :
                        self->paused ? "Privacidad activada" :
                        self->zoom_region && !self->projecting_card ? zoom_title : self->normal_heading);
  if (self->mini)
    {
      update_view_buttons (self, self->mini_zoom, self->mini_region, self->mini_hold, supported);
      gtk_widget_set_visible (GTK_WIDGET (self->mini_pause), supported);
      gtk_widget_set_sensitive (GTK_WIDGET (self->mini_pause), !self->changing);
      gtk_button_set_label (self->mini_pause, text);
      gtk_label_set_text (self->mini_status, self->frozen ? "Imagen fija" : self->paused ? "En pausa" : "Emitiendo");
    }
  if (self->tray)
    nd_tray_update (self->tray, active, supported, self->paused && !self->frozen);
}

static void
privacy_clicked (GtkButton *button, NdWindow *self)
{
  if (!privacy_supported (self) || self->changing)
    return;
  if (self->paused && !self->frozen)
    {
      nd_projection_card_resume (self->projection);
      nd_projection_card_resume (self->audience_privacy);
      self->paused = FALSE;
    }
  else
    {
      if (!nd_projection_card_pause_pair (self->projection, self->audience_privacy))
        {
          session_button_clicked (NULL, self);
          adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo ocultar la imagen. Emisión detenida."));
          return;
        }
      self->paused = TRUE;
      self->frozen = FALSE;
      if (self->test_mode)
        g_print ("Privacy activated\n");
      hide_projection_card (self);
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new (
        "Puede quedar vídeo. Revisa la pantalla."));
    }
  nd_session_log_write (self->log, "PRIVACIDAD %s", self->paused ? "pausa" : "reanudada");
  refresh_controls (self);
}

static void
set_zoom_region (NdWindow *self, guint region)
{
  if (!privacy_supported (self) || self->paused || self->changing || self->projecting_card)
    return;
  if (region && (!nd_projection_card_can_zoom (self->projection) ||
                 !nd_projection_card_can_zoom (self->audience_privacy)))
    {
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("El formato de captura no admite zoom."));
      return;
    }
  if (self->zoom_region == region)
    return;
  self->zoom_region = region;
  nd_projection_card_set_region (self->projection, region);
  nd_projection_card_set_region (self->audience_privacy, region);
  refresh_controls (self);
}

static void
zoom_clicked (GtkButton *button, NdWindow *self)
{
  set_zoom_region (self, self->zoom_region ? 0 : 5);
}

static void
move_zoom (NdWindow *self, int dx, int dy)
{
  int index = self->zoom_region ? self->zoom_region - 1 : 4;
  int x = CLAMP (index % 3 + dx, 0, 2);
  int y = CLAMP (index / 3 + dy, 0, 2);
  set_zoom_region (self, 1 + x + 3 * y);
}

static void
region_clicked (GtkButton *button, NdWindow *self)
{
  GtkWidget *popover = gtk_widget_get_ancestor (GTK_WIDGET (button), GTK_TYPE_POPOVER);
  guint region = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (button), "emite-region"));
  gtk_popover_popdown (GTK_POPOVER (popover));
  set_zoom_region (self, region);
}

static GtkMenuButton *
region_menu (NdWindow *self)
{
  GtkMenuButton *menu = GTK_MENU_BUTTON (gtk_menu_button_new ());
  GtkWidget *popover = gtk_popover_new ();
  GtkWidget *grid = gtk_grid_new ();
  gtk_grid_set_row_spacing (GTK_GRID (grid), 5);
  gtk_grid_set_column_spacing (GTK_GRID (grid), 5);
  gtk_grid_set_column_homogeneous (GTK_GRID (grid), TRUE);
  for (guint i = 0; i < 9; i++)
    {
      GtkWidget *cell = gtk_button_new_with_label (region_icons[i + 1]);
      gtk_widget_set_size_request (cell, 62, 44);
      gtk_widget_set_tooltip_text (cell, region_names[i + 1]);
      gtk_accessible_update_property (GTK_ACCESSIBLE (cell), GTK_ACCESSIBLE_PROPERTY_LABEL, region_names[i + 1], -1);
      g_object_set_data (G_OBJECT (cell), "emite-region", GUINT_TO_POINTER (i + 1));
      g_signal_connect_object (cell, "clicked", G_CALLBACK (region_clicked), self, 0);
      gtk_grid_attach (GTK_GRID (grid), cell, i % 3, i / 3, 1, 1);
    }
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 9);
  GtkWidget *heading = gtk_label_new ("Zona de zoom 2×");
  gtk_widget_add_css_class (heading, "heading");
  gtk_box_append (GTK_BOX (box), heading);
  gtk_box_append (GTK_BOX (box), grid);
  GtkWidget *tip = gtk_label_new ("Mover · Ctrl+Mayús+flechas");
  gtk_widget_add_css_class (tip, "dim-label");
  gtk_widget_add_css_class (tip, "caption");
  gtk_box_append (GTK_BOX (box), tip);
  g_object_set_data (G_OBJECT (menu), "emite-grid", grid);
  gtk_popover_set_child (GTK_POPOVER (popover), box);
  gtk_menu_button_set_popover (menu, popover);
  return menu;
}

static void
middle_pressed (GtkGestureClick *click, int count, double x, double y, NdWindow *self)
{
  if (!privacy_supported (self))
    return;
  gtk_gesture_set_state (GTK_GESTURE (click), GTK_EVENT_SEQUENCE_CLAIMED);
  zoom_clicked (NULL, self);
}

static void
hold_clicked (GtkButton *button, NdWindow *self)
{
  if (!privacy_supported (self) || self->changing || self->projecting_card)
    return;
  if (self->frozen)
    {
      self->frozen = FALSE;
      privacy_clicked (NULL, self);
      return;
    }
  if (self->paused)
    return;
  /* Seal both paths, even when no student has joined. A new capture must
   * never become the frozen frame just because a viewer connected late. */
  gboolean screen = nd_projection_card_freeze (self->projection);
  gboolean audience = nd_projection_card_freeze (self->audience_privacy);
  gboolean safe = screen && audience;
  if (!screen && !audience)
    safe = nd_projection_card_pause_pair (self->projection, self->audience_privacy);
  else if (!safe)
    safe = nd_projection_card_pause (screen ? self->audience_privacy : self->projection);
  if (!safe)
    {
      session_button_clicked (NULL, self);
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo fijar la imagen. Emisión detenida."));
      return;
    }
  self->paused = TRUE;
  self->frozen = screen || audience;
  nd_session_log_write (self->log, "IMAGEN %s", self->frozen ? "fija" : "protegida sin fotograma");
  refresh_controls (self);
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new (self->frozen ?
    "Puede quedar vídeo. Revisa la pantalla." :
    "Sin imagen. Privacidad activada."));
}

static GtkWidget *
view_buttons (NdWindow *self, gboolean mini)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *zoom = gtk_button_new ();
  GtkMenuButton *menu = region_menu (self);
  GtkWidget *hold = gtk_button_new ();
  if (mini)
    {
      self->mini_zoom = zoom;
      self->mini_region = menu;
      self->mini_hold = hold;
    }
  else
    {
      self->zoom_button = zoom;
      self->region_button = menu;
      self->hold_button = hold;
    }
  g_signal_connect_object (zoom, "clicked", G_CALLBACK (zoom_clicked), self, 0);
  g_signal_connect_object (hold, "clicked", G_CALLBACK (hold_clicked), self, 0);
  gtk_box_append (GTK_BOX (box), zoom);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (menu));
  gtk_box_append (GTK_BOX (box), hold);
  return box;
}

static void
restore_main (NdWindow *self)
{
  if (self->mini)
    gtk_window_destroy (g_steal_pointer (&self->mini));
  if (!self->closing)
    gtk_window_present (GTK_WINDOW (self));
}

static gboolean
mini_closed (GtkWindow *window, NdWindow *self)
{
  restore_main (self);
  return TRUE;
}

static void style_surface (GtkWidget *widget, AdwStyleManager *manager);
static void mini_clicked (GtkButton *button, NdWindow *self);

static gboolean
classroom_key (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType state, NdWindow *self)
{
  if (!session_live (self) || (state & gtk_accelerator_get_default_mod_mask ()) != (GDK_CONTROL_MASK | GDK_SHIFT_MASK))
    return FALSE;
  switch (gdk_keyval_to_lower (key))
    {
    case GDK_KEY_z: zoom_clicked (NULL, self); break;
    case GDK_KEY_Left: move_zoom (self, -1, 0); break;
    case GDK_KEY_Right: move_zoom (self, 1, 0); break;
    case GDK_KEY_Up: move_zoom (self, 0, -1); break;
    case GDK_KEY_Down: move_zoom (self, 0, 1); break;
    case GDK_KEY_Home: set_zoom_region (self, 5); break;
    case GDK_KEY_f: hold_clicked (NULL, self); break;
    case GDK_KEY_p:
      if (!privacy_supported (self))
        return FALSE;
      privacy_clicked (NULL, self);
      break;
    case GDK_KEY_s: session_button_clicked (NULL, self); break;
    case GDK_KEY_m: mini_clicked (NULL, self); break;
    default: return FALSE;
    }
  return TRUE;
}

static void
install_classroom_keys (GtkWidget *widget, NdWindow *self)
{
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_MIDDLE);
  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (click), GTK_PHASE_CAPTURE);
  g_signal_connect_object (click, "pressed", G_CALLBACK (middle_pressed), self, 0);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (click));
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (classroom_key), self, 0);
  gtk_widget_add_controller (widget, keys);
}

static void
mini_clicked (GtkButton *button, NdWindow *self)
{
  if (!session_live (self) || self->changing)
    return;
  if (self->mini)
    {
      restore_main (self);
      return;
    }
  self->mini = GTK_WINDOW (gtk_window_new ());
  gtk_window_set_title (self->mini, "Emite · Mini");
  gtk_window_set_resizable (self->mini, FALSE);
  g_signal_connect_object (self->mini, "close-request", G_CALLBACK (mini_closed), self, 0);
  install_classroom_keys (GTK_WIDGET (self->mini), self);
  gtk_widget_add_css_class (GTK_WIDGET (self->mini), "emite-window");
  style_surface (GTK_WIDGET (self->mini), adw_style_manager_get_for_display (gtk_widget_get_display (GTK_WIDGET (self))));
  GtkWidget *bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_add_css_class (bar, "emite-footer-content");
  self->mini_status = GTK_LABEL (left_label ("", "emite-target"));
  gtk_box_append (GTK_BOX (bar), GTK_WIDGET (self->mini_status));
  gtk_box_append (GTK_BOX (bar), view_buttons (self, TRUE));
  self->mini_pause = GTK_BUTTON (gtk_button_new ());
  g_signal_connect_object (self->mini_pause, "clicked", G_CALLBACK (privacy_clicked), self, 0);
  gtk_box_append (GTK_BOX (bar), GTK_WIDGET (self->mini_pause));
  GtkWidget *stop = gtk_button_new_with_label ("Detener");
  gtk_widget_add_css_class (stop, "destructive-action");
  g_signal_connect_object (stop, "clicked", G_CALLBACK (session_button_clicked), self, 0);
  gtk_box_append (GTK_BOX (bar), stop);
  GtkWidget *open = gtk_button_new_from_icon_name ("view-restore-symbolic");
  gtk_widget_set_tooltip_text (open, "Volver a Emite · Ctrl+Mayús+M");
  g_signal_connect_object (open, "clicked", G_CALLBACK (mini_clicked), self, 0);
  gtk_box_append (GTK_BOX (bar), open);
  gtk_window_set_child (self->mini, bar);
  refresh_controls (self);
  gtk_window_present (self->mini);
  gtk_widget_set_visible (GTK_WIDGET (self), FALSE);
}

static void
tray_action (const char *action, gpointer data)
{
  NdWindow *self = data;
  if (!session_live (self))
    return;
  if (g_str_equal (action, "open"))
    restore_main (self);
  else if (g_str_equal (action, "mini") && !self->mini)
    mini_clicked (NULL, self);
  else if (g_str_equal (action, "pause") && (!self->paused || self->frozen))
    privacy_clicked (NULL, self);
  else if (g_str_equal (action, "stop"))
    session_button_clicked (NULL, self);
}

static void
show_status (NdWindow *self, SessionView view, const char *icon,
             const char *title, const char *description)
{
  gboolean active = view == SESSION_STREAMING || view == SESSION_INVITING;
  if (self->log)
    nd_session_log_write (self->log, "ESTADO %s", title);
  gtk_widget_set_visible (self->freeze_button, active && self->log);
  nd_sharing1_set_active (self->sharing, active);
  const char *classes[] = {
    [SESSION_CONNECTING] = "connecting",
    [SESSION_STREAMING] = "live",
    [SESSION_INVITING] = "live",
    [SESSION_ERROR] = "failed",
  };
  gtk_widget_remove_css_class (self->session_panel, "connecting");
  gtk_widget_remove_css_class (self->session_panel, "live");
  gtk_widget_remove_css_class (self->session_panel, "failed");
  gtk_widget_add_css_class (self->session_panel, classes[view]);
  gtk_stack_set_visible_child_name (self->session_symbol, view == SESSION_CONNECTING ? "progress" : "icon");
  gtk_image_set_from_icon_name (self->session_icon, icon);
  const char *heading = "Preparando la emisión";
  if (self->chrome_cast && view == SESSION_INVITING)
    heading = "Vista previa disponible";
  else if (active)
    heading = "Emisión en curso";
  else if (view == SESSION_ERROR)
    heading = self->metrics_started ? "Emisión interrumpida" : "No se pudo compartir";
  g_free (self->normal_heading);
  self->normal_heading = g_strdup (heading);
  gtk_label_set_text (self->session_heading, heading);
  gtk_label_set_text (self->session_title, title);
  gtk_widget_set_visible (GTK_WIDGET (self->session_title), view != SESSION_STREAMING);
  gtk_label_set_text (self->session_description, description ? description : "");
  gtk_widget_set_visible (GTK_WIDGET (self->session_description), description && *description &&
                          g_strcmp0 (description, gtk_label_get_text (self->session_target)) != 0);
  gtk_widget_set_tooltip_text (GTK_WIDGET (self->session_button), active ? "Detener emisión · Ctrl+Mayús+S" : NULL);
  gtk_button_set_label (self->session_button, active ? "Detener" :
                       view == SESSION_ERROR ? "Volver al inicio" : "Cancelar");
  if (active)
    gtk_widget_add_css_class (GTK_WIDGET (self->session_button), "destructive-action");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self->session_button), "destructive-action");
  gtk_widget_set_visible (self->live_browser_option, active && (self->chrome_cast || !self->lan_requested));
  gtk_switch_set_active (self->live_browser_switch, self->browser_requested);
  gtk_widget_set_visible (self->lan_links, self->lan_share && !self->lan_ready_id && active);
  gtk_widget_set_visible (self->chrome_panel, self->chrome_cast && view == SESSION_INVITING);
  gtk_widget_set_visible (self->metrics, active);
  gtk_widget_set_visible (self->recovery, view == SESSION_ERROR);
  gtk_widget_set_visible (self->retry_button, self->destination != NULL);
  gtk_widget_set_visible (self->compatible_button, FALSE);
  gtk_widget_set_visible (self->chrome_retry_button, FALSE);
  gtk_widget_set_visible (self->link_button,
    self->link_available && g_strcmp0 (gtk_label_get_text (self->session_protocol), "Enlace local") != 0);
  if (active)
    start_metrics (self);
  gtk_widget_set_visible (self->settings_button, FALSE);
  gtk_stack_set_visible_child_name (self->stack, "session");
  refresh_controls (self);
}

static void
show_error (NdWindow *self, const char *title, const char *description)
{
  self->retry_compatible = self->compatible_profile;
  self->link_available = self->stream || self->airplay_target || self->arroz_helper;
  nd_session_log_write (self->log, "ERROR %s", title);
  end_session (self, "error");
  show_status (self, SESSION_ERROR, "dialog-warning-symbolic", title, description);
}

static void
clear_timeout (NdWindow *self)
{
  g_clear_handle_id (&self->timeout, g_source_remove);
}

static void
hide_projection_card (NdWindow *self)
{
  if (!self->projecting_card)
    return;
  nd_projection_card_hide (self->projection);
  if (self->cast_preview)
    nd_lan_share_set_projection (self->cast_preview, NULL);
  if (self->airplay_card_file)
    g_unlink (self->airplay_card_file);
  self->projecting_card = FALSE;
  if (!self->closing)
    gtk_button_set_label (self->project_button, "Mostrar QR en la pantalla");
}

static void
project_invitation (GtkButton *button, NdWindow *self)
{
  if (self->projecting_card)
    {
      hide_projection_card (self);
      refresh_controls (self);
      return;
    }
  if (self->paused || !self->projection || !self->lan_share)
    return;
  const char *link = gtk_editable_get_text (GTK_EDITABLE (self->lan_web));
  /* Drop the PIN path: users typing this address are prompted for the large code. */
  g_autoptr(GUri) uri = g_uri_parse (link, G_URI_FLAGS_NONE, NULL);
  if (!uri || !g_uri_get_host (uri))
    return;
  g_autofree char *entry = g_strdup_printf ("%s:%d", g_uri_get_host (uri), g_uri_get_port (uri));
  g_autoptr(GBytes) png = NULL;
  gboolean rendered = nd_projection_card_show (self->projection, nd_lan_share_get_url (self->lan_share),
    entry, nd_lan_share_get_code (self->lan_share), (self->airplay_target && !self->airplay_video) || self->cast_preview ? &png : NULL);
  if (!rendered || (self->airplay_target && !self->airplay_video &&
      (!self->airplay_card_file || !g_file_set_contents_full (self->airplay_card_file,
        g_bytes_get_data (png, NULL), g_bytes_get_size (png), G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL))))
    {
      nd_projection_card_hide (self->projection);
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo mostrar el QR en la pantalla"));
      return;
    }
  if (self->cast_preview)
    nd_lan_share_set_projection (self->cast_preview, png);
  self->projecting_card = TRUE;
  gtk_button_set_label (button, "Volver al contenido");
  refresh_controls (self);
}

static void
stop_lan_share (NdWindow *self)
{
  hide_projection_card (self);
  if (!self->cast_preview)
    g_clear_handle_id (&self->lan_ready_id, g_source_remove);
  if (!self->closing)
    {
      gtk_widget_set_visible (self->lan_links, FALSE);
      gtk_picture_set_paintable (self->lan_qr, NULL);
      gtk_label_set_text (self->lan_code, "");
      gtk_editable_set_text (GTK_EDITABLE (self->lan_web), "");
    }
  g_clear_object (&self->lan_share);
  g_clear_pointer (&self->lan_host, g_free);
  if (self->lan_firewall)
    g_output_stream_close (g_subprocess_get_stdin_pipe (self->lan_firewall), NULL, NULL);
  g_clear_object (&self->lan_firewall);
}

static void
stop_sink (NdWindow *self)
{
  if (self->stream)
    {
      g_signal_handlers_disconnect_by_data (self->stream, self);
      nd_sink_stop_stream (self->stream);
      g_signal_handler_disconnect (self->stream, self->source_handler);
      self->source_handler = 0;
      g_clear_signal_handler (&self->audio_handler, self->stream);
      g_clear_pointer (&self->live_source, screen_source_unref);
      g_clear_object (&self->stream);
    }
}

/* Return free pages after allocation bursts, never on the capture path. */
static gboolean
release_idle_pages (gpointer data)
{
  NdWindow *self = data;
  self->trim_idle = 0;
#ifdef __GLIBC__
  if (!self->closing && !self->log && !self->session && !self->stream)
    malloc_trim (0);
#endif
  return G_SOURCE_REMOVE;
}

static void
cancel_reconnect (NdWindow *self)
{
  g_clear_handle_id (&self->reconnect_timer, g_source_remove);
  g_clear_object (&self->reconnect_sink);
}

static void
end_session (NdWindow *self, const char *reason)
{
  cancel_reconnect (self);
  cancel_change (self);
  if (self->mini)
    restore_main (self);
  self->paused = self->frozen = FALSE;
  self->zoom_region = 0;
  if (self->tray)
    nd_tray_update (self->tray, FALSE, FALSE, FALSE);
  g_clear_handle_id (&self->trim_idle, g_source_remove);
  if (!self->closing)
    self->trim_idle = g_idle_add (release_idle_pages, self);
  g_clear_handle_id (&self->log_timer, g_source_remove);
  if (self->log)
    {
      sample_log (self);
      nd_session_log_write (self->log, "FIN %s", reason);
      g_clear_pointer (&self->log, nd_session_log_free);
    }
  nd_sharing1_set_active (self->sharing, FALSE);
  clear_timeout (self);
  g_clear_handle_id (&self->metrics_timeout, g_source_remove);
  g_clear_pointer (&self->video_stats, nd_video_stats_unref);
  self->airplay_sampled = 0;
  if (self->cast_tab)
    g_output_stream_close (g_subprocess_get_stdin_pipe (self->cast_tab), NULL, NULL);
  g_clear_object (&self->cast_tab);
  g_clear_handle_id (&self->lan_ready_id, g_source_remove);
  stop_lan_share (self);
  g_clear_object (&self->cast_preview);
  g_clear_handle_id (&self->video_tick, g_source_remove);
  g_clear_object (&self->airplay_video);
  self->video_playing = self->video_hls = self->video_requested_hls = FALSE;
  self->video_bytes = self->video_delivery = 0;
  self->lan_requested = FALSE;
  self->browser_requested = FALSE;
  self->chrome_cast = FALSE;
  if (!self->closing)
    gtk_switch_set_active (self->browser_switch, FALSE);
  self->compatible_profile = FALSE;

  if (self->request)
    g_cancellable_cancel (self->request);
  g_clear_object (&self->request);

  g_clear_pointer (&self->airplay_target, airplay_target_free);
  if (self->airplay_pin)
    {
      AdwAlertDialog *dialog = g_steal_pointer (&self->airplay_pin);
      adw_dialog_force_close (ADW_DIALOG (dialog));
    }
  if (self->airplay)
    {
      g_subprocess_send_signal (self->airplay, SIGINT);
      g_output_stream_close (g_subprocess_get_stdin_pipe (self->airplay), NULL, NULL);
    }
  g_clear_object (&self->airplay);
  self->airplay_streaming = FALSE;
  if (self->airplay_firewall)
    g_output_stream_close (g_subprocess_get_stdin_pipe (self->airplay_firewall), NULL, NULL);
  g_clear_object (&self->airplay_firewall);

  if (self->arroz_helper)
    g_output_stream_close (g_subprocess_get_stdin_pipe (self->arroz_helper), NULL, NULL);
  g_clear_object (&self->arroz_helper);

  stop_sink (self);
  g_clear_pointer (&self->projection, nd_projection_card_unref);
  g_clear_pointer (&self->audience_privacy, nd_projection_card_unref);
  if (self->airplay_card_dir)
    g_rmdir (self->airplay_card_dir);
  g_clear_pointer (&self->airplay_card_file, g_free);
  g_clear_pointer (&self->airplay_card_dir, g_free);

  if (self->session)
    {
      g_signal_handlers_disconnect_by_data (self->session, self);
      xdp_session_close (self->session);
      g_clear_object (&self->session);
    }

  g_clear_object (&self->selected);
  g_object_set (self->provider, "discover", !self->closing, NULL);
}

static void
session_button_clicked (GtkButton *button, NdWindow *self)
{
  end_session (self, "sesión detenida");
  gtk_widget_set_visible (self->settings_button, TRUE);
  gtk_stack_set_visible_child_name (self->stack, "discovery");
}

static gboolean
connection_timed_out (gpointer data)
{
  NdWindow *self = data;
  self->timeout = 0;
  if (self->airplay_target)
    show_error (self, "AirPlay no empezó a enviar vídeo",
                "Comprueba que el receptor permite duplicar la pantalla y vuelve a intentarlo.");
  else if (self->stream && is_arroz_receiver (self->stream) &&
      !g_file_test (MIRACAST_PEER_HELPER, G_FILE_TEST_IS_EXECUTABLE))
    show_error (self, "Falta el asistente de Miracast",
                "Instala el paquete emite-network-helper una vez para conectar con el receptor configurado desde Emite.");
  else if (self->stream && ND_IS_WFD_P2P_SINK (self->stream) &&
      !nd_wfd_p2p_sink_link_established (ND_WFD_P2P_SINK (self->stream)))
    show_error (self, "No se pudo establecer Wi-Fi Direct",
                "Abre «Compartir pantalla» en la pizarra y acepta la solicitud de Miracast si aparece.");
  else if (self->stream && ND_IS_CC_SINK (self->stream))
    show_error (self, "El televisor no abrió el vídeo",
                "Comprueba que pueda acceder al portátil desde la misma red y vuelve a intentarlo.");
  else
    show_error (self, "La pizarra no respondió",
                "Comprueba que la pizarra permite compartir pantalla y acepta la conexión si te la solicita.");
  return G_SOURCE_REMOVE;
}

/* GStreamer may notify RTSP state from its worker thread. */
typedef struct
{
  GWeakRef window;
  NdSink *sink;
} StateUpdate;

static void
state_update_free (gpointer data)
{
  StateUpdate *update = data;
  g_weak_ref_clear (&update->window);
  g_object_unref (update->sink);
  g_free (update);
}

static gboolean
apply_state_update (gpointer data)
{
  StateUpdate *update = data;
  g_autoptr(NdWindow) self = g_weak_ref_get (&update->window);

  if (self && self->stream == update->sink)
    update_stream_state (self);

  return G_SOURCE_REMOVE;
}

static void
stream_state_changed (NdSink *sink, GParamSpec *spec, NdWindow *self)
{
  StateUpdate *update = g_new0 (StateUpdate, 1);
  update->sink = g_object_ref (sink);
  g_weak_ref_init (&update->window, self);
  g_idle_add_full (G_PRIORITY_DEFAULT, apply_state_update, update, state_update_free);
}

static void
show_cast_error (NdWindow *self, NdCCSinkError reason)
{
  nd_session_log_write (self->log, "CAST fallo=%u", (guint) reason);
  if (reason == ND_CC_SINK_ERROR_APP_UNAVAILABLE && switch_to_tab_mirroring (self))
    return;

  const char *title;
  const char *hint;
  switch (reason)
    {
    case ND_CC_SINK_ERROR_CONNECTION:
      title = "El televisor no responde por Google Cast";
      hint = "Comprueba que Google Cast esté activo en el televisor y que ambos equipos estén en la misma red.";
      break;
    case ND_CC_SINK_ERROR_NEGOTIATION:
      title = "El receptor no inició Google Cast";
      hint = "Acepta el aviso del televisor si aparece o vuelve a abrir su receptor Google Cast.";
      break;
    case ND_CC_SINK_ERROR_APP_UNAVAILABLE:
      title = "La pizarra no ofrece el reproductor de Google Cast";
      hint = "Prueba a duplicar en Chrome la pestaña que muestra tu ventana o pantalla.";
      break;
    case ND_CC_SINK_ERROR_MEDIA_TIMEOUT:
      title = "El televisor no solicitó el vídeo";
      hint = "Comprueba que el televisor pueda acceder al portátil. Una red de invitados puede bloquear esa conexión.";
      break;
    case ND_CC_SINK_ERROR_RECEIVER_MEDIA:
      title = "El televisor no pudo reproducir el vídeo";
      hint = self->compatible_profile ?
        "Puedes volver a intentarlo o abrir la emisión por enlace en un navegador de la misma red." :
        "Prueba WebM a 720p y 30 fps. También puedes enviar la emisión por enlace.";
      break;
    case ND_CC_SINK_ERROR_LOCAL_MEDIA:
      title = "No se pudo preparar el vídeo para Google Cast";
      hint = "Comprueba los complementos de GStreamer o prueba con otro formato de vídeo.";
      break;
    default:
      title = "Falló la conexión por Google Cast";
      hint = "Comprueba que el portátil y el televisor estén en la misma red y vuelve a intentarlo.";
      break;
    }
  gboolean try_webm = !self->compatible_profile && self->destination &&
    (reason == ND_CC_SINK_ERROR_RECEIVER_MEDIA || reason == ND_CC_SINK_ERROR_LOCAL_MEDIA);
  g_autofree char *chrome = g_find_program_in_path ("google-chrome-stable");
  gboolean try_chrome = chrome && self->destination && reason == ND_CC_SINK_ERROR_APP_UNAVAILABLE;
  self->retry_browser_requested = self->browser_requested;
  show_error (self, title, hint);
  gtk_widget_set_visible (self->compatible_button, try_webm);
  gtk_widget_set_visible (self->chrome_retry_button, try_chrome);
  if (try_chrome)
    gtk_widget_set_visible (self->retry_button, FALSE);
}

static void begin_capture (NdWindow *self, gboolean compatible, gboolean chrome_cast);

static gboolean
retry_interrupted (gpointer data)
{
  NdWindow *self = data;
  self->reconnect_timer = 0;
  g_autoptr(NdSink) previous = g_steal_pointer (&self->reconnect_sink);
  if (self->closing || !self->destination || !previous)
    return G_SOURCE_REMOVE;
  GObject *row = G_OBJECT (self->destination);
  NdMetaSink *display = g_object_get_data (row, "emite-display");
  NdSink *current = display ? nd_meta_sink_get_sink (display) : g_object_get_data (row, "emite-manual-cast");
  if (current == previous && gtk_widget_get_parent (GTK_WIDGET (row)))
    begin_capture (self, self->retry_compatible, FALSE);
  else
    show_status (self, SESSION_ERROR, "dialog-warning-symbolic", "El destino ha cambiado",
                 "Selecciona de nuevo el dispositivo para compartir.");
  return G_SOURCE_REMOVE;
}

static gboolean
queue_reconnect (NdWindow *self)
{
  if (self->closing || self->paused || self->retried || !self->metrics_started || !self->selected ||
      !self->destination || !self->reconnect || !adw_switch_row_get_active (self->reconnect))
    return FALSE;
  g_autoptr(NdSink) previous = g_object_ref (self->selected);
  self->retried = TRUE;
  self->retry_compatible = self->compatible_profile;
  end_session (self, "conexión interrumpida");
  if (self->destination && !self->closing)
    {
      self->reconnect_sink = g_steal_pointer (&previous);
      self->reconnect_timer = g_timeout_add_seconds (5, retry_interrupted, self);
      show_status (self, SESSION_CONNECTING, "view-refresh-symbolic", "Conexión interrumpida",
                   "Nuevo intento en 5 segundos. Confirma la captura en KDE o pulsa Cancelar.");
    }
  else if (!self->closing)
    show_status (self, SESSION_ERROR, "dialog-warning-symbolic", "Destino no disponible",
                 "Selecciona de nuevo el dispositivo.");
  return TRUE;
}

static void
update_stream_state (NdWindow *self)
{
  NdSinkState state;
  NdSinkProtocol protocol;
  g_autofree char *name = NULL;
  g_autofree char *firewall = NULL;
  g_autoptr(GtkStringList) video_codecs = NULL;
  g_autoptr(GtkStringList) audio_codecs = NULL;

  g_object_get (self->stream, "state", &state, "protocol", &protocol,
                "display-name", &name, NULL);
  switch (state)
    {
    case ND_SINK_STATE_ENSURE_FIREWALL:
      if (protocol == ND_SINK_PROTOCOL_CC)
        {
          clear_timeout (self);
          show_status (self, SESSION_CONNECTING, "security-high-symbolic",
                       "Autoriza Google Cast en KDE",
                       "Permite temporalmente el puerto de vídeo de esta emisión.");
          break;
        }
      G_GNUC_FALLTHROUGH;
    case ND_SINK_STATE_WAIT_P2P:
      show_status (self, SESSION_CONNECTING, "network-wireless-symbolic",
                   "Conectando por Wi-Fi Direct", name);
      break;
    case ND_SINK_STATE_WAIT_SOCKET:
      if (protocol == ND_SINK_PROTOCOL_CC)
        {
          show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Conectando por Google Cast", name);
          break;
        }
      G_GNUC_FALLTHROUGH;
    case ND_SINK_STATE_WAIT_STREAMING:
      if (protocol == ND_SINK_PROTOCOL_CC && !self->timeout)
        self->timeout = g_timeout_add_seconds (CONNECT_TIMEOUT_SECONDS, connection_timed_out, self);
      show_status (self, SESSION_CONNECTING, "emite-display-symbolic",
                   "Esperando al dispositivo", name);
      break;
    case ND_SINK_STATE_STREAMING:
      clear_timeout (self);
      show_status (self, SESSION_STREAMING, "emite-display-symbolic", "Enviando vídeo", NULL);
      start_browser_share (self);
      break;
    case ND_SINK_STATE_ERROR:
      /* NetworkManager reports loss of an established Wi-Fi Direct group
       * as ERROR rather than DISCONNECTED. Never retry initial setup. */
      if (ND_IS_WFD_P2P_SINK (self->stream) && queue_reconnect (self))
        break;
      g_object_get (self->stream, "missing-video-codec", &video_codecs,
                    "missing-audio-codec", &audio_codecs, "missing-firewall-zone", &firewall, NULL);
      if (protocol == ND_SINK_PROTOCOL_CC && g_strcmp0 (firewall, "ufw") == 0)
        show_error (self, "Google Cast necesita acceso al vídeo",
                    g_file_test (LAN_FIREWALL_HELPER, G_FILE_TEST_IS_EXECUTABLE) ?
                    "Vuelve a intentarlo y autoriza la conexión en el diálogo de KDE." :
                    "Instala el paquete emite-network-helper y vuelve a intentar la conexión.");
      else if (ND_IS_CC_SINK (self->stream))
        {
          NdCCSinkError reason = nd_cc_sink_get_last_error (ND_CC_SINK (self->stream));
          if (reason != ND_CC_SINK_ERROR_CONNECTION || !queue_reconnect (self))
            show_cast_error (self, reason);
        }
      else if ((video_codecs && g_list_model_get_n_items (G_LIST_MODEL (video_codecs))) ||
          (audio_codecs && g_list_model_get_n_items (G_LIST_MODEL (audio_codecs))))
        show_error (self, "Falta un códec de GStreamer",
                    "Comprueba que tienes instalados gst-plugins-ugly y gst-libav.");
      else if (is_arroz_receiver (self->stream) &&
               !g_file_test (MIRACAST_PEER_HELPER, G_FILE_TEST_IS_EXECUTABLE))
        show_error (self, "Falta el asistente de Miracast",
                    "Instala el paquete emite-network-helper una vez para conectar con el receptor configurado desde Emite.");
      else if (ND_IS_WFD_P2P_SINK (self->stream) &&
               !nd_wfd_p2p_sink_link_established (ND_WFD_P2P_SINK (self->stream)))
        show_error (self, "No se pudo establecer Wi-Fi Direct",
                    "Abre «Compartir pantalla» en la pizarra y acepta la solicitud de Miracast si aparece.");
      else if (protocol == ND_SINK_PROTOCOL_CC)
        show_error (self, "Falló la conexión por Google Cast",
                    "Comprueba que el portátil y la pizarra estén en la misma red y que esta permita la comunicación entre ambos.");
      else
        show_error (self, "No se pudo conectar",
                    "Vuelve a abrir la opción de compartir pantalla en la pizarra y verifica que acepte conexiones entrantes.");
      break;
    case ND_SINK_STATE_DISCONNECTED:
      if (queue_reconnect (self))
        break;
      show_error (self, "La conexión se cerró",
                  "Puedes volver a elegir la pizarra para iniciar otra sesión.");
      break;
    }
}

static void
screen_source_free (gpointer data)
{
  ScreenSource *source = data;
  if (source->fd >= 0)
    close (source->fd);
  if (source->switchable)
    g_weak_ref_clear (&source->slot);
  g_clear_pointer (&source->stats, nd_video_stats_unref);
  g_clear_pointer (&source->projection, nd_projection_card_unref);
}

static void
screen_source_unref (gpointer data)
{
  g_atomic_rc_box_release_full (data, screen_source_free);
}

static void
source_handler_destroy (gpointer data, GClosure *closure)
{
  screen_source_unref (data);
}

/* imagefreeze can keep a frame after a portal pool is replaced. Ask PipeWire
 * to copy borrowed system memory while its stream is locked. An explicitly
 * negotiated DMA-BUF keeps its own descriptor and can stay on the GPU. */
static GstPadProbeReturn
capture_caps_changed (GstPad *pad, GstPadProbeInfo *probe, gpointer data)
{
  GstEvent *event = GST_PAD_PROBE_INFO_EVENT (probe);
  if (GST_EVENT_TYPE (event) == GST_EVENT_CAPS)
    {
      GstCaps *caps;
      gst_event_parse_caps (event, &caps);
      GstCapsFeatures *features = gst_caps_get_features (caps, 0);
      gboolean dma = !gst_caps_features_is_any (features) &&
                     gst_caps_features_contains (features, "memory:DMABuf");
      g_object_set (data, "always-copy", !dma, NULL);
    }
  return GST_PAD_PROBE_OK;
}

static GstElement *
make_capture_branch (ScreenSource *source)
{
  GstElement *video;
  if (source->synthetic)
    {
      video = gst_element_factory_make ("videotestsrc", NULL);
      if (!video)
        return NULL;
      g_object_set (video, "is-live", TRUE, NULL);
      gst_util_set_object_arg (G_OBJECT (video), "pattern", "smpte");
      nd_video_stats_watch_capture (video, source->stats);
    }
  else
    {
      /* Keep the last image downstream of PipeWire. Its source-level keepalive
       * can stall on a copied frame while the capture producer keeps moving. */
      g_autoptr(GError) error = NULL;
      video = gst_parse_bin_from_description (
        "pipewiresrc name=capture do-timestamp=true always-copy=true min-buffers=4 ! "
        "imagefreeze allow-replace=true is-live=true ! capsfilter name=cadence", TRUE, &error);
      if (!video || error)
        {
          gst_clear_object (&video);
          return NULL;
        }
      g_autoptr(GstElement) capture = gst_bin_get_by_name (GST_BIN (video), "capture");
      g_autoptr(GstElement) cadence = gst_bin_get_by_name (GST_BIN (video), "cadence");
      g_autofree char *path = g_strdup_printf ("%u", source->node);
      g_object_set (capture, "path", path, "fd", source->fd, NULL);
      g_autoptr(GstPad) capture_pad = gst_element_get_static_pad (capture, "src");
      gst_pad_add_probe (capture_pad, GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM, capture_caps_changed, capture, NULL);
      nd_scale_cache_mark (capture);
      nd_video_stats_watch_capture (capture, source->stats);
      if (g_object_class_find_property (G_OBJECT_GET_CLASS (capture), "provide-clock"))
        g_object_set (capture, "provide-clock", FALSE, NULL);
      g_autoptr(GstCaps) caps = gst_caps_new_simple ("video/x-raw",
        "framerate", GST_TYPE_FRACTION, (int) source->frame_rate, 1, NULL);
      gst_caps_set_features (caps, 0, gst_caps_features_new_any ());
      g_object_set (cadence, "caps", caps, NULL);
      g_object_set_data_full (G_OBJECT (capture), "emite-captura",
                              g_atomic_rc_box_acquire (source), screen_source_unref);
    }
  return video;
}

static GstElement *
make_video_source (NdSink *sink, ScreenSource *source)
{
  GstElement *video = make_capture_branch (source);
  if (!video)
    return NULL;
  if (source->switchable)
    {
      video = nd_switch_new (video);
      if (!video)
        return NULL;
      g_weak_ref_set (&source->slot, video);
    }
  if (source->projection)
    {
      video = nd_projection_card_wrap (source->projection, video, source->frame_rate);
      if (!video)
        return NULL;
    }
  nd_video_bitrate_set (G_OBJECT (video), source->bitrate_kbps);
  nd_video_bitrate_set_automatic (G_OBJECT (video), source->automatic_bitrate);
  nd_video_frame_rate_set (G_OBJECT (video), source->frame_rate);
  /* HLS and external AirPlay players retain their fixed segment cadence. */
  if (sink)
    nd_pacing_set (video, source->profile);
  nd_video_stats_bind (video, source->stats);
  return gst_object_ref_sink (video);
}

static GstElement *
make_audio_source (NdSink *sink, gpointer data)
{
  NdProjectionCard *card = data;
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) source = gst_parse_bin_from_description (
    "pulsesrc name=monitor do-timestamp=true ! audioconvert ! volume name=privacy-mute", TRUE, &error);
  if (!source || error || !card)
    return NULL;
  g_autoptr(GstElement) monitor = gst_bin_get_by_name (GST_BIN (source), "monitor");
  g_autoptr(GstElement) volume = gst_bin_get_by_name (GST_BIN (source), "privacy-mute");
  if (!monitor || !volume)
    return NULL;
  g_object_set (monitor, "device", "@DEFAULT_MONITOR@", "client-name", "Emite", NULL);
  nd_projection_card_watch_audio (card, volume);
  return gst_object_ref_sink (g_steal_pointer (&source));
}

static void
release_audio_card (gpointer data, GClosure *closure)
{
  nd_projection_card_unref (data);
}

static void
configure_video (NdWindow *self, ScreenSource *source)
{
  static const guint quality_bitrates[] = {ND_VIDEO_BITRATE_AUTO_START, 4000,
                                          ND_VIDEO_BITRATE_DEFAULT, 8000};
  guint selection = nd_option (self->options, "quality", 3, 0);
  source->automatic_bitrate = selection == 0;
  source->bitrate_kbps = selection < G_N_ELEMENTS (quality_bitrates) ?
    quality_bitrates[selection] : ND_VIDEO_BITRATE_DEFAULT;
  source->frame_rate = nd_option (self->options, "fps", 1, 0) ?
    ND_VIDEO_FAST_FPS : ND_VIDEO_DEFAULT_FPS;
  source->profile = self->effective_profile;
  if (source->profile != ND_PROFILE_CUSTOM)
    {
      source->automatic_bitrate = TRUE;
      source->frame_rate = source->profile == ND_PROFILE_MEDIA || source->profile == ND_PROFILE_LOW_LATENCY ? 60 : 30;
      source->bitrate_kbps = source->profile == ND_PROFILE_ECO ? 2500 :
                             source->profile == ND_PROFILE_MEDIA ? 6000 : ND_VIDEO_BITRATE_AUTO_START;
    }
  if (self->compatible_profile)
    {
      source->profile = ND_PROFILE_CUSTOM;
      source->automatic_bitrate = FALSE;
      source->bitrate_kbps = 4000;
      source->frame_rate = ND_VIDEO_DEFAULT_FPS;
    }
}

static void
start_stream (NdWindow *self, ScreenSource *source)
{
  source->projection = nd_projection_card_ref (self->projection);
  configure_video (self, source);
  nd_video_frame_rate_set (G_OBJECT (self->selected), source->frame_rate);
  if (ND_IS_CC_SINK (self->selected))
    nd_cc_sink_set_prefer_webm (ND_CC_SINK (self->selected), self->compatible_profile);

  /* The selected object is a concrete sink, kept alive across the portal request. */
  self->stream = nd_sink_start_stream (self->selected);
  if (!self->stream)
    {
      show_error (self, "No se pudo iniciar la conexión",
                  "Vuelve a seleccionar la pizarra cuando esté disponible.");
      return;
    }

  if (self->capture_output == XDP_OUTPUT_WINDOW && self->session)
    {
      source->switchable = TRUE;
      g_weak_ref_init (&source->slot, NULL);
      self->live_source = g_atomic_rc_box_acquire (source);
    }
  self->source_handler = g_signal_connect_data (self->stream, "create-source",
                                                G_CALLBACK (make_video_source),
                                                g_atomic_rc_box_acquire (source),
                                                source_handler_destroy, 0);
  if (gtk_switch_get_active (self->audio) && !self->test_mode)
    self->audio_handler = g_signal_connect_data (self->stream, "create-audio-source", G_CALLBACK (make_audio_source),
                           nd_projection_card_ref (self->projection), release_audio_card, 0);

  /* The weak binding to the window does not keep the window or session open. */
  g_signal_connect_object (self->stream, "notify::state",
                           G_CALLBACK (stream_state_changed), self, 0);
  g_object_set (self->provider, "discover", FALSE, NULL);

  self->timeout = g_timeout_add_seconds (CONNECT_TIMEOUT_SECONDS, connection_timed_out, self);
  update_stream_state (self);
}

static void
capture_session_closed (XdpSession *session, NdWindow *self)
{
  if (self->session != session)
    return;

  /* The portal can emit closed before the Start reply reaches us. */
  if (!self->capture_started)
    show_error (self, "No se inició la captura",
                "El selector se cerró antes de confirmar. Vuelve a elegir una ventana o pantalla y pulsa Compartir.");
  else
    show_error (self, "Se ha detenido la captura",
                "Vuelve a elegir la fuente que quieras compartir.");
}

static void
cancel_change (NdWindow *self)
{
  self->changing = FALSE;
  if (self->change_request)
    g_cancellable_cancel (self->change_request);
  g_clear_object (&self->change_request);
  if (self->pending_session)
    {
      g_signal_handlers_disconnect_by_data (self->pending_session, self);
      xdp_session_close (self->pending_session);
      g_clear_object (&self->pending_session);
    }
}

static void
change_aborted (NdWindow *self)
{
  cancel_change (self);
  if (session_live (self))
    {
      refresh_controls (self);
      adw_toast_overlay_add_toast (self->toasts,
        adw_toast_new ("No se cambió la ventana. La anterior sigue en pausa."));
    }
}

static void
pending_closed (XdpSession *session, NdWindow *self)
{
  if (session == self->pending_session)
    {
      g_clear_object (&self->pending_session);
      change_aborted (self);
    }
}

static void
replacement_started (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(NdWindow) self = data;
  g_autoptr(GError) error = NULL;
  XdpSession *next = XDP_SESSION (object);
  gboolean started = xdp_session_start_finish (next, result, &error);
  if (!self->changing || self->pending_session != next || !session_live (self))
    return;
  GVariant *streams = started ? xdp_session_get_streams (next) : NULL;
  if (!streams || g_variant_n_children (streams) != 1 || !self->live_source ||
      !self->paused || self->lan_share || self->browser_requested)
    {
      change_aborted (self);
      return;
    }
  guint32 node, type;
  g_autoptr(GVariant) props = NULL;
  g_variant_get_child (streams, 0, "(u@a{sv})", &node, &props);
  g_autoptr(GstElement) slot = g_weak_ref_get (&self->live_source->slot);
  if (!slot || !g_variant_lookup (props, "source_type", "u", &type) || type != XDP_OUTPUT_WINDOW)
    {
      change_aborted (self);
      return;
    }
  int fd = xdp_session_open_pipewire_remote (next);
  if (fd < 0)
    {
      change_aborted (self);
      return;
    }
  ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
  source->fd = fd;
  source->node = node;
  source->stats = nd_video_stats_ref (self->video_stats);
  source->projection = nd_projection_card_ref (self->projection);
  configure_video (self, source);
  source->switchable = TRUE;
  g_weak_ref_init (&source->slot, slot);
  GstElement *branch = make_capture_branch (source);
  if (!branch || !nd_switch_replace (slot, branch))
    {
      screen_source_unref (source);
      show_error (self, "Se detuvo la emisión por seguridad", "No se pudo conectar la nueva ventana.");
      return;
    }
  g_clear_signal_handler (&self->source_handler, self->stream);
  self->source_handler = g_signal_connect_data (self->stream, "create-source", G_CALLBACK (make_video_source),
    g_atomic_rc_box_acquire (source), source_handler_destroy, 0);
  g_clear_pointer (&self->live_source, screen_source_unref);
  self->live_source = source;
  self->capture_node = node;
  g_signal_handlers_disconnect_by_data (self->session, self);
  xdp_session_close (self->session);
  g_clear_object (&self->session);
  self->session = g_steal_pointer (&self->pending_session);
  g_signal_handlers_disconnect_by_data (self->session, self);
  g_signal_connect_object (self->session, "closed", G_CALLBACK (capture_session_closed), self, 0);
  g_clear_object (&self->change_request);
  self->changing = FALSE;
  self->zoom_region = 0;
  nd_projection_card_set_zoom (self->projection, FALSE);
  nd_projection_card_set_zoom (self->audience_privacy, FALSE);
  refresh_controls (self);
  nd_session_log_write (self->log, "CAPTURA cambio de ventana autorizado");
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("Nueva ventana seleccionada. Pulsa Reanudar para mostrarla."));
}

static void
replacement_created (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autofree CaptureRequest *request = data;
  g_autoptr(NdWindow) self = request->window;
  g_autoptr(GCancellable) token = request->cancellable;
  g_autoptr(GError) error = NULL;
  g_autoptr(XdpSession) next = xdp_portal_create_screencast_session_finish (XDP_PORTAL (object), result, &error);
  if (token != self->change_request || !self->changing || !session_live (self))
    {
      if (next)
        xdp_session_close (next);
      return;
    }
  if (!next)
    {
      change_aborted (self);
      return;
    }
  self->pending_session = g_object_ref (next);
  g_signal_connect_object (next, "closed", G_CALLBACK (pending_closed), self, 0);
  g_autoptr(XdpParent) parent = xdp_parent_new_gtk (GTK_WINDOW (self));
  xdp_session_start (next, parent, token, replacement_started, g_object_ref (self));
}

static void
change_window (GtkButton *button, NdWindow *self)
{
  if (!privacy_supported (self) || !self->live_source || self->changing || self->frozen || self->lan_share ||
      self->browser_requested || !self->session || !self->stream || self->capture_output != XDP_OUTPUT_WINDOW)
    return;
  if (!self->paused)
    privacy_clicked (NULL, self);
  if (!self->paused)
    return;
  self->changing = TRUE;
  self->change_request = g_cancellable_new ();
  refresh_controls (self);
  CaptureRequest *request = g_new (CaptureRequest, 1);
  request->window = g_object_ref (self);
  request->cancellable = g_object_ref (self->change_request);
  xdp_portal_create_screencast_session (self->portal, XDP_OUTPUT_WINDOW,
    XDP_SCREENCAST_FLAG_NONE, XDP_CURSOR_MODE_EMBEDDED, XDP_PERSIST_MODE_NONE, NULL,
    self->change_request, replacement_created, request);
}

static void
student_access_failed (NdWindow *self, const char *title)
{
  self->browser_requested = FALSE;
  stop_lan_share (self);
  gtk_switch_set_active (self->live_browser_switch, FALSE);
  refresh_controls (self);
  nd_session_log_write (self->log, "ENLACE %s", title);
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new (title));
}

static void
show_lan_error (NdWindow *self, const char *title, const char *description)
{
  if (self->lan_requested)
    show_error (self, title, description);
  else
    student_access_failed (self, title);
}

static void
lan_failed (NdLanShare *share, const char *message, NdWindow *self)
{
  if (self->airplay_video == share)
    show_error (self, "La captura del vídeo AirPlay se ha detenido", message);
  else if (self->lan_share == share || self->cast_preview == share)
    {
      g_debug ("Enlace local: %s", message);
      show_lan_error (self, "La emisión por enlace se detuvo",
                      "Vuelve a elegir la fuente para compartir.");
    }
}

static char *
local_hostname (NdWindow *self)
{
  if (!self->avahi || self->test_mode)
    return NULL;
  g_autoptr(GDBusConnection) system = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, NULL);
  if (!system)
    return NULL;
  g_autoptr(GVariant) reply = g_dbus_connection_call_sync (system,
    "org.freedesktop.Avahi", "/", "org.freedesktop.Avahi.Server", "GetHostNameFqdn",
    NULL, G_VARIANT_TYPE ("(s)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 750, NULL, NULL);
  if (!reply)
    return NULL;
  const char *hostname;
  g_variant_get (reply, "(&s)", &hostname);
  return g_str_has_suffix (hostname, ".local") ? g_strdup (hostname) : NULL;
}

static GdkTexture *
invitation_qr (const char *url)
{
  QRcode *qr = QRcode_encodeString8bit (url, 0, QR_ECLEVEL_M);
  if (!qr)
    return NULL;
  const guint scale = 4, margin = 4;
  guint size = (qr->width + 2 * margin) * scale;
  guint stride = size * 3;
  guint8 *pixels = g_malloc (size * stride);
  memset (pixels, 255, size * stride);
  for (guint y = 0; y < (guint) qr->width; y++)
    for (guint x = 0; x < (guint) qr->width; x++)
      if (qr->data[y * qr->width + x] & 1)
        for (guint row = 0; row < scale; row++)
          memset (pixels + ((y + margin) * scale + row) * stride + (x + margin) * scale * 3,
                  0, scale * 3);
  QRcode_free (qr);
  g_autoptr(GBytes) bytes = g_bytes_new_take (pixels, size * stride);
  return gdk_memory_texture_new (size, size, GDK_MEMORY_R8G8B8, bytes, stride);
}

static void
attach_student_share (NdWindow *self, NdLanShare *share, GInetAddress *address, guint ifindex)
{
  self->lan_share = share;
  self->lan_host = g_inet_address_to_string (address);
  if (self->avahi)
    nd_lan_share_publish_name (share, self->avahi->avahi_client, ifindex);
}

static void
show_invitation (NdWindow *self)
{
  const char *name = nd_lan_share_get_name (self->lan_share);
  g_autofree char *fallback_name = name ? NULL : local_hostname (self);
  g_autofree char *invitation = nd_lan_share_invitation (self->lan_share, name ? name : fallback_name);
  g_autoptr(GdkTexture) qr = invitation_qr (nd_lan_share_get_url (self->lan_share));
  gtk_widget_set_visible (GTK_WIDGET (self->project_button), self->projection && qr && (!self->lan_requested || self->chrome_cast));
  gtk_picture_set_paintable (self->lan_qr, qr ? GDK_PAINTABLE (qr) : NULL);
  gtk_widget_set_visible (GTK_WIDGET (self->lan_qr), qr != NULL);
  gtk_label_set_text (self->lan_code, nd_lan_share_get_code (self->lan_share));
  gtk_editable_set_text (GTK_EDITABLE (self->lan_web), invitation);
  gboolean firewall = !self->test_mode && g_file_test (LAN_FIREWALL_HELPER, G_FILE_TEST_IS_EXECUTABLE);
  gtk_widget_set_visible (GTK_WIDGET (self->lan_allow), firewall);
  gtk_widget_set_sensitive (GTK_WIDGET (self->lan_allow), TRUE);
  gtk_button_set_label (self->lan_allow, "Permitir acceso en esta red");
  if (self->lan_requested && !self->chrome_cast)
    show_status (self, SESSION_INVITING, "emite-link-symbolic", "Invitación activa",
                 "Escanea el QR o abre el enlace en un equipo de la misma red.");
  else
    gtk_widget_set_visible (self->lan_links, TRUE);
}

static gboolean
lan_wait_for_video (gpointer data)
{
  NdWindow *self = data;
  if (!nd_lan_share_is_ready (self->cast_preview))
    {
      if (g_get_monotonic_time () < self->lan_deadline)
        return G_SOURCE_CONTINUE;
      self->lan_ready_id = 0;
      show_lan_error (self, "El enlace local no recibió vídeo",
                      "Vuelve a compartir y comprueba que la fuente sigue abierta.");
      return G_SOURCE_REMOVE;
    }
  self->lan_ready_id = 0;
  start_cast_tab (self);
  start_browser_share (self);
  return G_SOURCE_REMOVE;
}

static gboolean
prepare_lan_sources (NdWindow *self, ScreenSource *source, GstElement **video, GstElement **audio, GError **error)
{
  configure_video (self, source);
  *video = make_video_source (NULL, source);
  gboolean with_audio = !self->test_mode && gtk_switch_get_active (self->audio);
  *audio = with_audio ? make_audio_source (NULL, source->projection) : NULL;
  if (*video && (!with_audio || *audio))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "No se pudo preparar el vídeo o el audio del enlace.");
  return FALSE;
}

static gboolean
open_invitation_capture (gpointer data, GstElement **video, GstElement **audio, GError **error)
{
  NdWindow *self = data;
  int fd = self->session ? xdp_session_open_pipewire_remote (self->session) : -1;
  if (fd < 0 && !self->test_mode)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "PipeWire no abrió la captura para el enlace.");
      return FALSE;
    }
  ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
  source->fd = fd;
  source->node = self->capture_node;
  source->synthetic = self->test_mode;
  source->projection = nd_projection_card_ref (self->audience_privacy);
  if (self->lan_requested && self->video_stats)
    source->stats = nd_video_stats_ref (self->video_stats);
  gboolean prepared = prepare_lan_sources (self, source, video, audio, error);
  screen_source_unref (source);
  return prepared;
}

static void
invitation_encoder_ready (GObject *owner, GAsyncResult *result, gpointer data)
{
  NdWindow *self = ND_WINDOW (owner);
  if (!self->closing && self->lan_share && self->request == g_task_get_cancellable (G_TASK (result)) &&
      nd_encoder_scan_finish (result))
    nd_lan_share_encoder_ready (self->lan_share);
}

static void
prepare_invitation (NdLanShare *share, NdWindow *self)
{
  if (self->lan_share == share && self->request && !self->closing)
    nd_encoder_scan_async (G_OBJECT (self), FALSE, nd_encoder_probe_cancellable,
                           self->request, invitation_encoder_ready);
}

static void
open_invitation (NdWindow *self)
{
  guint prefix = 8, ifindex = 0;
  g_autoptr(GInetAddress) address = self->test_mode ? g_inet_address_new_loopback (G_SOCKET_FAMILY_IPV4) :
    nd_lan_share_find_address (&prefix, &ifindex);
  g_autoptr(GError) error = NULL;
  NdLanShare *share = NULL;
  if (address)
    share = self->chrome_cast ? nd_lan_share_new_audience (self->cast_preview, address, prefix, &error) :
      nd_lan_share_new_invitation (address, prefix, open_invitation_capture, self, &error);
  if (!share)
    {
      show_lan_error (self, "No se pudo abrir el enlace en la red local",
                      error ? error->message : "Conecta los dispositivos a la misma red IPv4.");
      return;
    }
  if (self->lan_requested && !self->chrome_cast)
    {
      g_signal_connect_object (share, "prepare-encoder", G_CALLBACK (prepare_invitation), self, 0);
      nd_lan_share_defer_encoder (share);
    }
  attach_student_share (self, share, address, ifindex);
  g_signal_connect_object (share, "failed", G_CALLBACK (lan_failed), self, 0);
  if (self->lan_requested && !self->chrome_cast)
    g_object_set (self->provider, "discover", FALSE, NULL);
  show_invitation (self);
}

static void
start_lan_share (NdWindow *self, ScreenSource *source)
{
  if (!self->chrome_cast)
    {
      open_invitation (self);
      return;
    }
  /* Chrome itself is an active viewer and needs its video immediately. */
  g_autoptr(GInetAddress) address = g_inet_address_new_loopback (G_SOCKET_FAMILY_IPV4);
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) video = NULL, audio = NULL;
  source->projection = nd_projection_card_ref (self->projection);
  if (prepare_lan_sources (self, source, &video, &audio, &error))
    self->cast_preview = nd_lan_share_new (address, 8, video, audio, &error);
  if (!self->cast_preview)
    {
      show_lan_error (self, "No se pudo preparar el vídeo para Chrome", error->message);
      return;
    }
  nd_lan_share_enable_projection (self->cast_preview);
  g_signal_connect_object (self->cast_preview, "failed", G_CALLBACK (lan_failed), self, 0);
  g_object_set (self->provider, "discover", FALSE, NULL);
  show_status (self, SESSION_CONNECTING, "emite-link-symbolic", "Preparando el vídeo para Chrome", NULL);
  self->lan_deadline = g_get_monotonic_time () + 20 * G_TIME_SPAN_SECOND;
  self->lan_ready_id = g_timeout_add (250, lan_wait_for_video, self);
}

static gboolean
switch_to_tab_mirroring (NdWindow *self)
{
  g_autofree char *chrome = g_find_program_in_path ("google-chrome-stable");
  if (!chrome || (!self->session && !self->test_mode))
    return FALSE;

  /* Keep the user's portal selection and the explicit web sharing choice. */
  int fd = self->session ? xdp_session_open_pipewire_remote (self->session) : -1;
  if (!self->test_mode && fd < 0)
    return FALSE;
  nd_session_log_write (self->log, "CAST reproductor estándar rechazado; cambio a duplicación de pestaña");
  sample_log (self);
  clear_timeout (self);
  stop_lan_share (self);
  stop_sink (self);
  self->chrome_cast = TRUE;
  self->lan_requested = TRUE;
  gtk_label_set_text (self->session_protocol, "Google Cast · Duplicación");
  ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
  source->fd = fd;
  source->node = self->capture_node;
  source->stats = nd_video_stats_ref (self->video_stats);
  source->synthetic = self->test_mode;
  start_lan_share (self, source);
  screen_source_unref (source);
  return TRUE;
}

static void
start_browser_share (NdWindow *self)
{
  if (!self->browser_requested || self->lan_share)
    return;
  if (self->chrome_cast && (!self->cast_preview || self->lan_ready_id))
    return;
  open_invitation (self);
}

typedef struct
{
  NdWindow *window;
  GSubprocess *process;
} SessionChild;

static SessionChild *
session_child_new (NdWindow *self, GSubprocess *process)
{
  SessionChild *child = g_new (SessionChild, 1);
  child->window = g_object_ref (self);
  child->process = g_object_ref (process);
  return child;
}

static void
session_child_free (SessionChild *child)
{
  g_object_unref (child->window);
  g_object_unref (child->process);
  g_free (child);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (SessionChild, session_child_free)

static void
show_cast_preview (NdWindow *self)
{
  show_status (self, SESSION_INVITING, "emite-display-symbolic", "El vídeo está listo en este equipo",
               "Abre el vídeo en Chrome, pulsa Reproducir y selecciona Enviar pestaña.");
}

static void
cast_tab_read (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(SessionChild) child = data;
  NdWindow *self = child->window;
  GDataInputStream *input = G_DATA_INPUT_STREAM (object);
  g_autofree char *line = g_data_input_stream_read_line_finish (input, result, NULL, NULL);
  if (self->cast_tab != child->process)
    return;
  guint64 frames, dropped, position;
  char extra;
  if (line && sscanf (line, "CAST_PLAYER %" G_GUINT64_FORMAT " %" G_GUINT64_FORMAT
                      " %" G_GUINT64_FORMAT " %c", &frames, &dropped, &position, &extra) == 3)
    {
      nd_session_log_write (self->log, "CHROME fotogramas_pestaña=%" G_GUINT64_FORMAT
                            " descartados=%" G_GUINT64_FORMAT " posición_ms=%" G_GUINT64_FORMAT,
                            frames, dropped, position);
      g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, cast_tab_read,
                                           g_steal_pointer (&child));
      return;
    }
  if (g_strcmp0 (line, "CAST_STARTED") == 0)
    {
      g_object_set_data (G_OBJECT (child->process), "emite-route-started", GINT_TO_POINTER (TRUE));
      show_status (self, SESSION_STREAMING, "emite-display-symbolic", "Duplicando en Chrome", NULL);
      g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, cast_tab_read,
                                           g_steal_pointer (&child));
      return;
    }
  if (g_strcmp0 (line, "CAST_ENDED") == 0)
    {
      nd_session_log_write (self->log, "CHROME ruta finalizada");
      session_button_clicked (NULL, self);
      return;
    }
  g_output_stream_close (g_subprocess_get_stdin_pipe (self->cast_tab), NULL, NULL);
  g_clear_object (&self->cast_tab);
  if (g_object_get_data (G_OBJECT (child->process), "emite-route-started"))
    show_error (self, "Chrome ha cerrado la duplicación", "Puedes volver a seleccionar la pizarra.");
  else
    show_cast_preview (self);
}

static void
start_cast_tab (NdWindow *self)
{
  const char *id = self->selected ? g_object_get_data (G_OBJECT (self->selected), "emite-cast-id") : NULL;
  if (!id || !*id || !self->cast_helper || !g_file_test (self->cast_helper, G_FILE_TEST_IS_EXECUTABLE))
    {
      show_cast_preview (self);
      return;
    }

  g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new (
    G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE);
  g_subprocess_launcher_unsetenv (launcher, "LD_LIBRARY_PATH");
  g_subprocess_launcher_setenv (launcher, "EMITE_CAST_PLAYER_STATS", "1", TRUE);
  self->cast_tab = g_subprocess_launcher_spawn (launcher, NULL, self->cast_helper, id, NULL);
  g_autofree char *url = g_strconcat (nd_lan_share_get_url (self->cast_preview), "\n", NULL);
  if (!self->cast_tab || !g_output_stream_write_all (g_subprocess_get_stdin_pipe (self->cast_tab),
                                                     url, strlen (url), NULL, NULL, NULL))
    {
      g_clear_object (&self->cast_tab);
      show_cast_preview (self);
      return;
    }
  show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Iniciando la duplicación en Chrome",
               "Espera mientras Chrome conecta la pestaña de vídeo con el receptor.");
  g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->cast_tab));
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, cast_tab_read,
                                       session_child_new (self, self->cast_tab));
}

static void
lan_permission_read (GObject *input, GAsyncResult *result, gpointer data)
{
  g_autoptr(SessionChild) permission = data;
  NdWindow *self = permission->window;
  g_autofree char *line = g_data_input_stream_read_line_finish (G_DATA_INPUT_STREAM (input), result, NULL, NULL);
  if (self->lan_firewall != permission->process)
    return;

  if (g_strcmp0 (line, "READY") == 0)
    gtk_button_set_label (self->lan_allow, "Acceso permitido");
  else
    {
      g_clear_object (&self->lan_firewall);
      gtk_button_set_label (self->lan_allow, "Volver a autorizar el cortafuegos");
      gtk_widget_set_sensitive (GTK_WIDGET (self->lan_allow), TRUE);
    }
}

static void
lan_allow_clicked (GtkButton *button, NdWindow *self)
{
  if (!self->lan_share || self->lan_firewall)
    return;
  g_autofree char *port = g_strdup_printf ("%u", nd_lan_share_get_port (self->lan_share));
  g_autofree char *pid = g_strdup_printf ("%d", getpid ());
  self->lan_firewall = g_subprocess_new (G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
    NULL, "/usr/bin/pkexec", "--disable-internal-agent", LAN_FIREWALL_HELPER, self->lan_host, port, pid, NULL);
  if (!self->lan_firewall)
    {
      gtk_button_set_label (button, "Volver a autorizar el cortafuegos");
      return;
    }

  gtk_button_set_label (button, "Autorizando…");
  gtk_widget_set_sensitive (GTK_WIDGET (button), FALSE);
  g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->lan_firewall));
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, lan_permission_read,
                                       session_child_new (self, self->lan_firewall));
}

static void
lan_copy_code (GtkButton *button, NdWindow *self)
{
  if (!self->lan_share)
    return;
  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (self)),
                          nd_lan_share_get_code (self->lan_share));
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("Código copiado"));
}

static void
lan_copy_link (GtkButton *button, NdWindow *self)
{
  if (!self->lan_share)
    return;
  g_autofree char *vlc = button == self->lan_copy_vlc ?
    g_strconcat (nd_lan_share_get_url (self->lan_share), "video.m3u8", NULL) : NULL;
  const char *link = vlc ? vlc : gtk_editable_get_text (GTK_EDITABLE (self->lan_web));
  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (self)), link);
  adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("Enlace copiado"));
}

typedef struct
{
  NdWindow *window;
  GSubprocess *process;
  ScreenSource *source;
  char *uuid;
} AssistedRequest;

static void
assisted_exited (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(NdWindow) self = data;
  GSubprocess *process = G_SUBPROCESS (object);
  g_autoptr(GError) error = NULL;
  gboolean waited = g_subprocess_wait_finish (process, result, &error);
  if (self->arroz_helper != process)
    return;

  int status = waited && g_subprocess_get_if_exited (process) ?
    g_subprocess_get_exit_status (process) : -1;
  g_clear_object (&self->arroz_helper);
  if (status == 0 && self->stream)
    return;

  if (status == 126 || status == 127)
    show_error (self, "Falta autorizar el asistente de Miracast",
                "Vuelve a elegir el receptor configurado y confirma la solicitud de KDE.");
  else if (status == 4)
    show_error (self, "No se pudo abrir el puerto de vídeo",
                "La pizarra se enlazó por Wi-Fi Direct. Revisa la configuración del cortafuegos.");
  else
    show_error (self, "El asistente de Miracast no pudo conectar",
                "Comprueba que la pizarra sigue en Compartir pantalla y vuelve a seleccionarla.");
}

static void
assisted_ready (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autofree AssistedRequest *request = data;
  g_autoptr(NdWindow) self = request->window;
  g_autoptr(GSubprocess) process = request->process;
  g_autofree char *uuid = request->uuid;
  g_autofree char *line = g_data_input_stream_read_line_finish (G_DATA_INPUT_STREAM (object), result, NULL, NULL);

  if (self->arroz_helper == process)
    {
      if (g_strcmp0 (line, "READY") == 0)
        {
          nd_wfd_p2p_sink_set_activation_uuid (ND_WFD_P2P_SINK (self->selected), uuid);
          start_stream (self, request->source);
        }
      g_subprocess_wait_async (process, NULL, assisted_exited, g_object_ref (self));
    }

  screen_source_unref (request->source);
}

static void
start_selected_stream (NdWindow *self, ScreenSource *source)
{
  if (self->lan_requested)
    {
      start_lan_share (self, source);
      return;
    }
  if (!is_arroz_receiver (self->selected) ||
      !g_file_test (MIRACAST_PEER_HELPER, G_FILE_TEST_IS_EXECUTABLE))
    {
      start_stream (self, source);
      return;
    }

  g_autofree char *uuid = g_uuid_string_random ();
  g_autoptr(GError) error = NULL;
  self->arroz_helper = g_subprocess_new (G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
                                        &error, "/usr/bin/pkexec", "--disable-internal-agent",
                                        MIRACAST_PEER_HELPER, uuid, NULL);
  if (!self->arroz_helper)
    {
      g_debug ("No se pudo iniciar el asistente de Miracast: %s", error->message);
      show_error (self, "Asistente de Miracast no disponible",
                  "Comprueba que Polkit y el asistente de Emite están instalados.");
      return;
    }

  show_status (self, SESSION_CONNECTING, "dialog-password-symbolic", "Autoriza Miracast en KDE",
               "el receptor configurado");
  AssistedRequest *request = g_new0 (AssistedRequest, 1);
  request->window = g_object_ref (self);
  request->process = g_object_ref (self->arroz_helper);
  request->source = g_atomic_rc_box_acquire (source);
  request->uuid = g_steal_pointer (&uuid);
  g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->arroz_helper));
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, assisted_ready, request);
}

static void
session_started (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(NdWindow) self = data;
  g_autoptr(GError) error = NULL;
  XdpSession *session = XDP_SESSION (object);
  gboolean started = xdp_session_start_finish (session, result, &error);

  if (session != self->session)
    return;

  if (!started)
    {
      if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        {
          session_button_clicked (NULL, self);
          return;
        }
      g_debug ("El portal cerró la solicitud: %s", error ? error->message : "sin detalles");
      show_error (self, "No se inició la captura",
                  "Elige una pantalla o ventana y confirma el permiso en el selector del sistema.");
      return;
    }

  self->capture_started = TRUE;
  GVariant *streams = xdp_session_get_streams (session);
  g_autoptr(GstElementFactory) factory = gst_element_factory_find ("pipewiresrc");
  if (!streams || g_variant_n_children (streams) != 1 || !factory)
    {
      show_error (self, "No se pudo preparar la captura",
                  "Comprueba que el portal de tu escritorio y el complemento de PipeWire estén disponibles.");
      return;
    }
  g_autoptr(GVariant) stream = g_variant_get_child_value (streams, 0);
  g_autoptr(GVariant) properties = g_variant_get_child_value (stream, 1);
  guint32 source_type;
  if (g_variant_lookup (properties, "source_type", "u", &source_type))
    {
      /* KDE also offers a virtual display when an application requests a monitor. */
      gboolean virtual_monitor = self->capture_output == XDP_OUTPUT_MONITOR &&
                                 source_type == XDP_OUTPUT_VIRTUAL;
      if (source_type != self->capture_output && !virtual_monitor)
        {
          show_error (self, "La captura no coincide con tu elección",
                      "Elige en KDE el mismo tipo de fuente que seleccionaste en Emite.");
          return;
        }
      if (virtual_monitor)
        gtk_label_set_text (self->session_source, "Pantalla virtual");
    }

  nd_session_log_write (self->log, "CAPTURA autorizada por el portal");
  g_variant_get_child (stream, 0, "u", &self->capture_node);
  if (self->airplay_target)
    {
      start_airplay (self);
      return;
    }
  if (self->lan_requested && !self->chrome_cast)
    {
      open_invitation (self);
      return;
    }

  int fd = xdp_session_open_pipewire_remote (session);
  if (fd < 0)
    {
      show_error (self, "PipeWire no abrió la captura",
                  "Vuelve a elegir la pantalla o ventana que quieras compartir.");
      return;
    }

  ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
  source->fd = fd;
  source->stats = nd_video_stats_ref (self->video_stats);
  source->node = self->capture_node;
  start_selected_stream (self, source);
  screen_source_unref (source);
}

static void
session_created (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autofree CaptureRequest *request = data;
  g_autoptr(NdWindow) self = request->window;
  g_autoptr(GCancellable) cancellable = request->cancellable;
  g_autoptr(GError) error = NULL;
  g_autoptr(XdpSession) session =
    xdp_portal_create_screencast_session_finish (XDP_PORTAL (object), result, &error);

  if (self->request != cancellable)
    {
      if (session)
        xdp_session_close (session);
      return;
    }

  if (!session)
    {
      if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        {
          session_button_clicked (NULL, self);
          return;
        }
      g_debug ("No se pudo abrir el portal: %s", error ? error->message : "sin detalles");
      show_error (self, "El selector de pantalla no está disponible",
                  "Comprueba que el portal de captura de tu escritorio está activo.");
      return;
    }

  self->capture_started = FALSE;
  self->session = g_steal_pointer (&session);
  g_signal_connect_object (self->session, "closed",
                           G_CALLBACK (capture_session_closed), self, 0);
  g_autoptr(XdpParent) parent = xdp_parent_new_gtk (GTK_WINDOW (self));
  xdp_session_start (self->session, parent, self->request, session_started, g_object_ref (self));
}

static void
airplay_pin_response (AdwAlertDialog *dialog, const char *response, NdWindow *self)
{
  if (self->airplay_pin != dialog)
    return;
  self->airplay_pin = NULL;
  if (!g_str_equal (response, "connect"))
    {
      session_button_clicked (NULL, self);
      return;
    }
  GtkWidget *entry = adw_alert_dialog_get_extra_child (dialog);
  g_autofree char *code = g_strconcat (gtk_editable_get_text (GTK_EDITABLE (entry)), "\n", NULL);
  gtk_editable_set_text (GTK_EDITABLE (entry), "");
  GOutputStream *input = g_subprocess_get_stdin_pipe (self->airplay);
  if (!g_output_stream_write_all (input, code, strlen (code), NULL, NULL, NULL))
    show_error (self, "Se cerró el emparejamiento",
                "Vuelve a seleccionar el receptor AirPlay.");
  else
    self->timeout = g_timeout_add_seconds (CONNECT_TIMEOUT_SECONDS, connection_timed_out, self);
}

static void
airplay_pin_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  const char *text = gtk_editable_get_text (entry);
  adw_alert_dialog_set_response_enabled (dialog, "connect", *text && !strpbrk (text, "\r\n"));
}

static void
airplay_pin_requested (NdWindow *self)
{
  if (self->airplay_pin)
    return;
  clear_timeout (self);
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (
    "Emparejar por AirPlay", "Introduce el código que aparece en el televisor o la contraseña de AirPlay configurada."));
  GtkWidget *entry = gtk_password_entry_new ();
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   "Código o contraseña de AirPlay", -1);
  g_object_set (entry, "placeholder-text", "Código o contraseña", "activates-default", TRUE, NULL);
  gtk_password_entry_set_show_peek_icon (GTK_PASSWORD_ENTRY (entry), TRUE);
  gtk_editable_set_width_chars (GTK_EDITABLE (entry), 20);
  adw_alert_dialog_set_extra_child (dialog, entry);
  adw_alert_dialog_add_responses (dialog, "cancel", "Cancelar", "connect", "Conectar", NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "connect");
  adw_alert_dialog_set_response_appearance (dialog, "connect", ADW_RESPONSE_SUGGESTED);
  adw_alert_dialog_set_response_enabled (dialog, "connect", FALSE);
  g_signal_connect_object (entry, "changed", G_CALLBACK (airplay_pin_changed), dialog, 0);
  g_signal_connect_object (dialog, "response", G_CALLBACK (airplay_pin_response), self, 0);
  self->airplay_pin = dialog;
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self));
  gtk_widget_grab_focus (entry);
}

static void
airplay_read (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(SessionChild) child = data;
  NdWindow *self = child->window;
  GDataInputStream *input = G_DATA_INPUT_STREAM (object);
  g_autofree char *line = g_data_input_stream_read_line_finish (input, result, NULL, NULL);
  if (!line || self->airplay != child->process)
    return;
  if (g_str_equal (line, "EMITE_VIDEO_ACCEPTED"))
    nd_session_log_write (self->log, "AIRPLAY el receptor aceptó la URL del vídeo");
  else if (g_str_equal (line, "EMITE_VIDEO_HLS"))
    {
      self->video_hls = TRUE;
      self->video_playing = FALSE;
      self->video_deadline = g_get_monotonic_time () + 35 * G_TIME_SPAN_SECOND;
      nd_session_log_write (self->log, "AIRPLAY cambiando a vídeo por fragmentos");
    }
  else if (g_str_has_prefix (line, "EMITE_VIDEO_BUFFER "))
    {
      guint64 ms = g_ascii_strtoull (line + strlen ("EMITE_VIDEO_BUFFER "), NULL, 10);
      if (ms <= 120000)
        nd_session_log_write (self->log, "AIRPLAY margen hasta el final del vídeo según el receptor=%" G_GUINT64_FORMAT " ms", ms);
    }
  else if (g_str_equal (line, "EMITE_VIDEO_PLAYING"))
    self->video_playing = TRUE;
  else if (g_str_equal (line, "EMITE_PIN"))
    {
      nd_session_log_write (self->log, "AIRPLAY emparejamiento solicitado");
      airplay_pin_requested (self);
    }
  else if (g_str_has_prefix (line, "EMITE_DIAG "))
    {
      gint64 values[5];
      char extra;
      if (sscanf (line, "EMITE_DIAG %" G_GINT64_FORMAT " %" G_GINT64_FORMAT " %" G_GINT64_FORMAT
                  " %" G_GINT64_FORMAT " %" G_GINT64_FORMAT " %c",
                  &values[0], &values[1], &values[2], &values[3], &values[4], &extra) == 5)
        {
          memcpy (self->airplay_counters, values, sizeof values);
          self->airplay_diag_at = g_get_monotonic_time ();
        }
    }
  else if (g_str_equal (line, "EMITE_STREAMING"))
    show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Esperando el primer vídeo de AirPlay", NULL);
  else if (g_str_has_prefix (line, "EMITE_STATS "))
    {
      guint fps, kbps, width, height;
      char extra;
      if (sscanf (line, "EMITE_STATS %u %u %u %u %c", &fps, &kbps, &width, &height, &extra) == 4 &&
          fps <= 240 && kbps <= 1000000 && width <= 16384 && height <= 16384)
        {
          self->airplay_fps = fps;
          self->airplay_kbps = kbps;
          self->airplay_width = width;
          self->airplay_height = height;
          self->airplay_sampled = g_get_monotonic_time ();
          if (!self->airplay_streaming && fps > 0)
            {
              clear_timeout (self);
              self->airplay_streaming = TRUE;
              show_status (self, SESSION_STREAMING, "emite-display-symbolic", "Enviando vídeo", NULL);
              start_browser_share (self);
            }
        }
    }
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, airplay_read,
                                       g_steal_pointer (&child));
}

static void
airplay_exited (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(NdWindow) self = data;
  GSubprocess *process = G_SUBPROCESS (object);
  g_subprocess_wait_finish (process, result, NULL);
  if (self->airplay != process)
    return;
  int status = g_subprocess_get_if_exited (process) ? g_subprocess_get_exit_status (process) : -1;
  nd_session_log_write (self->log, "AIRPLAY motor finalizado: salida=%d señal=%d", status,
                        g_subprocess_get_if_signaled (process) ? g_subprocess_get_term_sig (process) : -1);
  g_clear_object (&self->airplay);
  if (self->airplay_video)
    {
      const char *message = status == 23 ? "La pizarra exige autenticación para este vídeo" :
                            status == 25 ? "La pizarra ya tiene un vídeo en reproducción o en pausa" :
                            status == 27 ? "La pizarra ha aceptado el vídeo pero no lo ha cargado" :
                            status == 26 ? "El reproductor de la pizarra se ha detenido" :
                                           "Se ha cerrado la conexión de vídeo AirPlay";
      show_error (self, message, "Revisa el reproductor de la pizarra y vuelve a intentarlo.");
    }
  else if (status == 20)
    show_error (self, "La pizarra o el televisor ha cerrado el canal de vídeo",
                "Emite perdió la conexión con el receptor. Puedes reintentar la emisión o compartir por enlace.");
  else if (status == 21)
    show_error (self, "El receptor ha rechazado la conexión AirPlay",
                "Abre AirPlay en la pizarra o el televisor y vuelve a intentarlo.");
  else if (self->airplay_streaming)
    show_error (self, "La emisión AirPlay ha terminado",
                "Puedes volver a seleccionar el televisor para compartir.");
  else if (!g_file_test (AIRPLAY_FIREWALL_HELPER, G_FILE_TEST_IS_EXECUTABLE))
    show_error (self, "No se pudo iniciar AirPlay",
                "Comprueba el permiso de captura y los ajustes AirPlay del televisor. Si usas UFW, instala la actualización del asistente de Emite.");
  else
    show_error (self, "No se pudo iniciar AirPlay",
                "Comprueba que el televisor sigue disponible, que permite la conexión y que has confirmado la captura.");
}

static void
launch_airplay (NdWindow *self)
{
  AirplayTarget *target = self->airplay_target;
  ScreenSource settings = {0};
  configure_video (self, &settings);
  g_autofree char *port = g_strdup_printf ("%u", target->port);
  g_autofree char *fps = g_strdup_printf ("%u", settings.frame_rate);
  g_autofree char *bitrate = g_strdup_printf ("%u", settings.automatic_bitrate ? 0 : settings.bitrate_kbps);
  g_autofree char *creds = emite_config_path ("airplay-credentials.json");
  gboolean audio = gtk_switch_get_active (self->audio);
  const char *args[] = {self->airplay_motor,
    "-target", target->address, "-port", port, "-device-id", target->device_id ? target->device_id : "",
    "-emite-ui", "-emite-source", self->capture_output == XDP_OUTPUT_WINDOW ? "2" : "1",
    "-cred-backend", "file", "-creds", creds, "-resolution", "1920x1080", "-video-codec", "h264",
    "-fps", fps, "-bitrate", bitrate, "-port-range", "60000-60010",
    NULL, NULL, NULL, NULL};
  guint next_arg = G_N_ELEMENTS (args) - 4;
  args[next_arg++] = audio ? "-audio-source" : "-no-audio";
  if (audio)
    args[next_arg++] = "monitor";

  g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new (
    G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE);
  g_subprocess_launcher_unsetenv (launcher, "DOUBLETAKE_CODE");
  g_autofree char *dir = g_build_filename (g_get_user_runtime_dir (), "emite-proyeccion-XXXXXX", NULL);
  if (g_mkdtemp (dir))
    {
      self->airplay_card_dir = g_steal_pointer (&dir);
      self->airplay_card_file = g_build_filename (self->airplay_card_dir, "acceso.png", NULL);
      g_subprocess_launcher_setenv (launcher, "EMITE_CARD_FILE", self->airplay_card_file, TRUE);
    }
  else
    g_subprocess_launcher_unsetenv (launcher, "EMITE_CARD_FILE");
  g_autofree char *pipewire_arg = NULL;
  int fd = xdp_session_open_pipewire_remote (self->session);
  if (fd < 0)
    {
      show_error (self, "PipeWire no abrió la captura para AirPlay",
                  "Vuelve a elegir la pantalla o ventana que quieras compartir.");
      return;
    }
  g_subprocess_launcher_take_fd (launcher, fd, 3);
  // The motor can try a second encoder pipeline with a fresh connection.
  int fallback_fd = xdp_session_open_pipewire_remote (self->session);
  if (fallback_fd >= 0)
    g_subprocess_launcher_take_fd (launcher, fallback_fd, 4);
  pipewire_arg = g_strdup_printf ("-emite-pipewire=%u:%u", self->capture_node, fallback_fd >= 0 ? 2 : 1);
  args[next_arg] = pipewire_arg;
  g_autoptr(GError) error = NULL;
  self->airplay = g_subprocess_launcher_spawnv (launcher, args, &error);
  if (!self->airplay)
    {
      g_debug ("AirPlay: %s", error->message);
      show_error (self, "No se pudo abrir el motor AirPlay", "Reinstala la aplicación Emite.");
      return;
    }

  self->timeout = g_timeout_add_seconds (CONNECT_TIMEOUT_SECONDS, connection_timed_out, self);
  show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Conectando por AirPlay",
               "Si el televisor muestra un código, introdúcelo aquí.");
  g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->airplay));
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, airplay_read,
                                       session_child_new (self, self->airplay));
  g_subprocess_wait_async (self->airplay, NULL, airplay_exited, g_object_ref (self));
}

static gboolean
airplay_video_tick (gpointer data)
{
  NdWindow *self = data;
  gint64 now = g_get_monotonic_time ();
  if (!self->airplay && (!self->video_hls || nd_lan_share_is_ready (self->airplay_video)))
    {
      g_autofree char *dir = g_path_get_dirname (self->airplay_motor);
      g_autofree char *helper = g_build_filename (dir, "airplay-video", NULL);
      g_autofree char *port = g_strdup_printf ("%u", self->airplay_target->port);
      g_autofree char *url = g_strconcat (nd_lan_share_get_url (self->airplay_video),
                                          self->video_hls ? "video.m3u8\n" : "live.ts\n", NULL);
      self->airplay = g_subprocess_new (G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
                                       NULL, helper, self->airplay_target->address, port, NULL);
      if (!self->airplay || !g_output_stream_write_all (g_subprocess_get_stdin_pipe (self->airplay),
                                                        url, strlen (url), NULL, NULL, NULL))
        {
          self->video_tick = 0;
          show_error (self, "No se pudo abrir el reproductor AirPlay", "Comprueba la instalación de Emite.");
          return G_SOURCE_REMOVE;
        }
      self->video_deadline = now + (self->video_hls ? 35 : 15) * G_TIME_SPAN_SECOND;
      g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->airplay));
      g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, airplay_read,
                                           session_child_new (self, self->airplay));
      g_subprocess_wait_async (self->airplay, NULL, airplay_exited, g_object_ref (self));
    }
  gint64 last;
  guint64 count = nd_lan_share_receiver_progress (self->airplay_video, &last);
  gboolean delivered = count >= 2;
  if (!self->video_hls)
    {
      guint64 bytes = 0;
      nd_lan_share_continuous_bytes (self->airplay_video, &bytes);
      if (bytes > self->video_bytes)
        self->video_delivery = now;
      self->video_bytes = bytes;
      last = self->video_delivery;
      delivered = bytes > 0;
    }
  if (!self->airplay_streaming && self->video_playing && delivered)
    {
      self->airplay_streaming = TRUE;
      show_status (self, SESSION_STREAMING, "emite-display-symbolic", "Reproduciendo en la pantalla", NULL);
      start_browser_share (self);
    }
  if (now < (self->airplay_streaming ? last + 25 * G_TIME_SPAN_SECOND : self->video_deadline))
    return G_SOURCE_CONTINUE;

  if (!self->video_hls && !self->airplay_streaming && self->airplay && !self->video_requested_hls)
    {
      self->video_requested_hls = TRUE;
      self->video_deadline = now + 12 * G_TIME_SPAN_SECOND;
      g_output_stream_write_all (g_subprocess_get_stdin_pipe (self->airplay), "hls\n", 4, NULL, NULL, NULL);
      return G_SOURCE_CONTINUE;
    }
  self->video_tick = 0;
  const char *title = !self->airplay ? "No se ha preparado el vídeo" :
                      delivered ? "La pizarra ha dejado de reproducir el vídeo" : "La pizarra no ha descargado el vídeo";
  show_error (self, title, "Comprueba la conexión de la pizarra y el permiso de red de Emite.");
  return G_SOURCE_REMOVE;
}

static void
start_video_player (NdWindow *self)
{
  self->video_deadline = g_get_monotonic_time () + 25 * G_TIME_SPAN_SECOND;
  show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Preparando el vídeo en directo", NULL);
  self->video_tick = g_timeout_add (750, airplay_video_tick, self);
}

static gboolean
prepare_airplay_video (NdWindow *self, GInetAddress *peer)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) video = NULL, audio = NULL;
  ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
  source->fd = xdp_session_open_pipewire_remote (self->session);
  source->node = self->capture_node;
  source->projection = nd_projection_card_ref (self->projection);
  source->stats = nd_video_stats_ref (self->video_stats);
  if (source->fd >= 0 && prepare_lan_sources (self, source, &video, &audio, &error))
    self->airplay_video = nd_lan_share_new_receiver (peer, video, audio, &error);
  screen_source_unref (source);
  if (!self->airplay_video)
    {
      show_error (self, "No se pudo preparar el vídeo AirPlay",
                  error ? error->message : "Vuelve a seleccionar la ventana que quieres compartir.");
      return FALSE;
    }
  self->video_hls = !nd_lan_share_continuous_bytes (self->airplay_video, NULL);
  g_signal_connect_object (self->airplay_video, "failed", G_CALLBACK (lan_failed), self, 0);
  return TRUE;
}

static void
airplay_permission_read (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(SessionChild) permission = data;
  NdWindow *self = permission->window;
  g_autofree char *line = g_data_input_stream_read_line_finish (G_DATA_INPUT_STREAM (object), result, NULL, NULL);
  if (self->airplay_firewall != permission->process)
    return;
  if (g_strcmp0 (line, "READY") == 0 || g_strcmp0 (line, "NO_UFW") == 0)
    {
      if (self->airplay_video)
        start_video_player (self);
      else
        launch_airplay (self);
    }
  else
    show_error (self, "No se pudo autorizar AirPlay",
                "Conecta el televisor a la misma red y acepta la solicitud del cortafuegos cuando vuelvas a intentarlo.");
}

static void
start_airplay (NdWindow *self)
{
  if (!g_getenv ("WAYLAND_DISPLAY"))
    {
      show_error (self, "AirPlay requiere una sesión Wayland",
                  "Entra en Plasma (Wayland) para elegir qué compartir.");
      return;
    }
  if (!self->request)
    self->request = g_cancellable_new ();
  g_object_set (self->provider, "discover", FALSE, NULL);
  g_autofree char *ufw_config = NULL;
  g_autoptr(GInetAddress) peer = g_inet_address_new_from_string (self->airplay_target->address);
  gboolean video = self->airplay_target->live_video;
  if (video && (!peer || !prepare_airplay_video (self, peer)))
    return;
  const char *helper = video ? LAN_FIREWALL_HELPER : AIRPLAY_FIREWALL_HELPER;
  gboolean authorize = peer && !g_inet_address_get_is_loopback (peer) &&
    g_file_test (helper, G_FILE_TEST_IS_EXECUTABLE) &&
    g_file_get_contents ("/etc/ufw/ufw.conf", &ufw_config, NULL, NULL) &&
    g_regex_match_simple ("^[ \\t]*ENABLED=yes[ \\t]*$", ufw_config, G_REGEX_MULTILINE, 0);
  if (!authorize)
    {
      if (video)
        start_video_player (self);
      else
        launch_airplay (self);
      return;
    }

  g_autofree char *pid = g_strdup_printf ("%d", getpid ());
  GSubprocessFlags flags = G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE;
  if (video)
    {
      g_autoptr(GUri) url = g_uri_parse (nd_lan_share_get_url (self->airplay_video), G_URI_FLAGS_NONE, NULL);
      g_autofree char *port = g_strdup_printf ("%u", nd_lan_share_get_port (self->airplay_video));
      self->airplay_firewall = g_subprocess_new (flags, NULL, "/usr/bin/pkexec", "--disable-internal-agent",
                                                helper, g_uri_get_host (url), port, pid, NULL);
    }
  else
    self->airplay_firewall = g_subprocess_new (flags, NULL, "/usr/bin/pkexec", "--disable-internal-agent",
                                              helper, self->airplay_target->address, pid, NULL);
  if (!self->airplay_firewall)
    {
      show_error (self, "No se pudo abrir el asistente de AirPlay", "Comprueba la instalación de Emite.");
      return;
    }
  show_status (self, SESSION_CONNECTING, "security-high-symbolic", "Autoriza la conexión AirPlay",
               "Confirma en KDE el acceso temporal de este televisor.");
  g_autoptr(GDataInputStream) input = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->airplay_firewall));
  g_data_input_stream_read_line_async (input, G_PRIORITY_DEFAULT, self->request, airplay_permission_read,
                                       session_child_new (self, self->airplay_firewall));
}

static void update_source_summary (GObject *object, GParamSpec *spec, NdWindow *self);

static void
set_destination (NdWindow *self, GtkListBoxRow *row)
{
  if (self->reconnect_timer && row != self->destination)
    {
      cancel_reconnect (self);
      show_status (self, SESSION_ERROR, "dialog-warning-symbolic", "Destino no disponible",
                   "Selecciona de nuevo el dispositivo.");
    }
  gtk_widget_set_visible (self->browser_option, !row || row != self->invite_destination);
  if (self->destination)
    {
      gtk_widget_remove_css_class (GTK_WIDGET (self->destination), "emite-chosen");
      gtk_accessible_update_state (GTK_ACCESSIBLE (self->destination), GTK_ACCESSIBLE_STATE_SELECTED, FALSE, -1);
    }
  g_set_object (&self->destination, row);
  if (row)
    {
      gtk_widget_add_css_class (GTK_WIDGET (row), "emite-chosen");
      gtk_accessible_update_state (GTK_ACCESSIBLE (row), GTK_ACCESSIBLE_STATE_SELECTED, TRUE, -1);
    }
  gtk_label_set_text (self->destination_label,
    row ? adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row)) : "Elige un destino para continuar");
  update_source_summary (NULL, NULL, self);
  gtk_widget_set_tooltip_text (GTK_WIDGET (self->destination_label),
                               row ? gtk_label_get_text (self->destination_label) : NULL);
  gtk_widget_set_sensitive (GTK_WIDGET (self->begin_button), row != NULL);
  if (self->retry_button)
    {
      gtk_widget_set_visible (self->retry_button, row != NULL);
      if (!row)
        gtk_widget_set_visible (self->compatible_button, FALSE);
    }
}

static gboolean
source_below_fold (NdWindow *self)
{
  GtkWidget *workspace = self->source_workspace;
  GtkWidget *scroll = gtk_widget_get_ancestor (workspace, GTK_TYPE_SCROLLED_WINDOW);
  if (!scroll || !gtk_widget_get_mapped (scroll))
    return FALSE;
  if (!gtk_widget_has_css_class (GTK_WIDGET (self), "emite-compact"))
    return FALSE;
  GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scroll));
  double remaining = gtk_adjustment_get_upper (adjustment) - gtk_adjustment_get_page_size (adjustment)
                     - gtk_adjustment_get_value (adjustment);
  /* Review both choices and the audio setting. On very short displays
   * stop scrolling once the heading reaches the top of the viewport. */
  graphene_point_t origin = GRAPHENE_POINT_INIT (0, 0), point;
  return remaining > 1 && gtk_widget_compute_point (workspace, scroll, &origin, &point) &&
         point.y > 8;
}

static void
update_begin_label (GtkAdjustment *adjustment, NdWindow *self)
{
  const char *label = source_below_fold (self) ? "Revisar fuente" :
    gtk_toggle_button_get_active (self->screen_source) ? "Elegir pantalla" : "Elegir ventana";
  adw_button_content_set_label (self->begin_content, label);
}

static void
review_source (NdWindow *self)
{
  GtkWidget *option = GTK_WIDGET (gtk_toggle_button_get_active (self->screen_source)
                                  ? self->screen_source : self->window_source);
  gtk_widget_grab_focus (option);
  GtkWidget *workspace = self->source_workspace;
  GtkWidget *scroll = gtk_widget_get_ancestor (workspace, GTK_TYPE_SCROLLED_WINDOW);
  graphene_point_t origin = GRAPHENE_POINT_INIT (0, 0), point;
  if (scroll && gtk_widget_compute_point (workspace, scroll, &origin, &point))
    {
      GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scroll));
      gtk_adjustment_set_value (adjustment, gtk_adjustment_get_value (adjustment) + point.y);
    }
}

static void
destination_activated (GtkListBox *list, GtkListBoxRow *row, NdWindow *self)
{
  set_destination (self, row);
  if (gtk_widget_has_css_class (GTK_WIDGET (self), "emite-compact"))
    review_source (self);
}

static void encoders_ready (GObject *owner, GAsyncResult *result, gpointer data);

static void
begin_capture (NdWindow *self, gboolean compatible, gboolean chrome_cast)
{
  if (self->closing || !self->destination || self->selected || self->lan_requested || self->airplay_target)
    return;

  self->on_battery = nd_on_battery ();
  self->effective_profile = nd_power_profile (nd_option (self->options, "profile", 5, ND_PROFILE_DOCENTE),
                                             self->on_battery, nd_option (self->options, "power", 1, 1));
  gst_init (NULL, NULL);
  if (!self->session_panel)
    {
      gtk_stack_add_named (self->stack, make_session_page (self, self->compact), "session");
      g_signal_connect_object (self->metrics, "map", G_CALLBACK (sync_metrics_timer), self, 0);
      g_signal_connect_object (self->metrics, "unmap", G_CALLBACK (sync_metrics_timer), self, 0);
    }

  GObject *destination = G_OBJECT (self->destination);
  NdMetaSink *display = g_object_get_data (destination, "emite-display");
  AirplayTarget *airplay = g_object_get_data (destination, "emite-airplay");
  NdSink *manual = g_object_get_data (destination, "emite-manual-cast");
  if (chrome_cast || self->destination == self->invite_destination)
    self->lan_requested = TRUE;
  else if (display)
    {
      NdSink *sink = nd_meta_sink_get_sink (display);
      if (!sink)
        {
          set_destination (self, NULL);
          return;
        }
      self->selected = g_object_ref (sink);
    }
  else if (airplay)
    {
      self->airplay_target = g_new0 (AirplayTarget, 1);
      self->airplay_target->name = g_strdup (airplay->name);
      self->airplay_target->address = g_strdup (airplay->address);
      self->airplay_target->device_id = g_strdup (airplay->device_id);
      self->airplay_target->port = airplay->port;
      self->airplay_target->live_video = airplay->live_video;
      for (GtkWidget *row = gtk_widget_get_first_child (GTK_WIDGET (self->airplay_list));
           !self->airplay_target->live_video && row; row = gtk_widget_get_next_sibling (row))
        {
          AirplayTarget *known = g_object_get_data (G_OBJECT (row), "emite-airplay");
          if (known && known->port == airplay->port && g_str_equal (known->address, airplay->address))
            self->airplay_target->live_video = known->live_video;
        }
    }
  else if (manual)
    self->selected = g_object_ref (manual);
  else
    return;

  self->projection = nd_projection_card_new ();
  self->audience_privacy = nd_projection_card_new ();
  self->compatible_profile = compatible;
  self->chrome_cast = chrome_cast;
  self->browser_requested = chrome_cast ? self->retry_browser_requested :
    !self->lan_requested && gtk_switch_get_active (self->browser_switch);
  self->capture_output = gtk_toggle_button_get_active (self->screen_source) ?
    XDP_OUTPUT_MONITOR : XDP_OUTPUT_WINDOW;

  const char *transport = chrome_cast ? "Google Cast por Chrome" : "Enlace local";
  if (self->airplay_target)
    transport = self->airplay_target->live_video ? "AirPlay · Vídeo en directo" : "AirPlay";
  else if (self->selected)
    {
      NdSinkProtocol protocol;
      g_object_get (self->selected, "protocol", &protocol, NULL);
      transport = protocol == ND_SINK_PROTOCOL_CC || protocol == ND_SINK_PROTOCOL_DUMMY_CC ?
        "Google Cast" : "Miracast";
    }
  gtk_label_set_text (self->session_target,
    adw_preferences_row_get_title (ADW_PREFERENCES_ROW (self->destination)));
  gtk_label_set_text (self->session_source,
    self->capture_output == XDP_OUTPUT_WINDOW ? "Una ventana" : "Pantalla completa");
  gtk_label_set_text (self->session_protocol, transport);
  self->metrics_started = 0;
  self->airplay_width = self->airplay_height = 0;
  self->airplay_diag_at = self->airplay_sampled = 0;
  for (guint i = 0; i < G_N_ELEMENTS (self->airplay_counters); i++)
    self->airplay_counters[i] = -1;
  self->log = nd_session_log_new ();
  if (self->log)
    {
      ScreenSource config = {0};
      configure_video (self, &config);
      nd_session_log_write (self->log, "INICIO Emite %s | %s | fuente=%s fps_objetivo=%u"
                            " bitrate_objetivo_kbps=%u automático=%d compatible=%d audio=%d invitación=%d",
                            PACKAGE_VERSION, transport, self->capture_output == XDP_OUTPUT_WINDOW ? "ventana" : "pantalla",
                            config.frame_rate, config.bitrate_kbps, config.automatic_bitrate, compatible,
                            gtk_switch_get_active (self->audio), self->browser_requested || (self->lan_requested && !chrome_cast));
      nd_session_log_write (self->log, "RENDIMIENTO perfil=%u", config.profile);
      self->log_timer = g_timeout_add_seconds (5, sample_log, self);
    }
  else
    adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo crear el registro de emisión"));

  GInetAddress *manual_address = g_object_get_data (destination, "emite-manual-ip");
  if (manual_address && !local_interface_for (manual_address))
    {
      show_error (self, "El dispositivo ya no está en la red local",
                  "Comprueba la conexión y añade de nuevo la dirección que muestra el dispositivo.");
      return;
    }

  self->request = g_cancellable_new ();
  if (self->lan_requested && !self->chrome_cast)
    {
      encoders_ready (G_OBJECT (self), NULL, NULL);
      return;
    }
  show_status (self, SESSION_CONNECTING, "emite-display-symbolic", "Preparando el codificador",
               "Comprobando la aceleración de vídeo…");
  nd_encoder_scan_async (G_OBJECT (self), g_str_equal (transport, "Miracast"),
                         nd_encoder_probe_cancellable, self->request, encoders_ready);
}

static void
encoders_ready (GObject *owner, GAsyncResult *result, gpointer data)
{
  NdWindow *self = ND_WINDOW (owner);
  if (self->closing || (result && (self->request != g_task_get_cancellable (G_TASK (result)) ||
                                  !nd_encoder_scan_finish (result))))
    return;
  if (!self->airplay_target || self->airplay_target->live_video)
    self->video_stats = nd_video_stats_new ();
  if (self->test_mode && !self->airplay_target)
    {
      ScreenSource *source = g_atomic_rc_box_new0 (ScreenSource);
      source->fd = -1;
      source->synthetic = TRUE;
      source->stats = nd_video_stats_ref (self->video_stats);
      start_selected_stream (self, source);
      screen_source_unref (source);
      return;
    }

  if (!self->portal)
    {
      g_autoptr(GError) error = NULL;
      self->portal = xdp_portal_initable_new (&error);
      if (!self->portal)
        {
          g_debug ("Error del portal: %s", error->message);
          show_error (self, "El selector de pantalla no está disponible",
                      "Comprueba que el portal de captura de tu escritorio está activo.");
          return;
        }
    }

  CaptureRequest *request = g_new (CaptureRequest, 1);
  request->window = g_object_ref (self);
  request->cancellable = g_object_ref (self->request);
  show_status (self, SESSION_CONNECTING, "screen-shared-symbolic", "Confirma la captura en KDE",
               self->capture_output == XDP_OUTPUT_WINDOW ?
                 "Selecciona la ventana que quieres compartir." :
                 "Selecciona la pantalla que quieres compartir.");
  xdp_portal_create_screencast_session (self->portal, self->capture_output,
                                       XDP_SCREENCAST_FLAG_NONE, XDP_CURSOR_MODE_EMBEDDED,
                                       XDP_PERSIST_MODE_NONE, NULL, self->request,
                                       session_created, request);
}

static void
begin_clicked (GtkButton *button, NdWindow *self)
{
  if (source_below_fold (self))
    {
      review_source (self);
      if (self->test_mode)
        g_print ("Reviewed source before capture\n");
      return;
    }
  if (self->test_mode)
    g_print ("Confirmed source for capture: %s\n",
             gtk_toggle_button_get_active (self->screen_source) ? "screen" : "window");
  self->retried = FALSE;
  begin_capture (self, FALSE, FALSE);
}

static void
retry_clicked (GtkButton *button, NdWindow *self)
{
  self->retried = FALSE;
  begin_capture (self, self->retry_compatible, FALSE);
}

static void
compatible_clicked (GtkButton *button, NdWindow *self)
{
  begin_capture (self, TRUE, FALSE);
}

static void
chrome_retry_clicked (GtkButton *button, NdWindow *self)
{
  begin_capture (self, FALSE, TRUE);
}

static void
link_fallback_clicked (GtkButton *button, NdWindow *self)
{
  session_button_clicked (NULL, self);
  set_destination (self, self->invite_destination);
  gtk_widget_grab_focus (GTK_WIDGET (self->begin_button));
}

static void
sync_protocol (NdSink *sink, GParamSpec *spec, AdwActionRow *row)
{
  NdSinkProtocol protocol;
  g_object_get (sink, "protocol", &protocol, NULL);
  const char *description = "Pantalla inalámbrica";

  switch (protocol)
    {
    case ND_SINK_PROTOCOL_WFD_P2P: description = "Miracast · Wi-Fi Direct"; break;
    case ND_SINK_PROTOCOL_WFD_MICE: description = "Miracast · Red local"; break;
    case ND_SINK_PROTOCOL_CC: description = "Google Cast · Red local"; break;
    case ND_SINK_PROTOCOL_DUMMY_WFD_P2P: description = "Miracast · Prueba local"; break;
    case ND_SINK_PROTOCOL_DUMMY_CC: description = "Google Cast · Prueba local"; break;
    default: break;
    }
  adw_action_row_set_subtitle (row, description);
}

static GtkWidget *
action_row (const char *title, const char *subtitle, const char *icon)
{
  GtkWidget *row = adw_action_row_new ();
  AdwActionRow *action = ADW_ACTION_ROW (row);
  adw_preferences_row_set_use_markup (ADW_PREFERENCES_ROW (row), FALSE);
  if (title)
    adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  if (subtitle)
    adw_action_row_set_subtitle (action, subtitle);
  GtkWidget *symbol = gtk_image_new_from_icon_name (icon);
  gtk_widget_add_css_class (symbol, "emite-row-icon");
  gtk_widget_set_valign (symbol, GTK_ALIGN_CENTER);
  gtk_image_set_pixel_size (GTK_IMAGE (symbol), 18);
  adw_action_row_add_prefix (action, symbol);
  GtkWidget *arrow = gtk_image_new_from_icon_name ("go-next-symbolic");
  adw_action_row_add_suffix (action, arrow);
  g_object_set_data (G_OBJECT (row), "emite-arrow", arrow);
  gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (row), TRUE);
  return row;
}

static void
favorite_toggled (GtkToggleButton *button, NdWindow *self)
{
  gboolean enabled = gtk_toggle_button_get_active (button);
  gtk_button_set_icon_name (GTK_BUTTON (button), enabled ? "starred-symbolic" : "non-starred-symbolic");
  gtk_widget_set_tooltip_text (GTK_WIDGET (button), enabled ? "Quitar de favoritos" : "Marcar como favorito");
  const char *id = g_object_get_data (G_OBJECT (button), "favorite-key");
  if (!self->closing && nd_is_favorite (self->options, id) != enabled)
    {
      nd_favorite_set (self->options, id, enabled);
      save_options (self);
    }
}

static void
attach_favorite (NdWindow *self, GtkWidget *row, const char *kind, const char *identity)
{
  GtkWidget *arrow = g_object_get_data (G_OBJECT (row), "emite-arrow");
  if (!arrow)
    return;
  g_object_set_data (G_OBJECT (row), "emite-arrow", NULL);
  adw_action_row_remove (ADW_ACTION_ROW (row), arrow);
  GtkWidget *star = gtk_toggle_button_new ();
  gtk_widget_set_valign (star, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (star, "flat");
  const char *title = adw_preferences_row_get_title (ADW_PREFERENCES_ROW (row));
  char *id = g_strdup_printf ("%s:%s", kind, identity && *identity ? identity : (title ? title : ""));
  g_object_set_data_full (G_OBJECT (star), "favorite-key", id, g_free);
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (star), nd_is_favorite (self->options, id));
  favorite_toggled (GTK_TOGGLE_BUTTON (star), self);
  g_signal_connect_object (star, "toggled", G_CALLBACK (favorite_toggled), self, 0);
  adw_action_row_add_suffix (ADW_ACTION_ROW (row), star);
}

static GtkWidget *
make_display_row (gpointer item, gpointer data)
{
  GtkWidget *row = action_row (NULL, NULL, "emite-display-symbolic");
  g_object_set_data_full (G_OBJECT (row), "emite-display", g_object_ref (item), g_object_unref);
  g_object_bind_property (item, "display-name", row, "title", G_BINDING_SYNC_CREATE);
  g_signal_connect_object (item, "notify::protocol", G_CALLBACK (sync_protocol), row, 0);
  sync_protocol (item, NULL, ADW_ACTION_ROW (row));
  g_autoptr(GPtrArray) matches = NULL;
  g_object_get (item, "matches", &matches, NULL);
  attach_favorite (data, row, "display", matches && matches->len ? g_ptr_array_index (matches, 0) : NULL);
  return row;
}

static void
update_discovery (NdWindow *self)
{
  if (self->closing)
    return;
  if (self->destination && !gtk_widget_get_parent (GTK_WIDGET (self->destination)))
    set_destination (self, NULL);
  gboolean has_displays = g_list_model_get_n_items (G_LIST_MODEL (self->displays)) > 0;
  gboolean has_airplay = gtk_widget_get_first_child (GTK_WIDGET (self->airplay_list)) != NULL;
  gboolean has_manual = gtk_widget_get_first_child (GTK_WIDGET (self->manual_list)) != NULL;
  gtk_widget_set_visible (self->empty, !has_displays && !has_airplay && !has_manual);
  gtk_widget_set_visible (GTK_WIDGET (self->list), has_displays);
  gtk_widget_set_visible (GTK_WIDGET (self->airplay_list), has_airplay);
}


static gboolean
airplay_txt_equals (AvahiStringList *txt, const char *key, const char *expected)
{
  AvahiStringList *item = avahi_string_list_find (txt, key);
  char *value = NULL;
  size_t len = 0;
  gboolean matches = item && avahi_string_list_get_pair (item, NULL, &value, &len) == 0 &&
                     len == strlen (expected) && !g_ascii_strncasecmp (value, expected, len);
  avahi_free (value);
  return matches;
}

static void
airplay_resolved (GaServiceResolver *resolver, AvahiIfIndex iface, GaProtocol protocol,
                  const char *name, const char *type, const char *domain, const char *hostname,
                  AvahiAddress *address, gint port, AvahiStringList *txt, GaLookupResultFlags flags,
                  NdWindow *self)
{
  char ip[AVAHI_ADDRESS_STR_MAX];
  if (address->proto != AVAHI_PROTO_INET || !port ||
      !avahi_address_snprint (ip, sizeof ip, address))
    return;

  AirplayTarget *target = g_new0 (AirplayTarget, 1);
  target->name = g_utf8_make_valid (name, -1);
  target->address = g_strdup (ip);
  target->port = port;
  target->live_video = airplay_txt_equals (txt, "model", "AppleTV3,2") &&
                       airplay_txt_equals (txt, "srcvers", "220.68") &&
                       airplay_txt_equals (txt, "features", "0x527FFFF7,0xE");
  AvahiStringList *item = avahi_string_list_find (txt, "deviceid");
  char *value = NULL;
  size_t size = 0;
  if (item && avahi_string_list_get_pair (item, NULL, &value, &size) == 0 &&
      size == 17 && g_regex_match_simple ("^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$", value, 0, 0))
    target->device_id = g_ascii_strup (value, -1);
  avahi_free (value);

  GtkWidget *row = g_object_get_data (G_OBJECT (resolver), "emite-airplay-row");
  if (!row)
    {
      row = action_row (target->name, "AirPlay · Red local", "emite-display-symbolic");
      g_object_set_data (G_OBJECT (resolver), "emite-airplay-row", row);
      attach_favorite (self, row, "airplay", target->device_id);
      gtk_list_box_append (self->airplay_list, row);
    }
  g_object_set_data_full (G_OBJECT (row), "emite-airplay", target, (GDestroyNotify) airplay_target_free);
  update_discovery (self);
}

static char *
airplay_service_key (AvahiIfIndex iface, const char *name, const char *domain)
{
  return g_strdup_printf ("%d:%s:%s", iface, domain, name);
}

static void
airplay_added (GaServiceBrowser *browser, AvahiIfIndex iface, GaProtocol protocol,
               const char *name, const char *type, const char *domain, GaLookupResultFlags flags,
               NdWindow *self)
{
  g_autofree char *key = airplay_service_key (iface, name, domain);
  if (g_hash_table_contains (self->airplay_resolvers, key))
    return;
  GaServiceResolver *resolver = ga_service_resolver_new (iface, protocol, name, type, domain,
                                                         AVAHI_PROTO_INET, GA_LOOKUP_NO_FLAGS);
  g_signal_connect_object (resolver, "found", G_CALLBACK (airplay_resolved), self, 0);
  g_autoptr(GError) error = NULL;
  if (ga_service_resolver_attach (resolver, self->avahi, &error))
    g_hash_table_insert (self->airplay_resolvers, g_steal_pointer (&key), resolver);
  else
    {
      g_debug ("AirPlay mDNS: %s", error->message);
      g_object_unref (resolver);
    }
}

static void
airplay_removed (GaServiceBrowser *browser, AvahiIfIndex iface, GaProtocol protocol,
                 const char *name, const char *type, const char *domain, GaLookupResultFlags flags,
                 NdWindow *self)
{
  g_autofree char *key = airplay_service_key (iface, name, domain);
  GaServiceResolver *resolver = g_hash_table_lookup (self->airplay_resolvers, key);
  if (!resolver)
    return;
  GtkWidget *row = g_object_get_data (G_OBJECT (resolver), "emite-airplay-row");
  if (row)
    gtk_list_box_remove (self->airplay_list, row);
  g_hash_table_remove (self->airplay_resolvers, key);
  update_discovery (self);
}

static void
init_airplay_discovery (NdWindow *self)
{
  g_autofree char *binary = g_file_read_link ("/proc/self/exe", NULL);
  if (!binary)
    return;
  g_autofree char *bin_dir = g_path_get_dirname (binary);
  g_autofree char *prefix = g_path_get_dirname (bin_dir);
  self->cast_helper = g_build_filename (prefix, "lib", "emite", "cast-tab", NULL);
  self->airplay_motor = g_build_filename (prefix, "lib", "emite", "doubletake", NULL);
  if (!g_file_test (self->airplay_motor, G_FILE_TEST_IS_EXECUTABLE))
    return;
  self->airplay_resolvers = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  self->airplay_browser = ga_service_browser_new_full (AVAHI_IF_UNSPEC, AVAHI_PROTO_INET,
                                                       "_airplay._tcp", NULL, GA_LOOKUP_NO_FLAGS);
  g_signal_connect_object (self->airplay_browser, "new-service", G_CALLBACK (airplay_added), self, 0);
  g_signal_connect_object (self->airplay_browser, "removed-service", G_CALLBACK (airplay_removed), self, 0);
  g_autoptr(GError) error = NULL;
  if (!ga_service_browser_attach (self->airplay_browser, self->avahi, &error))
    {
      g_debug ("AirPlay mDNS: %s", error->message);
      g_clear_object (&self->airplay_browser);
    }
}

static void
displays_changed (GListModel *model, guint position, guint removed,
                  guint added, NdWindow *self)
{
  update_discovery (self);
}

static void
init_discovery (NdWindow *self)
{
  self->provider = nd_meta_provider_new ();
  self->displays = nd_sink_list_model_new (ND_PROVIDER (self->provider));
  gtk_list_box_bind_model (self->list, G_LIST_MODEL (self->displays), make_display_row, self, NULL);
  g_signal_connect_object (self->displays, "items-changed", G_CALLBACK (displays_changed), self, 0);
  update_discovery (self);

  if (self->test_mode)
    {
      g_autoptr(NdDummyProvider) test = nd_dummy_provider_new ();
      nd_meta_provider_add_provider (self->provider, ND_PROVIDER (test));
      return;
    }

  self->registry = nd_nm_device_registry_new (self->provider);
  self->avahi = ga_client_new (GA_CLIENT_FLAG_NO_FLAGS);
  g_autoptr(GError) error = NULL;
  if (!ga_client_start (self->avahi, &error))
    {
      gtk_widget_set_visible (self->network_help, TRUE);
      g_debug ("Avahi: %s", error ? error->message : "sin servicio");
      return;
    }
  g_autoptr(NdWFDMiceProvider) mice = nd_wfd_mice_provider_new (self->avahi);
  g_autoptr(NdCCProvider) cast = nd_cc_provider_new (self->avahi);
  if (nd_wfd_mice_provider_browse (mice, NULL))
    nd_meta_provider_add_provider (self->provider, ND_PROVIDER (mice));
  if (nd_cc_provider_browse (cast, NULL))
    nd_meta_provider_add_provider (self->provider, ND_PROVIDER (cast));
  else
    gtk_widget_set_visible (self->network_help, TRUE);
  init_airplay_discovery (self);
}

static GtkWidget *
left_label (const char *text, const char *style)
{
  GtkWidget *label = gtk_label_new (text);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_add_css_class (label, style);
  return label;
}

static GtkWidget *
page_content (GtkWidget **content)
{
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_widget_set_vexpand (scroll, TRUE);
  GtkWidget *clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 900);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), clamp);
  *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 24);
  gtk_widget_add_css_class (*content, "emite-page");
  adw_clamp_set_child (ADW_CLAMP (clamp), *content);
  return scroll;
}

static void
stack_columns_when_narrow (AdwBreakpoint *breakpoint, GtkWidget *columns, GtkWidget *sidebar)
{
  adw_breakpoint_add_setters (breakpoint,
    G_OBJECT (columns), "orientation", GTK_ORIENTATION_VERTICAL,
    G_OBJECT (sidebar), "width-request", -1,
    NULL);
}

static GtkListBox *
destination_list (NdWindow *self)
{
  GtkListBox *list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_list_box_set_selection_mode (list, GTK_SELECTION_NONE);
  gtk_widget_add_css_class (GTK_WIDGET (list), "emite-list");
  g_signal_connect (list, "row-activated", G_CALLBACK (destination_activated), self);
  return list;
}

static guint
local_interface_for (GInetAddress *address)
{
  struct ifaddrs *interfaces = NULL;
  if (getifaddrs (&interfaces) != 0)
    return 0;

  in_addr_t peer;
  memcpy (&peer, g_inet_address_to_bytes (address), sizeof peer);
  guint iface = 0;
  for (struct ifaddrs *it = interfaces; it; it = it->ifa_next)
    {
      if (!it->ifa_addr || !it->ifa_netmask || it->ifa_addr->sa_family != AF_INET ||
          !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK))
        continue;
      in_addr_t local = ((struct sockaddr_in *) it->ifa_addr)->sin_addr.s_addr;
      in_addr_t mask = ((struct sockaddr_in *) it->ifa_netmask)->sin_addr.s_addr;
      if (peer == local)
        {
          iface = 0;
          break;
        }
      if (iface || !mask || (peer & mask) != (local & mask))
        continue;
      if ((it->ifa_flags & IFF_BROADCAST) &&
          (peer == (local & mask) || peer == (local | ~mask)))
        continue;
      iface = if_nametoindex (it->ifa_name);
    }
  freeifaddrs (interfaces);
  return iface;
}

static GInetAddress *
manual_endpoint (const char *text, guint *ifindex, guint16 *port, GError **error)
{
  g_autofree char *input = g_strdup (text);
  g_strstrip (input);
  char *separator = strchr (input, ':');
  guint64 requested_port = 0;
  if (separator)
    {
      *separator++ = '\0';
      if (!g_ascii_string_to_unsigned (separator, 10, 1, G_MAXUINT16, &requested_port, NULL))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "El puerto debe estar entre 1 y 65535.");
          return NULL;
        }
    }
  g_autoptr(GInetAddress) address = g_inet_address_new_from_string (input);
  if (!address || g_inet_address_get_family (address) != G_SOCKET_FAMILY_IPV4 ||
      g_inet_address_get_is_loopback (address) || g_inet_address_get_is_any (address) ||
      g_inet_address_get_is_multicast (address))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Introduce la dirección IPv4 del dispositivo.");
      return NULL;
    }

  *ifindex = local_interface_for (address);
  if (!*ifindex)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_HOST_UNREACHABLE,
                           "Esa dirección no pertenece a una red local IPv4 de este equipo.");
      return NULL;
    }
  *port = requested_port;
  return g_steal_pointer (&address);
}

static void
manual_address_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  GtkLabel *hint = g_object_get_data (G_OBJECT (dialog), "emite-manual-hint");
  const char *text = gtk_editable_get_text (entry);
  guint ifindex;
  guint16 port;
  g_autoptr(GError) error = NULL;
  g_autoptr(GInetAddress) address = *text ? manual_endpoint (text, &ifindex, &port, &error) : NULL;
  adw_alert_dialog_set_response_enabled (dialog, "add", address != NULL);
  gtk_label_set_text (hint, error ? error->message : "Encuentra la IP en los ajustes de red del dispositivo.");
}

static void
manual_dialog_response (AdwAlertDialog *dialog, const char *response, NdWindow *self)
{
  if (!g_str_equal (response, "add") || self->closing)
    return;
  GtkEditable *entry = g_object_get_data (G_OBJECT (dialog), "emite-manual-address");
  GtkDropDown *protocol = g_object_get_data (G_OBJECT (dialog), "emite-manual-protocol");
  guint ifindex;
  guint16 port;
  g_autoptr(GInetAddress) address = manual_endpoint (gtk_editable_get_text (entry), &ifindex, &port, NULL);
  if (!address)
    {
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("La dirección ya no está en la red local."));
      return;
    }
  gboolean is_airplay = gtk_drop_down_get_selected (protocol) == 1;
  if (!port)
    port = is_airplay ? 7000 : 8009;
  g_autofree char *ip = g_inet_address_to_string (address);
  g_autofree char *title = g_strdup_printf ("%s:%u", ip, port);
  GtkWidget *row = action_row (title, is_airplay ? "AirPlay · Dirección manual" : "Google Cast · Dirección manual",
                               "emite-display-symbolic");
  g_object_set_data_full (G_OBJECT (row), "emite-manual-ip", g_object_ref (address), g_object_unref);
  if (is_airplay)
    {
      AirplayTarget *target = g_new0 (AirplayTarget, 1);
      target->name = g_strdup (title);
      target->address = g_strdup (ip);
      target->port = port;
      g_object_set_data_full (G_OBJECT (row), "emite-airplay", target, (GDestroyNotify) airplay_target_free);
    }
  else
    {
      g_autoptr(GSocketClient) client = g_socket_client_new ();
      NdCCSink *sink = nd_cc_sink_new_full (client, title, ip, title, ifindex, port);
      g_object_set_data_full (G_OBJECT (row), "emite-manual-cast", sink, g_object_unref);
    }
  GtkWidget *previous = gtk_widget_get_first_child (GTK_WIDGET (self->manual_list));
  if (previous)
    gtk_list_box_remove (self->manual_list, previous);
  attach_favorite (self, row, is_airplay ? "airplay-ip" : "cast-ip", title);
  gtk_list_box_append (self->manual_list, row);
  gtk_widget_set_visible (GTK_WIDGET (self->manual_list), TRUE);
  set_destination (self, GTK_LIST_BOX_ROW (row));
  update_discovery (self);
}

static void
open_manual_dialog (GtkButton *button, NdWindow *self)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new ("Añadir dispositivo por IP",
    "Usa esta opción si tu televisor admite Google Cast o AirPlay y no aparece en la lista."));
  adw_alert_dialog_add_responses (dialog, "cancel", "Cancelar", "add", "Añadir destino", NULL);
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_default_response (dialog, "add");
  adw_alert_dialog_set_response_appearance (dialog, "add", ADW_RESPONSE_SUGGESTED);
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_box_append (GTK_BOX (body), left_label ("Protocolo", "heading"));
  const char *protocols[] = { "Google Cast", "AirPlay", NULL };
  GtkWidget *protocol = gtk_drop_down_new_from_strings (protocols);
  gtk_accessible_update_property (GTK_ACCESSIBLE (protocol), GTK_ACCESSIBLE_PROPERTY_LABEL, "Protocolo", -1);
  gtk_box_append (GTK_BOX (body), protocol);
  gtk_box_append (GTK_BOX (body), left_label ("Dirección IP y puerto opcional", "heading"));
  GtkWidget *entry = gtk_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (entry), "192.168.1.40");
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  gtk_entry_set_max_length (GTK_ENTRY (entry), 32);
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  "Dirección IP y puerto opcional", -1);
  gtk_box_append (GTK_BOX (body), entry);
  GtkWidget *hint = left_label ("", "dim-label");
  gtk_box_append (GTK_BOX (body), hint);
  g_object_set_data (G_OBJECT (dialog), "emite-manual-address", entry);
  g_object_set_data (G_OBJECT (dialog), "emite-manual-protocol", protocol);
  g_object_set_data (G_OBJECT (dialog), "emite-manual-hint", hint);
  adw_alert_dialog_set_extra_child (dialog, body);
  manual_address_changed (GTK_EDITABLE (entry), dialog);
  g_signal_connect_object (entry, "changed", G_CALLBACK (manual_address_changed), dialog, 0);
  g_signal_connect_object (dialog, "response", G_CALLBACK (manual_dialog_response), self, 0);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (self));
}

static GtkWidget *
step_heading (const char *number, const char *title)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 10);
  GtkWidget *badge = gtk_label_new (number);
  gtk_widget_add_css_class (badge, "emite-step");
  gtk_widget_set_valign (badge, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (box), badge);
  gtk_box_append (GTK_BOX (box), left_label (title, "emite-heading"));
  return box;
}

static GtkWidget *
make_destination_sidebar (NdWindow *self)
{
  GtkWidget *sidebar = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_size_request (sidebar, 270, -1);
  gtk_widget_add_css_class (sidebar, "emite-sidebar");
  gtk_box_append (GTK_BOX (sidebar), step_heading ("1", "Destino"));

  GtkListBox *link = destination_list (self);
  self->invite_destination = GTK_LIST_BOX_ROW (
    action_row ("Compartir por enlace", "Código QR para la red local", "emite-link-symbolic"));
  gtk_list_box_append (link, GTK_WIDGET (self->invite_destination));
  gtk_box_append (GTK_BOX (sidebar), GTK_WIDGET (link));
  gtk_box_append (GTK_BOX (sidebar), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL));

  GtkWidget *nearby = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_box_append (GTK_BOX (nearby), left_label ("Dispositivos cercanos", "emite-section-title"));
  self->list = destination_list (self);
  self->airplay_list = destination_list (self);
  self->manual_list = destination_list (self);
  gtk_widget_set_visible (GTK_WIDGET (self->manual_list), FALSE);
  gtk_box_append (GTK_BOX (nearby), GTK_WIDGET (self->list));
  gtk_box_append (GTK_BOX (nearby), GTK_WIDGET (self->airplay_list));
  gtk_box_append (GTK_BOX (nearby), GTK_WIDGET (self->manual_list));

  self->empty = gtk_box_new (GTK_ORIENTATION_VERTICAL, 7);
  gtk_widget_add_css_class (self->empty, "emite-empty");
  GtkWidget *heading = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *spinner = gtk_spinner_new ();
  gtk_spinner_start (GTK_SPINNER (spinner));
  gtk_box_append (GTK_BOX (heading), spinner);
  gtk_box_append (GTK_BOX (heading), left_label ("Buscando pantallas", "heading"));
  gtk_box_append (GTK_BOX (self->empty), heading);
  gtk_box_append (GTK_BOX (self->empty), left_label (
    "Activa la recepción en el televisor y comprueba que esté en la misma red.", "emite-muted"));
  gtk_box_append (GTK_BOX (nearby), self->empty);
  GtkWidget *manual = gtk_button_new_with_label ("Añadir por IP");
  gtk_widget_add_css_class (manual, "flat");
  gtk_widget_set_halign (manual, GTK_ALIGN_START);
  g_signal_connect (manual, "clicked", G_CALLBACK (open_manual_dialog), self);
  gtk_box_append (GTK_BOX (nearby), manual);
  gtk_box_append (GTK_BOX (sidebar), nearby);

  self->network_help = left_label ("Inicia avahi-daemon para detectar equipos de la red local.", "emite-muted");
  gtk_widget_set_visible (self->network_help, FALSE);
  gtk_box_append (GTK_BOX (sidebar), self->network_help);
  return sidebar;
}

static GtkToggleButton *
make_source_option (const char *title, const char *description, const char *icon)
{
  GtkToggleButton *option = GTK_TOGGLE_BUTTON (gtk_toggle_button_new ());
  gtk_accessible_update_property (GTK_ACCESSIBLE (option),
                                  GTK_ACCESSIBLE_PROPERTY_LABEL, title,
                                  GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, description, -1);
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *symbol = gtk_image_new_from_icon_name (icon);
  gtk_image_set_pixel_size (GTK_IMAGE (symbol), 22);
  gtk_widget_add_css_class (symbol, "emite-source-icon");
  gtk_box_append (GTK_BOX (row), symbol);

  GtkWidget *labels = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  gtk_widget_set_hexpand (labels, TRUE);
  gtk_widget_set_valign (labels, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (labels), left_label (title, "emite-target"));
  gtk_box_append (GTK_BOX (labels), left_label (description, "emite-muted"));
  gtk_box_append (GTK_BOX (row), labels);

  GtkWidget *check = gtk_label_new ("✓");
  gtk_widget_add_css_class (check, "emite-source-check");
  gtk_box_append (GTK_BOX (row), check);
  gtk_button_set_child (GTK_BUTTON (option), row);
  return option;
}

static GtkWidget *
sharing_option (GtkSwitch **toggle, const char *title, const char *subtitle, const char *icon)
{
  GtkWidget *list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (list, "boxed-list");
  gtk_widget_add_css_class (list, "emite-students");
  AdwActionRow *row = ADW_ACTION_ROW (adw_action_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  adw_action_row_set_subtitle (row, subtitle);
  adw_action_row_add_prefix (row, gtk_image_new_from_icon_name (icon));
  *toggle = GTK_SWITCH (gtk_switch_new ());
  gtk_widget_set_valign (GTK_WIDGET (*toggle), GTK_ALIGN_CENTER);
  gtk_accessible_update_property (GTK_ACCESSIBLE (*toggle), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
  adw_action_row_add_suffix (row, GTK_WIDGET (*toggle));
  adw_action_row_set_activatable_widget (row, GTK_WIDGET (*toggle));
  gtk_list_box_append (GTK_LIST_BOX (list), GTK_WIDGET (row));
  return list;
}

static GtkWidget *
student_option (GtkSwitch **toggle)
{
  return sharing_option (toggle, "Acceso para el alumnado",
                         "Por QR, enlace o código de 4 cifras", "system-users-symbolic");
}

static void
update_source_summary (GObject *object, GParamSpec *spec, NdWindow *self)
{
  const char *source = gtk_toggle_button_get_active (self->screen_source) ? "Pantalla completa" : "Una ventana";
  const char *audio = gtk_switch_get_active (self->audio) ? "Con audio" : "Sin audio";
  gboolean invite = self->destination != self->invite_destination && gtk_switch_get_active (self->browser_switch);
  g_autofree char *summary = g_strdup_printf ("%s · %s%s", source, audio, invite ? " · Acceso por QR" : "");
  gtk_label_set_text (self->source_summary, summary);
  update_begin_label (NULL, self);
}

static void
live_invitation_changed (GtkSwitch *toggle, GParamSpec *spec, NdWindow *self)
{
  gboolean enabled = gtk_switch_get_active (toggle);
  if (self->closing || self->browser_requested == enabled || !nd_sharing1_get_active (self->sharing))
    return;
  self->browser_requested = enabled;
  nd_session_log_write (self->log, "ENLACE acceso %s", enabled ? "solicitado" : "cerrado");
  if (enabled)
    start_browser_share (self);
  else
    stop_lan_share (self);
  refresh_controls (self);
}

static GtkWidget *
make_source_workspace (NdWindow *self)
{
  GtkWidget *workspace = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_add_css_class (workspace, "emite-workspace");
  gtk_widget_set_hexpand (workspace, TRUE);
  gtk_box_append (GTK_BOX (workspace), step_heading ("2", "Qué compartir"));

  GtkWidget *source_kind = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_box_set_homogeneous (GTK_BOX (source_kind), TRUE);
  gtk_widget_add_css_class (source_kind, "emite-source-kind");
  GtkToggleButton *window = make_source_option ("Una ventana", "Las demás ventanas quedan fuera",
                                                "emite-window-symbolic");
  self->screen_source = make_source_option ("Pantalla completa", "Incluye las notificaciones",
                                            "emite-display-symbolic");
  self->window_source = window;
  gtk_toggle_button_set_group (self->screen_source, window);
  gtk_toggle_button_set_active (window, TRUE);
  gtk_box_append (GTK_BOX (source_kind), GTK_WIDGET (window));
  gtk_box_append (GTK_BOX (source_kind), GTK_WIDGET (self->screen_source));
  gtk_box_append (GTK_BOX (workspace), source_kind);

  gtk_box_append (GTK_BOX (workspace), sharing_option (&self->audio, "Audio del sistema",
                  "Incluye el sonido de todas las aplicaciones", "audio-volume-high-symbolic"));

  self->browser_option = student_option (&self->browser_switch);
  gtk_box_append (GTK_BOX (workspace), self->browser_option);

  return workspace;
}

static GtkWidget *
make_start_panel (NdWindow *self, AdwBreakpoint *compact)
{
  GtkWidget *footer = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_add_css_class (footer, "emite-footer");
  GtkWidget *clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 900);
  gtk_box_append (GTK_BOX (footer), clamp);
  GtkWidget *actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  adw_clamp_set_child (ADW_CLAMP (clamp), actions);
  gtk_widget_add_css_class (actions, "emite-start-panel");
  adw_breakpoint_add_setters (compact, G_OBJECT (actions), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  GtkWidget *target = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
  gtk_widget_set_valign (target, GTK_ALIGN_CENTER);
  self->destination_label = GTK_LABEL (left_label ("Elige un destino para continuar", "emite-target"));
  gtk_label_set_wrap (self->destination_label, FALSE);
  gtk_widget_set_hexpand (GTK_WIDGET (self->destination_label), TRUE);
  gtk_label_set_ellipsize (self->destination_label, PANGO_ELLIPSIZE_END);
  gtk_box_append (GTK_BOX (target), GTK_WIDGET (self->destination_label));
  self->source_summary = GTK_LABEL (left_label ("", "emite-muted"));
  gtk_box_append (GTK_BOX (target), GTK_WIDGET (self->source_summary));
  g_signal_connect_object (self->screen_source, "notify::active", G_CALLBACK (update_source_summary), self, 0);
  g_signal_connect_object (self->audio, "notify::active", G_CALLBACK (update_source_summary), self, 0);
  g_signal_connect_object (self->browser_switch, "notify::active", G_CALLBACK (update_source_summary), self, 0);
  gtk_box_append (GTK_BOX (actions), target);
  self->begin_button = GTK_BUTTON (gtk_button_new ());
  AdwButtonContent *begin_content = ADW_BUTTON_CONTENT (adw_button_content_new ());
  self->begin_content = begin_content;
  adw_button_content_set_icon_name (begin_content, "go-next-symbolic");
  update_source_summary (NULL, NULL, self);
  gtk_button_set_child (self->begin_button, GTK_WIDGET (begin_content));
  gtk_widget_add_css_class (GTK_WIDGET (self->begin_button), "emite-primary");
  gtk_widget_set_sensitive (GTK_WIDGET (self->begin_button), FALSE);
  gtk_box_append (GTK_BOX (actions), GTK_WIDGET (self->begin_button));
  g_signal_connect (self->begin_button, "clicked", G_CALLBACK (begin_clicked), self);
  return footer;
}

static GtkWidget *
make_discovery_page (NdWindow *self, AdwBreakpoint *compact)
{
  GtkWidget *content;
  GtkWidget *scroll = page_content (&content);
  GtkWidget *columns = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *sidebar = make_destination_sidebar (self);
  gtk_box_append (GTK_BOX (columns), sidebar);
  self->source_workspace = make_source_workspace (self);
  gtk_box_append (GTK_BOX (columns), self->source_workspace);
  stack_columns_when_narrow (compact, columns, sidebar);
  gtk_box_append (GTK_BOX (content), columns);
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_append (GTK_BOX (page), scroll);
  gtk_box_append (GTK_BOX (page), make_start_panel (self, compact));
  set_destination (self, self->invite_destination);
  GtkAdjustment *adjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (scroll));
  g_signal_connect_object (adjustment, "changed", G_CALLBACK (update_begin_label), self, 0);
  g_signal_connect_object (adjustment, "value-changed", G_CALLBACK (update_begin_label), self, 0);
  return page;
}

static void
logs_opened (GObject *object, GAsyncResult *result, gpointer data)
{
  g_autoptr(NdWindow) self = data;
  if (!gtk_file_launcher_launch_finish (GTK_FILE_LAUNCHER (object), result, NULL) && !self->closing)
    adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo abrir la carpeta de registros"));
}

static void
open_logs (AdwActionRow *row, NdWindow *self)
{
  g_autofree char *path = nd_session_log_directory ();
  if (g_mkdir_with_parents (path, 0700) < 0)
    {
      adw_toast_overlay_add_toast (self->toasts, adw_toast_new ("No se pudo acceder a los registros"));
      return;
    }
  g_autoptr(GFile) file = g_file_new_for_path (path);
  g_autoptr(GtkFileLauncher) launcher = gtk_file_launcher_new (file);
  gtk_file_launcher_launch (launcher, GTK_WINDOW (self), NULL, logs_opened, g_object_ref (self));
}

static void
profile_changed (AdwComboRow *row, GParamSpec *spec, NdWindow *self)
{
  static const char * const descriptions[] = {
    "Elige la calidad y los fotogramas por segundo.",
    "Unos 15 fps si el receptor lo permite. Para documentos y diapositivas.",
    "Hasta 30 fps. Reduce los fotogramas repetidos al mostrar contenido estático.",
    "Hasta 30 fps con calidad automática.",
    "Hasta 60 fps para vídeo y movimiento continuo.",
    "Hasta 60 fps. Prioriza la imagen más reciente si hay retraso."
  };
  guint i = adw_combo_row_get_selected (row);
  if (i >= G_N_ELEMENTS (descriptions))
    return;
  adw_action_row_set_subtitle (ADW_ACTION_ROW (row), descriptions[i]);
  gtk_widget_set_visible (GTK_WIDGET (self->video_quality), i == ND_PROFILE_CUSTOM);
  gtk_widget_set_visible (GTK_WIDGET (self->video_frame_rate), i == ND_PROFILE_CUSTOM);
}

static void
make_settings (NdWindow *self)
{
  self->settings = g_object_ref_sink (ADW_PREFERENCES_DIALOG (adw_preferences_dialog_new ()));
  adw_dialog_set_title (ADW_DIALOG (self->settings), "Ajustes de emisión");
  adw_dialog_set_content_width (ADW_DIALOG (self->settings), 490);
  adw_preferences_dialog_set_search_enabled (self->settings, FALSE);

  AdwPreferencesPage *page = ADW_PREFERENCES_PAGE (adw_preferences_page_new ());
  AdwPreferencesGroup *video = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (video, "Vídeo");
  adw_preferences_page_add (page, video);

  static const char * const profiles[] = {
    "Personalizado", "Ahorro", "Docente", "Equilibrado", "Multimedia", "Baja latencia", NULL
  };
  g_autoptr(GtkStringList) names = gtk_string_list_new (profiles);
  self->performance = ADW_COMBO_ROW (adw_combo_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->performance), "Perfil");
  adw_combo_row_set_model (self->performance, G_LIST_MODEL (names));
  adw_combo_row_set_selected (self->performance, nd_option (self->options, "profile", 5, ND_PROFILE_DOCENTE));
  adw_preferences_group_add (video, GTK_WIDGET (self->performance));

  static const char * const quality_options[] = {
    "Automático", "Estable · 4 Mb/s", "Equilibrada · 6 Mb/s", "Alta · 8 Mb/s", NULL
  };
  g_autoptr(GtkStringList) qualities = gtk_string_list_new (quality_options);
  self->video_quality = ADW_COMBO_ROW (adw_combo_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->video_quality), "Calidad de vídeo");
  adw_combo_row_set_model (self->video_quality, G_LIST_MODEL (qualities));
  adw_preferences_group_add (video, GTK_WIDGET (self->video_quality));

  static const char * const frame_rate_options[] = { "30 fps", "60 fps", NULL };
  g_autoptr(GtkStringList) frame_rates = gtk_string_list_new (frame_rate_options);
  self->video_frame_rate = ADW_COMBO_ROW (adw_combo_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->video_frame_rate), "Fotogramas por segundo");
  adw_combo_row_set_model (self->video_frame_rate, G_LIST_MODEL (frame_rates));
  adw_preferences_group_add (video, GTK_WIDGET (self->video_frame_rate));

  adw_combo_row_set_selected (self->video_quality, nd_option (self->options, "quality", 3, 0));
  adw_combo_row_set_selected (self->video_frame_rate, nd_option (self->options, "fps", 1, 0));
  g_signal_connect_object (self->performance, "notify::selected", G_CALLBACK (profile_changed), self, 0);
  profile_changed (self->performance, NULL, self);
  self->reconnect = ADW_SWITCH_ROW (adw_switch_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->reconnect), "Reintentar al perder la conexión");
  adw_action_row_set_subtitle (ADW_ACTION_ROW (self->reconnect),
    "Un intento en Miracast o Cast. KDE volverá a pedir permiso para compartir.");
  adw_preferences_group_add (video, GTK_WIDGET (self->reconnect));

  self->battery = ADW_SWITCH_ROW (adw_switch_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->battery), "Ahorro con batería");
  adw_action_row_set_subtitle (ADW_ACTION_ROW (self->battery), "Con el perfil Docente, usa Ahorro si el portátil está descargando al iniciar.");
  adw_switch_row_set_active (self->battery, nd_option (self->options, "power", 1, 1));
  adw_preferences_group_add (video, GTK_WIDGET (self->battery));
  self->remember_audio = ADW_SWITCH_ROW (adw_switch_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (self->remember_audio), "Recordar el audio del sistema");
  adw_action_row_set_subtitle (ADW_ACTION_ROW (self->remember_audio), "Si lo dejas activo, la próxima sesión también incluirá el sonido del equipo.");
  adw_switch_row_set_active (self->remember_audio, nd_option (self->options, "remember", 1, 0));
  adw_preferences_group_add (video, GTK_WIDGET (self->remember_audio));
  g_signal_connect_object (self->performance, "notify::selected", G_CALLBACK (options_changed), self, 0);
  g_signal_connect_object (self->video_quality, "notify::selected", G_CALLBACK (options_changed), self, 0);
  g_signal_connect_object (self->video_frame_rate, "notify::selected", G_CALLBACK (options_changed), self, 0);
  g_signal_connect_object (self->battery, "notify::active", G_CALLBACK (options_changed), self, 0);
  g_signal_connect_object (self->remember_audio, "notify::active", G_CALLBACK (options_changed), self, 0);

  AdwPreferencesGroup *diagnostics = ADW_PREFERENCES_GROUP (adw_preferences_group_new ());
  adw_preferences_group_set_title (diagnostics, "Diagnóstico");
  GtkWidget *logs = action_row ("Abrir carpeta de registros", "Las 10 emisiones más recientes", "folder-open-symbolic");
  g_signal_connect (logs, "activated", G_CALLBACK (open_logs), self);
  adw_preferences_group_add (diagnostics, logs);
  adw_preferences_page_add (page, diagnostics);
  adw_preferences_dialog_add (self->settings, page);
}

static void
open_settings (GtkButton *button, NdWindow *self)
{
  if (!self->settings)
    make_settings (self);
  adw_dialog_present (ADW_DIALOG (self->settings), GTK_WIDGET (self));
}

static void
gnome_nd_window_dispose (GObject *object)
{
  NdWindow *self = ND_WINDOW (object);
  g_clear_handle_id (&self->trim_idle, g_source_remove);
  if (self->provider)
    {
      if (!self->closing)
        {
          self->closing = TRUE;
          end_session (self, "cierre de la aplicación");
        }
      g_signal_handlers_disconnect_by_data (self->displays, self);
      gtk_list_box_bind_model (self->list, NULL, NULL, NULL, NULL);
      g_clear_object (&self->destination);
      g_clear_object (&self->registry);
      g_clear_object (&self->displays);
      g_clear_object (&self->provider);
      g_clear_object (&self->airplay_browser);
      g_clear_pointer (&self->airplay_resolvers, g_hash_table_unref);
      g_clear_object (&self->avahi);
      g_clear_pointer (&self->airplay_motor, g_free);
      g_clear_pointer (&self->cast_helper, g_free);
    }
  g_clear_object (&self->portal);
  if (self->sharing && g_dbus_interface_skeleton_get_connection (G_DBUS_INTERFACE_SKELETON (self->sharing)))
    g_dbus_interface_skeleton_unexport (G_DBUS_INTERFACE_SKELETON (self->sharing));
  g_clear_object (&self->sharing);
  g_clear_object (&self->settings);
  g_clear_pointer (&self->options, g_key_file_unref);
  g_clear_pointer (&self->options_path, g_free);
  g_clear_pointer (&self->normal_heading, g_free);
  g_clear_pointer (&self->tray, nd_tray_free);
  G_OBJECT_CLASS (gnome_nd_window_parent_class)->dispose (object);
}

static gboolean
window_closed (GtkWindow *window)
{
  NdWindow *self = ND_WINDOW (window);
  /* Adwaita handles a visible dialog before the window's default close action. */
  if (!self->closing)
    {
      self->closing = TRUE;
      gtk_widget_set_visible (GTK_WIDGET (self), FALSE);
      end_session (self, "cierre de la aplicación");
    }
  return GTK_WINDOW_CLASS (gnome_nd_window_parent_class)->close_request (window);
}

static gboolean
settings_shortcut (GtkWidget *widget, GVariant *args, gpointer data)
{
  NdWindow *self = ND_WINDOW (widget);
  if (adw_application_window_get_visible_dialog (ADW_APPLICATION_WINDOW (self)) ||
      !gtk_widget_get_visible (self->settings_button) ||
      !gtk_widget_is_sensitive (self->settings_button))
    return FALSE;
  open_settings (GTK_BUTTON (self->settings_button), self);
  return TRUE;
}

static void
gnome_nd_window_class_init (NdWindowClass *klass)
{
  gtk_widget_class_add_binding (GTK_WIDGET_CLASS (klass), GDK_KEY_comma, GDK_CONTROL_MASK,
                                settings_shortcut, NULL);
  GTK_WINDOW_CLASS (klass)->close_request = window_closed;
  G_OBJECT_CLASS (klass)->dispose = gnome_nd_window_dispose;
}

static GtkWidget *
make_invitation_panel (NdWindow *self, AdwBreakpoint *compact)
{
  GtkWidget *columns = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 18);
  GtkWidget *details = gtk_box_new (GTK_ORIENTATION_VERTICAL, 10);
  gtk_widget_set_hexpand (details, TRUE);
  gtk_widget_add_css_class (details, "emite-panel");
  gtk_box_append (GTK_BOX (details), left_label ("Código de 4 cifras", "dim-label"));
  GtkWidget *code_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  self->lan_code = GTK_LABEL (left_label ("", "emite-code"));
  gtk_label_set_selectable (self->lan_code, TRUE);
  gtk_widget_set_hexpand (GTK_WIDGET (self->lan_code), TRUE);
  gtk_box_append (GTK_BOX (code_row), GTK_WIDGET (self->lan_code));

  GtkWidget *copy_code = gtk_button_new_from_icon_name ("edit-copy-symbolic");
  gtk_widget_set_valign (copy_code, GTK_ALIGN_CENTER);
  gtk_widget_set_tooltip_text (copy_code, "Copiar código");
  gtk_accessible_update_property (GTK_ACCESSIBLE (copy_code),
    GTK_ACCESSIBLE_PROPERTY_LABEL, "Copiar código", -1);
  gtk_widget_add_css_class (copy_code, "flat");
  g_signal_connect (copy_code, "clicked", G_CALLBACK (lan_copy_code), self);
  gtk_box_append (GTK_BOX (code_row), copy_code);
  gtk_box_append (GTK_BOX (details), code_row);

  self->project_button = GTK_BUTTON (gtk_button_new_with_label ("Mostrar QR en la pantalla"));
  gtk_widget_set_tooltip_text (GTK_WIDGET (self->project_button), "Proyectar el QR y el código de acceso en grande");
  gtk_widget_set_visible (GTK_WIDGET (self->project_button), FALSE);
  g_signal_connect (self->project_button, "clicked", G_CALLBACK (project_invitation), self);
  gtk_box_append (GTK_BOX (details), GTK_WIDGET (self->project_button));

  self->lan_web = GTK_ENTRY (gtk_entry_new ());
  gtk_editable_set_editable (GTK_EDITABLE (self->lan_web), FALSE);
  gtk_editable_set_width_chars (GTK_EDITABLE (self->lan_web), 16);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->lan_web),
    GTK_ACCESSIBLE_PROPERTY_LABEL, "Enlace de la invitación", -1);
  gtk_box_append (GTK_BOX (details), GTK_WIDGET (self->lan_web));

  GtkWidget *copy = gtk_button_new_with_label ("Copiar enlace corto");
  gtk_widget_add_css_class (copy, "emite-primary");
  g_signal_connect (copy, "clicked", G_CALLBACK (lan_copy_link), self);
  gtk_box_append (GTK_BOX (details), copy);

  self->lan_allow = GTK_BUTTON (gtk_button_new_with_label ("Permitir acceso en esta red"));
  gtk_widget_set_tooltip_text (GTK_WIDGET (self->lan_allow), "Autoriza temporalmente esta emisión en UFW.");
  g_signal_connect (self->lan_allow, "clicked", G_CALLBACK (lan_allow_clicked), self);
  gtk_box_append (GTK_BOX (details), GTK_WIDGET (self->lan_allow));

  self->lan_copy_vlc = GTK_BUTTON (gtk_button_new_with_label ("Copiar para VLC"));
  gtk_widget_set_halign (GTK_WIDGET (self->lan_copy_vlc), GTK_ALIGN_START);
  gtk_widget_add_css_class (GTK_WIDGET (self->lan_copy_vlc), "flat");
  g_signal_connect (self->lan_copy_vlc, "clicked", G_CALLBACK (lan_copy_link), self);
  gtk_box_append (GTK_BOX (details), GTK_WIDGET (self->lan_copy_vlc));
  gtk_box_append (GTK_BOX (columns), details);

  GtkWidget *qr_card = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_valign (qr_card, GTK_ALIGN_START);
  gtk_widget_set_size_request (qr_card, 220, -1);
  gtk_widget_add_css_class (qr_card, "emite-panel");
  self->lan_qr = GTK_PICTURE (gtk_picture_new ());
  gtk_picture_set_can_shrink (self->lan_qr, FALSE);
  gtk_widget_set_halign (GTK_WIDGET (self->lan_qr), GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (GTK_WIDGET (self->lan_qr), "emite-qr");
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->lan_qr),
    GTK_ACCESSIBLE_PROPERTY_LABEL, "Código QR de la invitación", -1);
  gtk_box_append (GTK_BOX (qr_card), GTK_WIDGET (self->lan_qr));
  gtk_box_append (GTK_BOX (columns), qr_card);
  stack_columns_when_narrow (compact, columns, qr_card);
  return columns;
}

static GtkWidget *
session_detail (const char *title, GtkLabel **value)
{
  GtkWidget *detail = gtk_box_new (GTK_ORIENTATION_VERTICAL, 5);
  gtk_widget_add_css_class (detail, "emite-session-detail");
  gtk_box_append (GTK_BOX (detail), left_label (title, "emite-muted"));
  *value = GTK_LABEL (left_label ("", "emite-target"));
  gtk_box_append (GTK_BOX (detail), GTK_WIDGET (*value));
  return detail;
}

static void
draw_bitrate_history (GtkDrawingArea *area, cairo_t *context, int width, int height, gpointer data)
{
  NdWindow *self = data;
  guint count = self->bitrate_sample_count;
  cairo_set_source_rgba (context, 1, 1, 1, 0.10);
  cairo_set_line_width (context, 1);
  for (int row = 0; row < 3; row++)
    {
      double y = 2 + row * (height - 4) / 2.0;
      cairo_move_to (context, 1, y);
      cairo_line_to (context, width - 1, y);
    }
  cairo_stroke (context);
  if (count < 2)
    return;

  double ceiling = 0.25;
  for (guint i = 0; i < count; i++)
    ceiling = MAX (ceiling, self->bitrate_samples[i]);
  double step = (double) (width - 2) / (BITRATE_HISTORY_LENGTH - 1);
  GdkRGBA line_color;
  gtk_widget_get_color (GTK_WIDGET (area), &line_color);
  gdk_cairo_set_source_rgba (context, &line_color);
  cairo_set_line_width (context, 2);
  for (guint i = 0; i < count; i++)
    {
      double x = 1 + step * (BITRATE_HISTORY_LENGTH - count + i);
      double y = height - 3 - (height - 6) * self->bitrate_samples[i] / ceiling;
      if (i)
        cairo_line_to (context, x, y);
      else
        cairo_move_to (context, x, y);
    }
  cairo_stroke (context);
}

static GtkWidget *
make_metrics_panel (NdWindow *self, AdwBreakpoint *compact)
{
  static const char * const titles[] = { "FPS reales", "Bitrate de vídeo", "Resolución", "Tiempo de emisión" };
  GtkWidget *panel = gtk_box_new (GTK_ORIENTATION_VERTICAL, 10);
  gtk_box_append (GTK_BOX (panel), left_label ("Estadísticas de emisión", "emite-section-title"));
  GtkWidget *groups = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 10);
  gtk_box_set_homogeneous (GTK_BOX (groups), TRUE);
  gtk_box_append (GTK_BOX (panel), groups);
  adw_breakpoint_add_setters (compact, G_OBJECT (groups), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  GtkWidget *group = NULL;
  for (guint i = 0; i < METRIC_COUNT; i++)
    {
      if (i % 2 == 0)
        {
          group = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 10);
          gtk_box_set_homogeneous (GTK_BOX (group), TRUE);
          gtk_box_append (GTK_BOX (groups), group);
        }
      GtkWidget *tile = gtk_box_new (GTK_ORIENTATION_VERTICAL, 5);
      gtk_widget_add_css_class (tile, "emite-metric");
      gtk_box_append (GTK_BOX (tile), left_label (titles[i], "emite-muted"));
      self->metric_values[i] = GTK_LABEL (left_label ("—", "emite-metric-value"));
      gtk_box_append (GTK_BOX (tile), GTK_WIDGET (self->metric_values[i]));
      gtk_box_append (GTK_BOX (group), tile);
    }
  GtkWidget *history = gtk_box_new (GTK_ORIENTATION_VERTICAL, 7);
  gtk_widget_add_css_class (history, "emite-history");
  gtk_box_append (GTK_BOX (history), left_label ("Bitrate · últimos 24 s", "emite-muted"));
  self->bitrate_history = GTK_DRAWING_AREA (gtk_drawing_area_new ());
  gtk_drawing_area_set_content_height (self->bitrate_history, 64);
  gtk_drawing_area_set_draw_func (self->bitrate_history, draw_bitrate_history, self, NULL);
  gtk_box_append (GTK_BOX (history), GTK_WIDGET (self->bitrate_history));
  gtk_box_append (GTK_BOX (panel), history);
  self->monitor_toggle = gtk_expander_new ("Diagnóstico en directo");
  GtkWidget *stats = gtk_box_new (GTK_ORIENTATION_VERTICAL, 7);
  gtk_widget_set_margin_top (stats, 8);
  self->resource_label = GTK_LABEL (left_label ("", "emite-target"));
  self->codec_label = GTK_LABEL (left_label ("", "emite-muted"));
  self->quality_label = GTK_LABEL (left_label ("", "emite-muted"));
  gtk_box_append (GTK_BOX (stats), GTK_WIDGET (self->resource_label));
  gtk_box_append (GTK_BOX (stats), GTK_WIDGET (self->codec_label));
  gtk_box_append (GTK_BOX (stats), GTK_WIDGET (self->quality_label));
  gtk_expander_set_child (GTK_EXPANDER (self->monitor_toggle), stats);
  gtk_box_append (GTK_BOX (panel), self->monitor_toggle);
  return panel;
}

static GtkWidget *
make_session_page (NdWindow *self, AdwBreakpoint *compact)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *content;
  gtk_box_append (GTK_BOX (page), page_content (&content));

  self->session_panel = gtk_box_new (GTK_ORIENTATION_VERTICAL, 16);
  gtk_widget_add_css_class (self->session_panel, "emite-session-panel");
  GtkWidget *activity = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 13);
  gtk_box_append (GTK_BOX (self->session_panel), activity);
  self->session_symbol = GTK_STACK (gtk_stack_new ());
  gtk_widget_set_valign (GTK_WIDGET (self->session_symbol), GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (GTK_WIDGET (self->session_symbol), "emite-session-symbol");
  self->session_icon = GTK_IMAGE (gtk_image_new ());
  gtk_image_set_pixel_size (self->session_icon, 24);
  gtk_stack_add_named (self->session_symbol, GTK_WIDGET (self->session_icon), "icon");
  GtkWidget *spinner = gtk_spinner_new ();
  gtk_spinner_start (GTK_SPINNER (spinner));
  gtk_stack_add_named (self->session_symbol, spinner, "progress");
  gtk_box_append (GTK_BOX (activity), GTK_WIDGET (self->session_symbol));
  GtkWidget *message = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand (message, TRUE);
  gtk_widget_set_valign (message, GTK_ALIGN_CENTER);
  self->session_heading = GTK_LABEL (left_label ("", "emite-session-title"));
  self->session_title = GTK_LABEL (left_label ("", "emite-target"));
  self->session_description = GTK_LABEL (left_label ("", "emite-subheading"));
  gtk_box_append (GTK_BOX (message), GTK_WIDGET (self->session_heading));
  gtk_box_append (GTK_BOX (message), GTK_WIDGET (self->session_title));
  gtk_box_append (GTK_BOX (message), GTK_WIDGET (self->session_description));
  gtk_box_append (GTK_BOX (activity), message);

  GtkWidget *session_details = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_add_css_class (session_details, "emite-session-details");
  gtk_box_set_homogeneous (GTK_BOX (session_details), TRUE);
  gtk_box_append (GTK_BOX (session_details), session_detail ("Destino", &self->session_target));
  gtk_box_append (GTK_BOX (session_details), session_detail ("Fuente", &self->session_source));
  gtk_box_append (GTK_BOX (session_details), session_detail ("Conexión", &self->session_protocol));
  gtk_box_append (GTK_BOX (session_details), session_detail ("Audio", &self->session_audio));
  adw_breakpoint_add_setters (compact, G_OBJECT (session_details), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  gtk_box_append (GTK_BOX (self->session_panel), session_details);
  gtk_box_append (GTK_BOX (content), self->session_panel);

  self->recovery = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  adw_breakpoint_add_setters (compact, G_OBJECT (self->recovery), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  self->retry_button = gtk_button_new_with_label ("Reintentar");
  gtk_widget_add_css_class (self->retry_button, "emite-primary");
  g_signal_connect (self->retry_button, "clicked", G_CALLBACK (retry_clicked), self);
  gtk_box_append (GTK_BOX (self->recovery), self->retry_button);
  self->compatible_button = gtk_button_new_with_label ("Probar WebM a 720p");
  g_signal_connect (self->compatible_button, "clicked", G_CALLBACK (compatible_clicked), self);
  gtk_box_append (GTK_BOX (self->recovery), self->compatible_button);
  self->chrome_retry_button = gtk_button_new_with_label ("Duplicar en Chrome");
  gtk_widget_add_css_class (self->chrome_retry_button, "emite-primary");
  g_signal_connect (self->chrome_retry_button, "clicked", G_CALLBACK (chrome_retry_clicked), self);
  gtk_box_append (GTK_BOX (self->recovery), self->chrome_retry_button);
  self->link_button = gtk_button_new_with_label ("Usar enlace");
  g_signal_connect (self->link_button, "clicked", G_CALLBACK (link_fallback_clicked), self);
  gtk_box_append (GTK_BOX (self->recovery), self->link_button);
  gtk_widget_set_visible (self->recovery, FALSE);
  gtk_box_append (GTK_BOX (content), self->recovery);

  self->chrome_panel = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *chrome_button = gtk_button_new_with_label ("Abrir el vídeo en Chrome");
  gtk_widget_add_css_class (chrome_button, "emite-primary");
  g_signal_connect (chrome_button, "clicked", G_CALLBACK (open_chrome), self);
  gtk_box_append (GTK_BOX (self->chrome_panel), chrome_button);
  gtk_widget_set_visible (self->chrome_panel, FALSE);
  gtk_box_append (GTK_BOX (content), self->chrome_panel);

  self->live_browser_option = student_option (&self->live_browser_switch);
  gtk_widget_set_visible (self->live_browser_option, FALSE);
  g_signal_connect (self->live_browser_switch, "notify::active", G_CALLBACK (live_invitation_changed), self);
  gtk_box_append (GTK_BOX (content), self->live_browser_option);
  self->lan_links = make_invitation_panel (self, compact);
  gtk_widget_set_visible (self->lan_links, FALSE);
  gtk_box_append (GTK_BOX (content), self->lan_links);
  self->metrics = make_metrics_panel (self, compact);
  gtk_widget_set_visible (self->metrics, FALSE);
  gtk_box_append (GTK_BOX (content), self->metrics);

  GtkWidget *footer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class (footer, "emite-footer");
  GtkWidget *clamp = adw_clamp_new ();
  adw_clamp_set_maximum_size (ADW_CLAMP (clamp), 900);
  gtk_widget_set_hexpand (clamp, TRUE);
  GtkWidget *actions = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_halign (actions, GTK_ALIGN_END);
  gtk_widget_add_css_class (actions, "emite-footer-content");
  adw_breakpoint_add_setters (compact, G_OBJECT (actions), "orientation", GTK_ORIENTATION_VERTICAL, NULL);
  gtk_box_append (GTK_BOX (actions), view_buttons (self, FALSE));
  GtkWidget *session_controls = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (session_controls, GTK_ALIGN_END);
  gtk_box_append (GTK_BOX (actions), session_controls);
  self->freeze_button = gtk_button_new_with_label ("Registrar un fallo de imagen");
  gtk_widget_add_css_class (self->freeze_button, "flat");
  gtk_widget_set_visible (self->freeze_button, FALSE);
  g_signal_connect (self->freeze_button, "clicked", G_CALLBACK (mark_freeze), self);
  gtk_widget_set_halign (self->freeze_button, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (content), self->freeze_button);
  self->change_button = gtk_button_new_from_icon_name ("emite-window-symbolic");
  gtk_widget_set_tooltip_text (self->change_button, "Cambiar de ventana sin desconectar");
  g_signal_connect (self->change_button, "clicked", G_CALLBACK (change_window), self);
  gtk_box_append (GTK_BOX (session_controls), self->change_button);
  self->mini_button = gtk_button_new_from_icon_name ("emite-mini-symbolic");
  gtk_widget_set_tooltip_text (self->mini_button, "Modo mini · Ctrl+Mayús+M");
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->mini_button), GTK_ACCESSIBLE_PROPERTY_LABEL, "Modo mini", -1);
  gtk_accessible_update_property (GTK_ACCESSIBLE (self->change_button), GTK_ACCESSIBLE_PROPERTY_LABEL, "Cambiar de ventana", -1);
  g_signal_connect (self->mini_button, "clicked", G_CALLBACK (mini_clicked), self);
  gtk_box_append (GTK_BOX (session_controls), self->mini_button);
  self->pause_button = gtk_button_new_with_label ("Pausar");
  gtk_widget_add_css_class (self->pause_button, "emite-privacy");
  g_signal_connect (self->pause_button, "clicked", G_CALLBACK (privacy_clicked), self);
  gtk_box_append (GTK_BOX (session_controls), self->pause_button);
  self->session_button = GTK_BUTTON (gtk_button_new ());
  gtk_widget_set_halign (GTK_WIDGET (self->session_button), GTK_ALIGN_END);
  gtk_box_append (GTK_BOX (session_controls), GTK_WIDGET (self->session_button));
  adw_clamp_set_child (ADW_CLAMP (clamp), actions);
  gtk_box_append (GTK_BOX (footer), clamp);
  gtk_box_append (GTK_BOX (page), footer);
  g_signal_connect (self->session_button, "clicked", G_CALLBACK (session_button_clicked), self);
  return page;
}

static void
style_surface (GtkWidget *widget, AdwStyleManager *manager)
{
  gboolean contrast = adw_style_manager_get_high_contrast (manager);
  gtk_widget_remove_css_class (widget, "emite-obsidian");
  gtk_widget_remove_css_class (widget, "emite-paper");
  gtk_widget_remove_css_class (widget, "emite-high-contrast");
  gtk_widget_add_css_class (widget, contrast ? "emite-high-contrast" :
                            adw_style_manager_get_dark (manager) ? "emite-obsidian" : "emite-paper");
}

static void
appearance_changed (AdwStyleManager *manager, GParamSpec *pspec, NdWindow *self)
{
  style_surface (GTK_WIDGET (self), manager);
  if (self->mini)
    style_surface (GTK_WIDGET (self->mini), manager);
  if (self->dark_choice)
    gtk_toggle_button_set_active (adw_style_manager_get_dark (manager) ?
                                  self->dark_choice : self->light_choice, TRUE);
}

static void
choose_appearance (GtkButton *button, NdWindow *self)
{
  gboolean dark = button == GTK_BUTTON (self->dark_choice);
  AdwStyleManager *manager = adw_style_manager_get_for_display (gtk_widget_get_display (GTK_WIDGET (self)));
  adw_style_manager_set_color_scheme (manager, dark ? ADW_COLOR_SCHEME_FORCE_DARK : ADW_COLOR_SCHEME_FORCE_LIGHT);
  g_key_file_set_boolean (self->options, "appearance", "dark", dark);
  save_options (self);
  if (self->test_mode)
    g_print ("Appearance: %s\n", adw_style_manager_get_dark (manager) ? "dark" : "light");
}

static GtkToggleButton *
appearance_button (GtkWidget *box, const char *icon, const char *label, NdWindow *self)
{
  GtkWidget *button = gtk_toggle_button_new ();
  GtkWidget *image = gtk_image_new_from_icon_name (icon);
  gtk_image_set_pixel_size (GTK_IMAGE (image), 20);
  gtk_button_set_child (GTK_BUTTON (button), image);
  gtk_widget_set_tooltip_text (button, label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
  gtk_box_append (GTK_BOX (box), button);
  g_signal_connect_object (button, "clicked", G_CALLBACK (choose_appearance), self, 0);
  return GTK_TOGGLE_BUTTON (button);
}

static GtkWidget *
make_header (NdWindow *self)
{
  AdwHeaderBar *header = ADW_HEADER_BAR (adw_header_bar_new ());
  adw_header_bar_set_show_title (header, FALSE);
  gtk_widget_add_css_class (GTK_WIDGET (header), "emite-header");
  GtkWidget *brand = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 9);
  GtkWidget *logo = gtk_image_new_from_icon_name ("emite-cast-symbolic");
  gtk_image_set_pixel_size (GTK_IMAGE (logo), 20);
  gtk_widget_set_valign (logo, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (logo, "emite-brand-icon");
  gtk_box_append (GTK_BOX (brand), logo);
  gtk_box_append (GTK_BOX (brand), left_label ("Emite", "emite-wordmark"));
  adw_header_bar_pack_start (header, brand);
  GtkWidget *themes = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class (themes, "emite-themes");
  gtk_widget_set_valign (themes, GTK_ALIGN_CENTER);
  self->light_choice = appearance_button (themes, "emite-sun-symbolic", "Obsidian claro", self);
  self->dark_choice = appearance_button (themes, "emite-moon-symbolic", "Obsidian oscuro", self);
  gtk_toggle_button_set_group (self->dark_choice, self->light_choice);
  adw_header_bar_pack_start (header, themes);

  self->settings_button = gtk_button_new ();
  AdwButtonContent *content = ADW_BUTTON_CONTENT (adw_button_content_new ());
  adw_button_content_set_icon_name (content, "preferences-system-symbolic");
  adw_button_content_set_label (content, "Ajustes");
  gtk_button_set_child (GTK_BUTTON (self->settings_button), GTK_WIDGET (content));
  gtk_widget_set_tooltip_text (self->settings_button, "Ajustes de emisión (Ctrl+,)");
  gtk_widget_add_css_class (self->settings_button, "emite-settings");
  adw_header_bar_pack_end (header, self->settings_button);
  g_signal_connect (self->settings_button, "clicked", G_CALLBACK (open_settings), self);
  return GTK_WIDGET (header);
}

static void
compact_layout_applied (AdwBreakpoint *breakpoint, NdWindow *self)
{
  gtk_widget_add_css_class (GTK_WIDGET (self), "emite-compact");
}

static void
compact_layout_unapplied (AdwBreakpoint *breakpoint, NdWindow *self)
{
  gtk_widget_remove_css_class (GTK_WIDGET (self), "emite-compact");
}

static void
sync_discovery (GObject *surface, GParamSpec *spec, NdWindow *self)
{
  if (self->closing || !self->provider || !self->stack ||
      g_strcmp0 (gtk_stack_get_visible_child_name (self->stack), "discovery") != 0)
    return;
  gboolean minimized = GDK_IS_TOPLEVEL (surface) &&
    (gdk_toplevel_get_state (GDK_TOPLEVEL (surface)) & GDK_TOPLEVEL_STATE_MINIMIZED);
  gboolean current;
  g_object_get (self->provider, "discover", &current, NULL);
  if (current == minimized)
    g_object_set (self->provider, "discover", !minimized, NULL);
}

static void
watch_window (GtkWidget *widget, NdWindow *self)
{
  GdkSurface *surface = gtk_native_get_surface (GTK_NATIVE (widget));
  if (GDK_IS_TOPLEVEL (surface))
    {
      g_signal_connect_object (surface, "notify::state", G_CALLBACK (sync_discovery), self, 0);
      sync_discovery (G_OBJECT (surface), NULL, self);
    }
}

static void
gnome_nd_window_init (NdWindow *self)
{
  self->options_path = emite_config_path ("aula.ini");
  self->options = nd_options_load (self->options_path);
  self->sharing = nd_sharing1_skeleton_new ();
  GDBusConnection *bus = g_application_get_dbus_connection (g_application_get_default ());
  g_autoptr(GError) error = NULL;
  if (bus && !g_dbus_interface_skeleton_export (G_DBUS_INTERFACE_SKELETON (self->sharing),
                                               bus, "/local/emite/Emite/Sharing", &error))
    g_warning ("Error al publicar el estado de emisión: %s", error->message);

  self->test_mode = g_strcmp0 (g_getenv ("EMITE_TEST_MODE"), "1") == 0;
  install_classroom_keys (GTK_WIDGET (self), self);
  if (bus)
    self->tray = nd_tray_new (bus, tray_action, self);
  gtk_window_set_title (GTK_WINDOW (self), "Emite");
  gtk_window_set_default_size (GTK_WINDOW (self), 920, 630);
  gtk_widget_set_size_request (GTK_WIDGET (self), 360, 400);
  g_autoptr(GtkCssProvider) css = gtk_css_provider_new ();
  gtk_icon_theme_add_resource_path (gtk_icon_theme_get_for_display (gtk_widget_get_display (GTK_WIDGET (self))),
                                    "/local/emite/icons");
  gtk_css_provider_load_from_resource (css, "/local/emite/emite.css");
  gtk_style_context_add_provider_for_display (gtk_widget_get_display (GTK_WIDGET (self)),
    GTK_STYLE_PROVIDER (css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  gtk_widget_add_css_class (GTK_WIDGET (self), "emite-window");
  AdwStyleManager *style_manager = adw_style_manager_get_for_display (gtk_widget_get_display (GTK_WIDGET (self)));
  g_signal_connect_object (style_manager, "notify::dark",
                           G_CALLBACK (appearance_changed), self, 0);
  g_signal_connect_object (style_manager, "notify::high-contrast",
                           G_CALLBACK (appearance_changed), self, 0);
  if (g_key_file_has_key (self->options, "appearance", "dark", NULL))
    adw_style_manager_set_color_scheme (style_manager,
      g_key_file_get_boolean (self->options, "appearance", "dark", NULL) ?
      ADW_COLOR_SCHEME_FORCE_DARK : ADW_COLOR_SCHEME_FORCE_LIGHT);

  AdwToolbarView *layout = ADW_TOOLBAR_VIEW (adw_toolbar_view_new ());
  adw_toolbar_view_add_top_bar (layout, make_header (self));
  appearance_changed (style_manager, NULL, self);
  self->toasts = ADW_TOAST_OVERLAY (adw_toast_overlay_new ());
  adw_toast_overlay_set_child (self->toasts, GTK_WIDGET (layout));
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (self), GTK_WIDGET (self->toasts));

  self->stack = GTK_STACK (gtk_stack_new ());
  gtk_stack_set_transition_type (self->stack, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  adw_toolbar_view_set_content (layout, GTK_WIDGET (self->stack));
  AdwBreakpoint *compact = adw_breakpoint_new (adw_breakpoint_condition_parse ("max-width: 745px"));
  gtk_stack_add_named (self->stack, make_discovery_page (self, compact), "discovery");
  self->compact = compact;
  g_signal_connect_object (compact, "apply", G_CALLBACK (compact_layout_applied), self, 0);
  g_signal_connect_object (compact, "unapply", G_CALLBACK (compact_layout_unapplied), self, 0);
  adw_application_window_add_breakpoint (ADW_APPLICATION_WINDOW (self), compact);
  if (nd_option (self->options, "remember", 1, 0))
    gtk_switch_set_active (self->audio, nd_option (self->options, "audio", 1, 0));
  g_signal_connect_object (self->audio, "notify::active", G_CALLBACK (options_changed), self, 0);
  g_signal_connect (self, "realize", G_CALLBACK (watch_window), self);
  init_discovery (self);
  self->trim_idle = g_idle_add (release_idle_pages, self);
}
