#pragma once
#include <glib.h>

typedef struct { gint64 last, cpu; double percent, rss; } NdUsage;
GKeyFile *nd_options_load (const char *file);
gboolean nd_options_save (GKeyFile *k, const char *file);
guint nd_option (GKeyFile *k, const char *key, guint max, guint fallback);
gboolean nd_is_favorite (GKeyFile *k, const char *id);
void nd_favorite_set (GKeyFile *k, const char *id, gboolean active);
void nd_usage_read (NdUsage *sample);
gboolean nd_on_battery (void);
guint nd_power_profile (guint selected, guint battery, guint enabled);
