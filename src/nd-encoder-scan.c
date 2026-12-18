#include "nd-encoder-choice.h"

/* Emite has one active session. Publish a complete snapshot only from its
 * current main-context callback; cancelled probes cannot affect a new one. */
static const char *const names[] = { "vah264enc", "vaapih264enc", "nvh264enc", "x264enc" };
static gint ready_mask;

gboolean
nd_encoder_profile_available (gboolean baseline)
{
  guint mask = g_atomic_int_get (&ready_mask);
  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    if (mask & (1u << (2 * i + !!baseline)))
      return TRUE;
  return FALSE;
}

typedef struct
{
  gboolean wfd;
  NdEncoderProbe probe;
} Scan;

static void
scan_worker (GTask *task, gpointer owner, gpointer data, GCancellable *cancel)
{
  /* Serialize the driver teardown with the next attempt on worker threads.
   * The main loop never takes this lock. */
  static GMutex device_lock;
  g_autoptr(GMutexLocker) locker = g_mutex_locker_new (&device_lock);
  Scan *scan = data;
  guint mask = 0;
  for (guint baseline = 0; baseline <= (guint) scan->wfd; baseline++)
    for (guint i = 0; i < G_N_ELEMENTS (names); i++)
      {
        if (g_task_return_error_if_cancelled (task))
          return;
        if (scan->probe (names[i], baseline ? "baseline" : "high", cancel))
          {
            mask |= 1u << (2 * i + baseline);
            break;
          }
      }
  g_task_return_int (task, mask);
}

void
nd_encoder_scan_async (GObject *owner, gboolean wfd, NdEncoderProbe probe,
                       GCancellable *cancel, GAsyncReadyCallback ready)
{
  g_autoptr(GTask) task = g_task_new (owner, cancel, ready, NULL);
  Scan *scan = g_new (Scan, 1);
  *scan = (Scan) { !!wfd, probe };
  g_task_set_task_data (task, scan, g_free);
  g_task_run_in_thread (task, scan_worker);
}

gboolean
nd_encoder_scan_finish (GAsyncResult *res)
{
  gssize mask = g_task_propagate_int (G_TASK (res), NULL);
  if (mask < 0)
    return FALSE;
  g_atomic_int_set (&ready_mask, (gint) mask);
  return TRUE;
}

gboolean
nd_encoder_ready (const char *name, gboolean baseline)
{
  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    if (g_strcmp0 (names[i], name) == 0)
      return (g_atomic_int_get (&ready_mask) & (1u << (2 * i + !!baseline))) != 0;
  return FALSE;
}
