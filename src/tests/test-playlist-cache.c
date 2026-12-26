#include <glib.h>
#include <glib/gstdio.h>
#include "../nd-playlist-cache.h"

static void
test_repeated (void)
{
  g_autofree char *dir = g_dir_make_tmp ("playlist-test-XXXXXX", NULL);
  g_autofree char *path = g_build_filename (dir, "video.m3u8", NULL);
  const char *body = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:2\n#EXTINF:2,\na.ts\n#EXTINF:2,\nb.ts\n";
  g_assert_true (g_file_set_contents (path, body, -1, NULL));
  NdPlaylistCache cache = { 0 };
  guint64 next = 0;
  g_autoptr(GBytes) first = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (first, NULL), ==, body);
  g_assert_cmpuint (next, ==, 4);
  next = 10;
  g_autoptr(GBytes) second = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (second, NULL), ==, body);
  g_assert_true (first == second);
  g_assert_cmpuint (g_bytes_get_size (first), ==, strlen (body));
  g_assert_cmpuint (next, ==, 10);
  nd_playlist_cache_clear (&cache);
  g_assert_cmpmem (g_bytes_get_data (first, NULL), g_bytes_get_size (first), body, strlen (body));
  g_assert_cmpint (g_unlink (path), ==, 0);
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

static void
test_invalidation (void)
{
  g_autofree char *dir = g_dir_make_tmp ("playlist-test-XXXXXX", NULL);
  g_autofree char *path = g_build_filename (dir, "video.m3u8", NULL);
  const char *a = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:1\n#EXTINF:2,\na.ts\n";
  const char *b = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:3\n#EXTINF:2,\nb.ts\n";
  NdPlaylistCache cache = { 0 };
  guint64 next = 0;
  g_assert_true (g_file_set_contents (path, a, -1, NULL));
  g_autoptr(GBytes) value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, a);

  /* Replace with a different inode but the same size and mtime. */
  GStatBuf old;
  g_assert_cmpint (g_stat (path, &old), ==, 0);
  g_autofree char *replacement = g_build_filename (dir, "replacement", NULL);
  g_assert_true (g_file_set_contents (replacement, b, -1, NULL));
  struct timespec times[2] = { old.st_atim, old.st_mtim };
  g_assert_cmpint (utimensat (AT_FDCWD, replacement, times, 0), ==, 0);
  g_assert_cmpint (g_rename (replacement, path), ==, 0);
  g_clear_pointer (&value, g_bytes_unref);
  value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, b);
  g_assert_cmpuint (next, ==, 4);

  /* In-place, same length, mtime differs only in its nanoseconds. */
  GStatBuf current;
  g_assert_cmpint (g_stat (path, &current), ==, 0);
  int fd = g_open (path, O_WRONLY | O_TRUNC, 0);
  g_assert_cmpint (fd, >=, 0);
  g_assert_cmpint (write (fd, a, strlen (a)), ==, (ssize_t) strlen (a));
  g_assert_cmpint (close (fd), ==, 0);
  times[0] = current.st_atim;
  times[1] = current.st_mtim;
  times[1].tv_nsec = (times[1].tv_nsec + 1) % 1000000000;
  g_assert_cmpint (utimensat (AT_FDCWD, path, times, 0), ==, 0);
  g_clear_pointer (&value, g_bytes_unref);
  value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, a);
  g_assert_cmpuint (next, ==, 4); /* Never regresses. */

  g_assert_true (g_file_set_contents (path, "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:bad\n#EXTINF:2,\na.ts\n", -1, NULL));
  g_assert_null (nd_playlist_cache_read (&cache, path, 0, 0, &next));
  g_assert_null (cache.playlist);
  g_assert_true (g_file_set_contents (path, "#EXTM3U\n", -1, NULL));
  g_clear_pointer (&value, g_bytes_unref);
  g_assert_null (nd_playlist_cache_read (&cache, path, 0, 0, &next));
  g_assert_cmpint (g_unlink (path), ==, 0);
  g_assert_null (nd_playlist_cache_read (&cache, path, 0, 0, &next));
  g_assert_true (g_file_set_contents (path, b, -1, NULL));
  value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, b);
  g_assert_cmpint (g_unlink (path), ==, 0);
  g_assert_null (nd_playlist_cache_read (&cache, path, 0, 0, &next));
  nd_playlist_cache_clear (&cache);
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

