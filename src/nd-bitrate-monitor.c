#include "nd-bitrate-monitor.h"
#include "nd-bitrate-policy.h"
#include "nd-video-stats.h"
#include "nd-pacing.h"
#include "nd-video-bitrate.h"

#include <fcntl.h>
#include <gst/rtp/gstrtcpbuffer.h>
#include <ifaddrs.h>
#include <linux/tcp.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct
{
  GstElement *encoder;
  NdVideoStats *stats;
  guint units_per_kbps;
  NdBitratePolicy policy;
  guint applied;
} RateEncoder;

static gboolean
rate_encoder_init (RateEncoder *rate, GstElement *encoder, guint ceiling)
{
  if (!encoder || !nd_video_bitrate_is_automatic (G_OBJECT (encoder)))
    return FALSE;

  GParamSpec *bitrate = g_object_class_find_property (G_OBJECT_GET_CLASS (encoder), "bitrate");
  if (!bitrate || !G_IS_PARAM_SPEC_UINT (bitrate) ||
      !(bitrate->flags & GST_PARAM_MUTABLE_PLAYING))
    {
      g_debug ("Bitrate automático: el codificador mantiene su objetivo inicial");
      return FALSE;
    }

  guint initial;
  const char *factory = GST_OBJECT_NAME (gst_element_get_factory (encoder));
  rate->units_per_kbps = g_str_equal (factory, "openh264enc") ? 1000 : 1;
  g_object_get (encoder, "bitrate", &initial, NULL);
  if (!initial)
    return FALSE;
  rate->encoder = g_object_ref (encoder);
  rate->stats = nd_video_stats_dup_for_encoder (encoder);
  rate->applied = initial / rate->units_per_kbps;
  nd_bitrate_policy_init (&rate->policy, initial / rate->units_per_kbps,
                          ceiling, g_get_monotonic_time ());
  return TRUE;
}

static void
rate_encoder_sample (RateEncoder *rate, NdLinkSample sample, const char *feedback)
{
  /* NdLinkSample is the actual observation, not the smoothed bitrate. */
  gint quality = 0;
  switch (sample)
    {
    case ND_LINK_HEALTHY: quality = 1; break;
    case ND_LINK_CONGESTED: quality = 2; break;
    case ND_LINK_SEVERELY_CONGESTED: quality = 3; break;
    case ND_LINK_UNCERTAIN: break;
    }
  nd_video_stats_set_quality (rate->stats, quality);
  guint previous = rate->applied;
  nd_bitrate_policy_update (&rate->policy, sample, g_get_monotonic_time ());
  guint next = nd_content_rate (rate->policy.bitrate, nd_video_stats_is_still (rate->encoder));
  if (next != previous)
    {
      rate->applied = next;
      g_object_set (rate->encoder, "bitrate", next * rate->units_per_kbps, NULL);
      g_debug ("Bitrate automático (%s): %u → %u kbit/s", feedback, previous, next);
    }
}

static void
rate_encoder_clear (RateEncoder *rate)
{
  nd_video_stats_set_quality (rate->stats, 0);
  g_clear_pointer (&rate->stats, nd_video_stats_unref);
  g_clear_object (&rate->encoder);
}

static char *
interface_from_socket (GSocket *socket)
{
  if (!socket)
    return NULL;

  g_autoptr(GSocketAddress) address = g_socket_get_local_address (socket, NULL);
  if (!G_IS_INET_SOCKET_ADDRESS (address))
    return NULL;

  GInetAddress *local = g_inet_socket_address_get_address (G_INET_SOCKET_ADDRESS (address));
  struct ifaddrs *interfaces = NULL;
  if (getifaddrs (&interfaces) < 0)
    return NULL;

  char *name = NULL;
  int family = g_inet_address_get_family (local);
  const guint8 *bytes = g_inet_address_to_bytes (local);
  for (struct ifaddrs *entry = interfaces; entry; entry = entry->ifa_next)
    {
      if (!entry->ifa_addr || entry->ifa_addr->sa_family != family)
        continue;

      const void *ip = family == AF_INET ?
        (const void *) &((struct sockaddr_in *) entry->ifa_addr)->sin_addr :
        (const void *) &((struct sockaddr_in6 *) entry->ifa_addr)->sin6_addr;
      if (memcmp (ip, bytes, g_inet_address_get_native_size (local)) == 0)
        {
          name = g_strdup (entry->ifa_name);
          break;
        }
    }
  freeifaddrs (interfaces);
  return name;
}

