#include "../nd-classroom.h"
#include <glib/gstdio.h>
#include <sys/stat.h>

static void preferences (void)
{
  g_autofree char *dir = g_dir_make_tmp ("emite-pref-XXXXXX", NULL);
  g_autofree char *file = g_build_filename (dir, "aula.ini", NULL);
  g_autoptr(GKeyFile) k = nd_options_load (file);
  g_assert_cmpuint (nd_option (k, "profile", 5, 2), ==, 2);
  g_key_file_set_integer (k, "video", "profile", 91);
  g_assert_cmpuint (nd_option (k, "profile", 5, 2), ==, 2);
  g_key_file_set_integer (k, "video", "profile", 0);
  nd_favorite_set (k, "cast:prueba", TRUE);
  g_assert_true (nd_options_save (k, file));
  GStatBuf meta;
  g_assert_cmpint (g_stat (file, &meta), ==, 0);
  g_assert_cmpuint (meta.st_mode & 0777, ==, 0600);
  g_autoptr(GKeyFile) saved = nd_options_load (file);
  g_assert_cmpuint (nd_option (saved, "profile", 5, 2), ==, 0);
  g_assert_true (nd_is_favorite (saved, "cast:prueba"));
  g_assert_false (nd_is_favorite (saved, "airplay:prueba"));
  g_autofree char *text = g_key_file_to_data (saved, NULL, NULL);
  g_assert_null (strstr (text, "prueba"));
  nd_favorite_set (saved, "cast:prueba", FALSE);
  g_assert_false (nd_is_favorite (saved, "cast:prueba"));
  g_unlink (file);
  g_rmdir (dir);
}

static void power_policy (void)
{
  g_assert_cmpuint (nd_power_profile (2, 1, 1), ==, 1);
  g_assert_cmpuint (nd_power_profile (2, 0, 1), ==, 2);
  g_assert_cmpuint (nd_power_profile (2, 1, 0), ==, 2);
  g_assert_cmpuint (nd_power_profile (0, 1, 1), ==, 0);
  g_assert_cmpuint (nd_power_profile (4, 1, 1), ==, 4);
}

static void process_metrics (void)
{
  NdUsage sample = {0};
  nd_usage_read (&sample);
  g_assert_cmpfloat (sample.rss, >, 0);
  g_usleep (1000);
  nd_usage_read (&sample);
  g_assert_cmpfloat (sample.percent, >=, 0);
}
int main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/aula/preferences", preferences);
  g_test_add_func ("/aula/power", power_policy);
  g_test_add_func ("/aula/process", process_metrics);
  return g_test_run ();
}