static void
test_generation_and_base (void)
{
  g_autofree char *dir = g_dir_make_tmp ("playlist-test-XXXXXX", NULL);
  g_autofree char *path = g_build_filename (dir, "video.m3u8", NULL);
  const char *body = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:0\n#EXTINF:2,\na.ts\n";
  NdPlaylistCache cache = { 0 };
  guint64 next = 0;
  g_assert_true (g_file_set_contents (path, body, -1, NULL));
  g_autoptr(GBytes) value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, body);
  g_clear_pointer (&value, g_bytes_unref);
  value = nd_playlist_cache_read (&cache, path, 2, 10, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:10\n"
                   "#EXT-X-DISCONTINUITY-SEQUENCE:1\n#EXT-X-DISCONTINUITY\n#EXTINF:2,\na.ts\n");
  g_assert_cmpuint (next, ==, 11);
  g_clear_pointer (&value, g_bytes_unref);
  value = nd_playlist_cache_read (&cache, path, 2, 20, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:20\n"
                   "#EXT-X-DISCONTINUITY-SEQUENCE:1\n#EXT-X-DISCONTINUITY\n#EXTINF:2,\na.ts\n");
  g_assert_cmpuint (next, ==, 21);
  g_assert_true (g_file_set_contents (path, "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:5\n#EXTINF:2,\na.ts\n", -1, NULL));
  g_clear_pointer (&value, g_bytes_unref);
  value = nd_playlist_cache_read (&cache, path, 2, 20, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:25\n"
                   "#EXT-X-DISCONTINUITY-SEQUENCE:2\n#EXTINF:2,\na.ts\n");
  g_assert_cmpuint (next, ==, 26);
  g_assert_true (g_file_set_contents (path, "#EXTM3U\n#EXTINF:2,\na.ts\n", -1, NULL));
  g_clear_pointer (&value, g_bytes_unref);
  g_assert_null (nd_playlist_cache_read (&cache, path, 2, 20, &next));
  g_assert_cmpuint (next, ==, 26);
  nd_playlist_cache_clear (&cache);
  g_assert_null (cache.playlist);
  g_assert_cmpint (g_unlink (path), ==, 0);
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

static void
test_read_permission (void)
{
  if (geteuid () == 0)
    {
      g_test_skip ("root bypasses file permissions");
      return;
    }
  g_autofree char *dir = g_dir_make_tmp ("playlist-test-XXXXXX", NULL);
  g_autofree char *path = g_build_filename (dir, "video.m3u8", NULL);
  const char *body = "#EXTM3U\n#EXT-X-MEDIA-SEQUENCE:0\n#EXTINF:2,\na.ts\n";
  NdPlaylistCache cache = { 0 };
  guint64 next = 0;
  g_assert_true (g_file_set_contents (path, body, -1, NULL));
  g_autoptr(GBytes) value = nd_playlist_cache_read (&cache, path, 0, 0, &next);
  g_assert_cmpstr (g_bytes_get_data (value, NULL), ==, body);
  g_assert_cmpint (g_chmod (path, 0), ==, 0);
  g_assert_null (nd_playlist_cache_read (&cache, path, 0, 0, &next));
  g_assert_cmpint (g_chmod (path, 0600), ==, 0);
  nd_playlist_cache_clear (&cache);
  g_assert_cmpint (g_unlink (path), ==, 0);
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

static void
test_metadata_keys (void)
{
  GStatBuf a = { 0 }, b = { 0 };
  a.st_dev = b.st_dev = 1;
  a.st_ino = b.st_ino = 2;
  a.st_size = b.st_size = 100;
  a.st_mtim.tv_sec = b.st_mtim.tv_sec = 123;
  a.st_mtim.tv_nsec = b.st_mtim.tv_nsec = 456;
  a.st_ctim.tv_sec = b.st_ctim.tv_sec = 321;
  a.st_ctim.tv_nsec = b.st_ctim.tv_nsec = 654;
  g_assert_true (nd_playlist_same_file (&a, &b));
  b.st_ino++; g_assert_false (nd_playlist_same_file (&a, &b)); b.st_ino--;
  b.st_size++; g_assert_false (nd_playlist_same_file (&a, &b)); b.st_size--;
  b.st_mtim.tv_nsec++; g_assert_false (nd_playlist_same_file (&a, &b)); b.st_mtim.tv_nsec--;
  b.st_mtim.tv_sec++; g_assert_false (nd_playlist_same_file (&a, &b)); b.st_mtim.tv_sec--;
  b.st_ctim.tv_nsec++; g_assert_false (nd_playlist_same_file (&a, &b)); b.st_ctim.tv_nsec--;
  b.st_dev++; g_assert_false (nd_playlist_same_file (&a, &b));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/playlist/repeated", test_repeated);
  g_test_add_func ("/playlist/invalidation", test_invalidation);
  g_test_add_func ("/playlist/generation-base", test_generation_and_base);
  g_test_add_func ("/playlist/metadata-keys", test_metadata_keys);
  g_test_add_func ("/playlist/permission", test_read_permission);
  return g_test_run ();
}