static NdLinkSample
wireless_sample (const char *interface)
{
  g_autofree char *stats = NULL;
  if (!interface || !g_file_get_contents ("/proc/net/wireless", &stats, NULL, NULL))
    return ND_LINK_UNCERTAIN;

  g_auto(GStrv) lines = g_strsplit (stats, "\n", -1);
  for (char **line = lines; *line; line++)
    {
      char *colon = strchr (*line, ':');
      if (!colon)
        continue;

      *colon = '\0';
      if (!g_str_equal (g_strstrip (*line), interface))
        continue;

      double signal_dbm;
      if (sscanf (colon + 1, "%*x %*f %lf", &signal_dbm) != 1 ||
          signal_dbm >= 0 || signal_dbm <= -126)
        return ND_LINK_UNCERTAIN;
      if (signal_dbm <= -83)
        return ND_LINK_SEVERELY_CONGESTED;
      if (signal_dbm <= -75)
        return ND_LINK_CONGESTED;
      break;
    }

  /* Signal strength alone cannot establish spare throughput. */
  return ND_LINK_UNCERTAIN;
}

typedef struct
{
  GMutex lock;
  guint32 ssrc;
  guint32 last_sequence;
  gint64 last_report;
  gboolean pending;
  NdLinkSample sample;
} RtpReports;

typedef struct
{
  RateEncoder rate;
  GObject *session;
  gulong handler;
  RtpReports *reports;
  char *interface;
} RtpMonitor;

static void
rtp_report_received (GObject *session, GstBuffer *buffer, RtpReports *reports)
{
  GstRTCPBuffer rtcp = GST_RTCP_BUFFER_INIT;
  GstRTCPPacket packet;
  if (!gst_rtcp_buffer_validate_reduced (buffer) ||
      !gst_rtcp_buffer_map (buffer, GST_MAP_READ, &rtcp))
    return;

  for (gboolean valid = gst_rtcp_buffer_get_first_packet (&rtcp, &packet);
       valid; valid = gst_rtcp_packet_move_to_next (&packet))
    {
      GstRTCPType type = gst_rtcp_packet_get_type (&packet);
      if (type != GST_RTCP_TYPE_RR && type != GST_RTCP_TYPE_SR)
        continue;

      guint fixed_words = type == GST_RTCP_TYPE_SR ? 7 : 2;
      guint report_count = gst_rtcp_packet_get_rb_count (&packet);
      if ((guint) gst_rtcp_packet_get_length (&packet) + 1 >= fixed_words + report_count * 6)
        for (guint i = 0; i < report_count; i++)
          {
            guint32 ssrc, sequence, jitter;
            guint8 loss;
            gst_rtcp_packet_get_rb (&packet, i, &ssrc, &loss, NULL, &sequence,
                                    &jitter, NULL, NULL);
            if (ssrc != reports->ssrc)
              continue;

            /* Loss is in units of 1/256 and MPEG-TS RTP jitter ticks are 90 kHz. */
            NdLinkSample sample = ND_LINK_UNCERTAIN;
            if (loss >= 13)
              sample = ND_LINK_SEVERELY_CONGESTED;
            else if (loss >= 5 || jitter >= 6300)
              sample = ND_LINK_CONGESTED;
            else if (loss <= 2 && jitter <= 1800)
              sample = ND_LINK_HEALTHY;

            g_mutex_lock (&reports->lock);
            if (!reports->last_report || (gint32) (sequence - reports->last_sequence) > 0)
              {
                reports->last_report = g_get_monotonic_time ();
                reports->last_sequence = sequence;
                reports->sample = reports->pending ? MAX (reports->sample, sample) : sample;
                reports->pending = TRUE;
              }
            g_mutex_unlock (&reports->lock);
          }
    }

  gst_rtcp_buffer_unmap (&rtcp);
}

static void
rtp_reports_clear (gpointer data)
{
  RtpReports *reports = data;
  g_mutex_clear (&reports->lock);
}

static void
rtp_reports_unref (gpointer data, GClosure *closure)
{
  g_atomic_rc_box_release_full (data, rtp_reports_clear);
}

static gboolean
rtp_monitor_tick (gpointer data)
{
  RtpMonitor *monitor = data;
  RtpReports *reports = monitor->reports;

  g_mutex_lock (&reports->lock);
  gboolean pending = reports->pending;
  NdLinkSample sample = reports->sample;
  gint64 last_report = reports->last_report;
  reports->pending = FALSE;
  g_mutex_unlock (&reports->lock);

  if (pending)
    rate_encoder_sample (&monitor->rate, sample, "Miracast RTCP");
  else if (!last_report || g_get_monotonic_time () - last_report > 8 * G_USEC_PER_SEC)
    {
      NdLinkSample signal = wireless_sample (monitor->interface);
      rate_encoder_sample (&monitor->rate, signal, "señal Wi-Fi");
    }

  return G_SOURCE_CONTINUE;
}

static void
rtp_monitor_free (gpointer data)
{
  RtpMonitor *monitor = data;
  if (monitor->handler)
    g_signal_handler_disconnect (monitor->session, monitor->handler);
  g_clear_object (&monitor->session);
  g_atomic_rc_box_release_full (monitor->reports, rtp_reports_clear);
  rate_encoder_clear (&monitor->rate);
  g_free (monitor->interface);
  g_free (monitor);
}

