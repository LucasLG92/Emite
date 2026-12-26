#pragma once

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <glib.h>
#include <glib/gstdio.h>

/* Owned by the producer and accessed on its server's main context. */
typedef struct
{
  GBytes *playlist;
  GStatBuf stat;
  guint generation;
  guint64 sequence_base;
  guint64 next;
} NdPlaylistCache;

static inline void
nd_playlist_cache_clear (NdPlaylistCache *cache)
{
  g_clear_pointer (&cache->playlist, g_bytes_unref);
}

static inline gboolean
nd_playlist_same_file (const GStatBuf *a, const GStatBuf *b)
{
  return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
         a->st_size == b->st_size &&
         a->st_mtim.tv_sec == b->st_mtim.tv_sec && a->st_mtim.tv_nsec == b->st_mtim.tv_nsec &&
         a->st_ctim.tv_sec == b->st_ctim.tv_sec && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
}

/* Callers own a reference to the immutable snapshot. In-flight HTTP responses
 * can finish even if the encoder has since published another playlist.
 * Recheck effective read permission even on hits, without opening the file.
 * A different inode or a rewritten file always invalidates cached data. */
static inline GBytes *
nd_playlist_cache_read (NdPlaylistCache *cache, const char *path, guint generation,
                        guint64 sequence_base, guint64 *next_sequence)
{
  GStatBuf before, after;
  if (faccessat (AT_FDCWD, path, R_OK, AT_EACCESS) != 0 ||
      g_stat (path, &before) != 0 || !S_ISREG (before.st_mode))
    {
      nd_playlist_cache_clear (cache);
      return NULL;
    }
  if (cache->playlist && cache->generation == generation &&
      cache->sequence_base == sequence_base && nd_playlist_same_file (&cache->stat, &before))
    {
      *next_sequence = MAX (*next_sequence, cache->next);
      return g_bytes_ref (cache->playlist);
    }
  nd_playlist_cache_clear (cache);
  g_autofree char *body = NULL;
  if (!g_file_get_contents (path, &body, NULL, NULL) ||
      g_stat (path, &after) != 0 || !nd_playlist_same_file (&before, &after))
    return NULL;
  const char *first = strstr (body, "#EXTINF:");
  if (!first)
    return NULL;
  const char *prefix = "#EXT-X-MEDIA-SEQUENCE:";
  char *sequence = strstr (body, prefix);
  if (!sequence || sequence >= first)
    return NULL;
  char *end = NULL;
  const char *number = sequence + strlen (prefix);
  if (!g_ascii_isdigit (*number))
    return NULL;
  errno = 0;
  guint64 local = g_ascii_strtoull (number, &end, 10);
  if (errno == ERANGE || (*end != '\n' && *end != '\r') || local > G_MAXUINT64 - sequence_base)
    return NULL;
  guint64 next = sequence_base + local;
  for (const char *entry = first; entry; entry = strstr (entry + 1, "#EXTINF:"))
    {
      if (next == G_MAXUINT64)
        return NULL;
      next++;
    }
  *next_sequence = MAX (*next_sequence, next);
  if (generation)
    {
      GString *out = g_string_new_len (body, sequence - body);
      g_string_append_printf (out, "%s%" G_GUINT64_FORMAT, prefix, sequence_base + local);
      g_string_append_len (out, end, first - end);
      g_string_append_printf (out, "#EXT-X-DISCONTINUITY-SEQUENCE:%u\n", generation - (local == 0));
      if (local == 0)
        g_string_append (out, "#EXT-X-DISCONTINUITY\n");
      g_string_append (out, first);
      g_free (body);
      body = g_string_free (out, FALSE);
    }
  gsize length = strlen (body);
  cache->playlist = g_bytes_new_take (g_steal_pointer (&body), length);
  cache->stat = after;
  cache->generation = generation;
  cache->sequence_base = sequence_base;
  cache->next = next;
  return g_bytes_ref (cache->playlist);
}
