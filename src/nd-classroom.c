#include "nd-classroom.h"
#include <unistd.h>
#include <stdio.h>
#include <time.h>

GKeyFile *
nd_options_load (const char *file)
{
  GKeyFile *k = g_key_file_new ();
  if (!g_key_file_load_from_file (k, file, G_KEY_FILE_NONE, NULL))
    {
      g_key_file_unref (k);
      k = g_key_file_new ();
    }
  return k;
}

gboolean
nd_options_save (GKeyFile *k, const char *file)
{
  g_autofree char *dir = g_path_get_dirname (file);
  g_autofree char *text = g_key_file_to_data (k, NULL, NULL);
  return g_mkdir_with_parents (dir, 0700) == 0 &&
    g_file_set_contents_full (file, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
}

guint
nd_option (GKeyFile *k, const char *key, guint max, guint fallback)
{
  g_autoptr(GError) error = NULL;
  gint n = g_key_file_get_integer (k, "video", key, &error);
  return !error && n >= 0 && (guint) n <= max ? (guint) n : fallback;
}

gboolean
nd_is_favorite (GKeyFile *k, const char *id)
{
  g_autofree char *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA256, id, -1);
  return g_key_file_get_boolean (k, "favorites", hash, NULL);
}

void
nd_favorite_set (GKeyFile *k, const char *id, gboolean active)
{
  g_autofree char *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA256, id, -1);
  if (active)
    g_key_file_set_boolean (k, "favorites", hash, TRUE);
  else
    g_key_file_remove_key (k, "favorites", hash, NULL);
}

/* Sample only on explicit demand; no background timer or expensive smaps scan. */
void
nd_usage_read (NdUsage *s)
{
  struct timespec ts;
  gint64 now = g_get_monotonic_time ();
  if (clock_gettime (CLOCK_PROCESS_CPUTIME_ID, &ts) == 0)
    {
      gint64 cpu = (gint64) ts.tv_sec * G_USEC_PER_SEC + ts.tv_nsec / 1000;
      s->percent = s->last && now > s->last ? 100.0 * (cpu - s->cpu) / (now - s->last) : -1;
      s->last = now;
      s->cpu = cpu;
    }
  g_autofree char *text = NULL;
  unsigned long pages;
  s->rss = g_file_get_contents ("/proc/self/statm", &text, NULL, NULL) &&
    sscanf (text, "%*s %lu", &pages) == 1 ? pages * (double) sysconf (_SC_PAGESIZE) / 1048576.0 : 0;
}

gboolean
nd_on_battery (void)
{
  g_autoptr(GDir) dir = g_dir_open ("/sys/class/power_supply", 0, NULL);
  const char *device;
  while (dir && (device = g_dir_read_name (dir)))
    {
      g_autofree char *root = g_build_filename ("/sys/class/power_supply", device, NULL);
      g_autofree char *type = g_build_filename (root, "type", NULL);
      g_autofree char *status = g_build_filename (root, "status", NULL);
      g_autofree char *kind = NULL, *value = NULL;
      if (!g_file_get_contents (type, &kind, NULL, NULL) || !g_str_equal (g_strstrip (kind), "Battery"))
        continue;
      g_autofree char *scope = g_build_filename (root, "scope", NULL);
      g_autofree char *name = NULL;
      if (g_file_get_contents (scope, &name, NULL, NULL) && g_str_equal (g_strstrip (name), "Device"))
        continue;
      if (g_file_get_contents (status, &value, NULL, NULL) && g_str_equal (g_strstrip (value), "Discharging"))
        return TRUE;
    }
  return FALSE;
}
