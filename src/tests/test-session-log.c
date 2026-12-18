#include "../nd-session-log.h"

#include <glib/gstdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void
test_log_storage (void)
{
  g_autofree char *root = g_dir_make_tmp ("emite-registros-XXXXXX", NULL);
  g_assert_nonnull (root);
  g_setenv ("XDG_STATE_HOME", root, TRUE);
  g_autofree char *directory = nd_session_log_directory ();
  g_assert_cmpint (g_mkdir_with_parents (directory, 0700), ==, 0);
  g_autofree char *other = g_build_filename (directory, "notas.log", NULL);
  g_assert_true (g_file_set_contents (other, "personal", -1, NULL));

  for (guint i = 0; i < 12; i++)
    {
      NdSessionLog *log = nd_session_log_new ();
      g_assert_nonnull (log);
      g_assert_true (nd_session_log_write (log, "sesión=%u", i));
      nd_session_log_free (log);
    }

  pid_t child = fork ();
  g_assert_cmpint (child, >=, 0);
  if (child == 0)
    {
      NdSessionLog *log = nd_session_log_new ();
      _exit (nd_session_log_write (log, "MARCA antes del cierre inesperado") ? 0 : 1);
    }
  int status;
  g_assert_cmpint (waitpid (child, &status, 0), ==, child);
  g_assert_true (WIFEXITED (status) && WEXITSTATUS (status) == 0);
  g_assert_true (g_file_test (other, G_FILE_TEST_IS_REGULAR));
  g_autoptr(GDir) dir = g_dir_open (directory, 0, NULL);
  const char *name;
  guint count = 0;
  gboolean found_marker = FALSE;
  while ((name = g_dir_read_name (dir)))
    {
      if (!g_str_has_prefix (name, "emite-"))
        continue;
      count++;
      g_autofree char *path = g_build_filename (directory, name, NULL);
      GStatBuf info;
      g_assert_cmpint (g_stat (path, &info), ==, 0);
      g_assert_cmpuint (info.st_mode & 0777, ==, 0600);
      g_autofree char *contents = NULL;
      g_assert_true (g_file_get_contents (path, &contents, NULL, NULL));
      found_marker |= strstr (contents, "MARCA antes del cierre inesperado") != NULL;
      g_assert_null (strstr (contents, "sesión=0\n"));
      g_unlink (path);
    }
  g_assert_true (found_marker);
  g_assert_cmpuint (count, ==, 10);
  g_clear_pointer (&dir, g_dir_close);
  /* A clock correction must not unlink the file we are still writing. */
  for (guint i = 0; i < 10; i++)
    {
      g_autofree char *future = g_strdup_printf ("%s/emite-20990101T000000.000000Z-%08x.log", directory, i);
      g_assert_true (g_file_set_contents (future, "future", -1, NULL));
    }
  NdSessionLog *current = nd_session_log_new ();
  g_assert_nonnull (current);
  g_assert_true (nd_session_log_write (current, "current"));
  nd_session_log_free (current);
  dir = g_dir_open (directory, 0, NULL);
  count = 0;
  found_marker = FALSE;
  while ((name = g_dir_read_name (dir)))
    {
      if (!g_str_has_prefix (name, "emite-"))
        continue;
      g_autofree char *path = g_build_filename (directory, name, NULL);
      g_autofree char *contents = NULL;
      g_assert_true (g_file_get_contents (path, &contents, NULL, NULL));
      found_marker |= strstr (contents, "current") != NULL;
      count++;
      g_unlink (path);
    }
  g_assert_true (found_marker);
  g_assert_cmpuint (count, ==, 10);
  g_clear_pointer (&dir, g_dir_close);
  g_unlink (other);
  g_rmdir (directory);
  g_autofree char *app_dir = g_path_get_dirname (directory);
  g_rmdir (app_dir);
  g_rmdir (root);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/diagnostico/archivo-privado-retencion-cierre-inesperado", test_log_storage);
  return g_test_run ();
}
