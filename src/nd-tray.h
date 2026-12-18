#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _NdTray NdTray;
typedef void (*NdTrayAction) (const char *action, gpointer data);

/* Call on the bus connection's thread-default main context. The callback must
 * implement "pause" as pause-only, never as a pause/resume toggle, and publish
 * the resulting state promptly through nd_tray_update(). The caller owns bus
 * and data; the tray holds its own reference to bus. */
NdTray *nd_tray_new (GDBusConnection *bus, NdTrayAction callback, gpointer data);
void nd_tray_update (NdTray *tray, gboolean active, gboolean can_pause, gboolean paused);
void nd_tray_free (NdTray *tray);

G_END_DECLS
