#include "nd-session-log.h"

#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <stdarg.h>
#include <unistd.h>

struct _NdSessionLog
{
  int fd;
  gint64 start;
};

char *
nd_session_log_directory (void)
{
  return g_build_filename (g_get_user_state_dir (), "pizarra", "emisiones", NULL);
}

static void
prune_logs (const char *directory, const char *current_name)
{
  g_autoptr(GDir) dir = g_dir_open (directory, 0, NULL);
  if (!dir)
    return;
  g_autoptr(GRegex) name_pattern = g_regex_new (
    "^emite-[0-9]{8}T[0-9]{6}[.][0-9]{6}Z-[a-f0-9]{8}[.]log$", 0, 0, NULL);
  g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func (g_free);
  const char *name;
  while ((name = g_dir_read_name (dir)))
    if (!g_str_equal (name, current_name) && g_regex_match (name_pattern, name, 0, NULL))
      g_ptr_array_add (paths, g_build_filename (directory, name, NULL));

  g_ptr_array_sort_values (paths, (GCompareFunc) g_strcmp0);
  /* Always retain the current session, even if the clock moved back. */
  const guint previous_limit = 9;
  for (guint i = previous_limit; i < paths->len; i++)
    g_unlink (g_ptr_array_index (paths, i - previous_limit));
}

NdSessionLog *
nd_session_log_new (void)
{
  g_autofree char *directory = nd_session_log_directory ();
  if (g_mkdir_with_parents (directory, 0700) < 0)
    return NULL;
  g_autoptr(GDateTime) now = g_date_time_new_now_utc ();
  g_autofree char *timestamp = g_date_time_format (now, "%Y%m%dT%H%M%S.%fZ");
  g_autofree char *id = g_uuid_string_random ();
  g_autofree char *name = g_strdup_printf ("emite-%s-%.8s.log", timestamp, id);
  g_autofree char *path = g_build_filename (directory, name, NULL);
  int fd = g_open (path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0)
    return NULL;
  NdSessionLog *log = g_new (NdSessionLog, 1);
  log->fd = fd;
  log->start = g_get_monotonic_time ();
  prune_logs (directory, name);
  return log;
}

gboolean
nd_session_log_write (NdSessionLog *log, const char *format, ...)
{
  if (!log || log->fd < 0)
    return FALSE;
  va_list args;
  va_start (args, format);
  g_autofree char *message = g_strdup_vprintf (format, args);
  va_end (args);
  g_autoptr(GDateTime) now = g_date_time_new_now_local ();
  g_autofree char *stamp = g_date_time_format_iso8601 (now);
  gint64 ms = (g_get_monotonic_time () - log->start) / 1000;
  g_autofree char *line = g_strdup_printf ("%s +%" G_GINT64_FORMAT "ms  %s\n", stamp, ms, message);
  const char *p = line;
  gsize left = strlen (line);
  while (left)
    {
      ssize_t n = write (log->fd, p, left);
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
        {
          g_close (log->fd, NULL);
          log->fd = -1;
          return FALSE;
        }
      left -= n;
      p += n;
    }
  return TRUE;
}

void
nd_session_log_free (NdSessionLog *log)
{
  if (log->fd >= 0)
    g_close (log->fd, NULL);
  g_free (log);
}