GSource *
nd_bitrate_monitor_rtp (GstElement *encoder, guint ceiling, GObject *session,
                        guint32 ssrc, GSocket *socket)
{
  RateEncoder rate;
  if (!rate_encoder_init (&rate, encoder, ceiling))
    return NULL;

  RtpMonitor *monitor = g_new0 (RtpMonitor, 1);
  monitor->rate = rate;
  monitor->interface = interface_from_socket (socket);
  monitor->reports = g_atomic_rc_box_new0 (RtpReports);
  g_mutex_init (&monitor->reports->lock);
  monitor->reports->ssrc = ssrc;
  if (session && g_signal_lookup ("on-receiving-rtcp", G_OBJECT_TYPE (session)))
    {
      monitor->session = g_object_ref (session);
      monitor->handler = g_signal_connect_data (
        session, "on-receiving-rtcp", G_CALLBACK (rtp_report_received),
        g_atomic_rc_box_acquire (monitor->reports), rtp_reports_unref, 0);
    }

  GSource *source = g_timeout_source_new_seconds (1);
  g_source_set_callback (source, rtp_monitor_tick, monitor, rtp_monitor_free);
  g_source_attach (source, NULL);
  return source;
}

typedef struct
{
  RateEncoder rate;
  int fd;
  GSocket *socket;
  gint64 previous_at;
  guint64 bytes_acked;
  guint32 sent_segments;
  guint32 retransmissions;
  guint32 min_rtt;
} TcpMonitor;

static gboolean
tcp_monitor_tick (gpointer data)
{
  TcpMonitor *monitor = data;
  struct tcp_info info = {0};
  socklen_t size = sizeof (info);

  if (g_socket_is_closed (monitor->socket) ||
      getsockopt (monitor->fd, IPPROTO_TCP, TCP_INFO, &info, &size) < 0)
    return G_SOURCE_REMOVE;
  if (size < offsetof (struct tcp_info, tcpi_data_segs_out) + sizeof (info.tcpi_data_segs_out))
    return G_SOURCE_REMOVE;

  gint64 now = g_get_monotonic_time ();
  if (info.tcpi_rtt && (!monitor->min_rtt || info.tcpi_rtt < monitor->min_rtt))
    monitor->min_rtt = info.tcpi_rtt;

  if (monitor->previous_at)
    {
      guint64 backlog_ms = 8ull * info.tcpi_notsent_bytes / MAX (1u, monitor->rate.applied);
      guint32 sent = info.tcpi_data_segs_out - monitor->sent_segments;
      guint32 resent = info.tcpi_total_retrans - monitor->retransmissions;
      guint64 acked = info.tcpi_bytes_acked - monitor->bytes_acked;
      gint64 elapsed = now - monitor->previous_at;
      NdLinkSample sample = ND_LINK_UNCERTAIN;

      if (backlog_ms >= 500)
        sample = ND_LINK_SEVERELY_CONGESTED;
      else if (backlog_ms >= 180 ||
               (resent >= 3 && 50ull * resent >= sent &&
                info.tcpi_rtt > MAX (40000ull, 2ull * monitor->min_rtt)))
        sample = ND_LINK_CONGESTED;
      /* Confirm enough data was consumed to judge the link. Static slides
       * often compress below target even on a perfectly healthy connection. */
      else if (backlog_ms <= 60 && !resent && elapsed > 0 &&
               acked * 16 * G_USEC_PER_SEC >= (guint64) elapsed * monitor->rate.policy.bitrate * 1000)
        sample = ND_LINK_HEALTHY;

      rate_encoder_sample (&monitor->rate, sample, "Google Cast TCP");
    }

  monitor->previous_at = now;
  monitor->bytes_acked = info.tcpi_bytes_acked;
  monitor->sent_segments = info.tcpi_data_segs_out;
  monitor->retransmissions = info.tcpi_total_retrans;
  return G_SOURCE_CONTINUE;
}

static void
tcp_monitor_free (gpointer data)
{
  TcpMonitor *monitor = data;
  close (monitor->fd);
  g_object_unref (monitor->socket);
  rate_encoder_clear (&monitor->rate);
  g_free (monitor);
}

GSource *
nd_bitrate_monitor_tcp (GstElement *encoder, guint ceiling, GSocket *socket)
{
  RateEncoder rate;
  if (!rate_encoder_init (&rate, encoder, ceiling))
    return NULL;

  /* GStreamer can close the original socket on its sender thread. */
  int fd = fcntl (g_socket_get_fd (socket), F_DUPFD_CLOEXEC, 3);
  if (fd < 0)
    {
      rate_encoder_clear (&rate);
      return NULL;
    }

  TcpMonitor *monitor = g_new0 (TcpMonitor, 1);
  monitor->rate = rate;
  monitor->fd = fd;
  monitor->socket = g_object_ref (socket);
  GSource *source = g_timeout_source_new_seconds (1);
  g_source_set_callback (source, tcp_monitor_tick, monitor, tcp_monitor_free);
  g_source_attach (source, NULL);
  return source;
}

void
nd_bitrate_monitor_stop (GSource *source)
{
  g_source_destroy (source);
  g_source_unref (source);
}
