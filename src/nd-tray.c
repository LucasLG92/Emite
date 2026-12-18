#include "nd-tray.h"

#include <unistd.h>

#define WATCHER_NAME "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"
#define ITEM_IFACE "org.kde.StatusNotifierItem"
#define ITEM_PATH "/StatusNotifierItem"
#define MENU_IFACE "com.canonical.dbusmenu"
#define MENU_PATH "/MenuBar"

struct _NdTray {
  GDBusConnection *bus;
  NdTrayAction callback;
  gpointer data;
  GDBusNodeInfo *item_info, *menu_info;
  guint item_id, menu_id, owner_id, watch_id;
  char *name;
  gboolean active, can_pause, paused, name_owned, watcher_present, registered;
  guint revision, dispatches;
  gboolean disposed;
};

static const char item_xml[] =
  "<node><interface name='org.kde.StatusNotifierItem'>"
  "<method name='Activate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
  "<method name='SecondaryActivate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
  "<method name='ContextMenu'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
  "<method name='Scroll'><arg type='i' direction='in'/><arg type='s' direction='in'/></method>"
  "<property name='Category' type='s' access='read'/><property name='Id' type='s' access='read'/>"
  "<property name='Title' type='s' access='read'/><property name='Status' type='s' access='read'/>"
  "<property name='WindowId' type='u' access='read'/><property name='IconName' type='s' access='read'/>"
  "<property name='IconPixmap' type='a(iiay)' access='read'/><property name='OverlayIconName' type='s' access='read'/>"
  "<property name='OverlayIconPixmap' type='a(iiay)' access='read'/><property name='AttentionIconName' type='s' access='read'/>"
  "<property name='AttentionIconPixmap' type='a(iiay)' access='read'/><property name='AttentionMovieName' type='s' access='read'/>"
  "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/><property name='ItemIsMenu' type='b' access='read'/>"
  "<property name='Menu' type='o' access='read'/><signal name='NewStatus'><arg type='s'/></signal>"
  "</interface></node>";

static const char menu_xml[] =
  "<node><interface name='com.canonical.dbusmenu'>"
  "<method name='GetLayout'><arg type='i' direction='in'/><arg type='i' direction='in'/>"
  "<arg type='as' direction='in'/><arg type='u' direction='out'/><arg type='(ia{sv}av)' direction='out'/></method>"
  "<method name='GetGroupProperties'><arg type='ai' direction='in'/><arg type='as' direction='in'/>"
  "<arg type='a(ia{sv})' direction='out'/></method>"
  "<method name='GetProperty'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='out'/></method>"
  "<method name='Event'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='in'/><arg type='u' direction='in'/></method>"
  "<method name='EventGroup'><arg type='a(isvu)' direction='in'/><arg type='ai' direction='out'/></method>"
  "<method name='AboutToShow'><arg type='i' direction='in'/><arg type='b' direction='out'/></method>"
  "<method name='AboutToShowGroup'><arg type='ai' direction='in'/><arg type='ai' direction='out'/><arg type='ai' direction='out'/></method>"
  "<property name='Version' type='u' access='read'/><property name='TextDirection' type='s' access='read'/>"
  "<property name='Status' type='s' access='read'/><property name='IconThemePath' type='as' access='read'/>"
  "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal>"
  "</interface></node>";

static GVariant *
empty_pixmaps (void)
{
  return g_variant_new_array (G_VARIANT_TYPE ("(iiay)"), NULL, 0);
}

static GVariant *
item_property (GDBusConnection *bus, const char *sender, const char *path,
               const char *iface, const char *name, GError **error, gpointer data)
{
  (void) bus; (void) sender; (void) path; (void) iface; (void) error; (void) data;
  if (g_str_equal (name, "Category")) return g_variant_new_string ("ApplicationStatus");
  if (g_str_equal (name, "Id")) return g_variant_new_string ("emite");
  if (g_str_equal (name, "Title")) return g_variant_new_string ("Emite");
  if (g_str_equal (name, "Status")) return g_variant_new_string ("Active");
  if (g_str_equal (name, "WindowId")) return g_variant_new_uint32 (0);
  if (g_str_equal (name, "IconName")) return g_variant_new_string ("video-display");
  if (g_str_equal (name, "IconPixmap") || g_str_equal (name, "OverlayIconPixmap") ||
      g_str_equal (name, "AttentionIconPixmap")) return empty_pixmaps ();
  if (g_str_equal (name, "OverlayIconName") || g_str_equal (name, "AttentionIconName") ||
      g_str_equal (name, "AttentionMovieName")) return g_variant_new_string ("");
  if (g_str_equal (name, "ToolTip"))
    return g_variant_new ("(s@a(iiay)ss)", "video-display", empty_pixmaps (), "Emite", "Emisión activa");
  if (g_str_equal (name, "ItemIsMenu")) return g_variant_new_boolean (FALSE);
  if (g_str_equal (name, "Menu")) return g_variant_new_object_path (MENU_PATH);
  return NULL;
}

static GVariant *
menu_property (GDBusConnection *bus, const char *sender, const char *path,
               const char *iface, const char *name, GError **error, gpointer data)
{
  (void) bus; (void) sender; (void) path; (void) iface; (void) error; (void) data;
  if (g_str_equal (name, "Version")) return g_variant_new_uint32 (3);
  if (g_str_equal (name, "TextDirection")) return g_variant_new_string ("ltr");
  if (g_str_equal (name, "Status")) return g_variant_new_string ("normal");
  if (g_str_equal (name, "IconThemePath")) return g_variant_new_strv (NULL, 0);
  return NULL;
}

static GVariant *
entry_property (NdTray *tray, int id, const char *name)
{
  static const char *labels[] = { "", "Abrir", "Modo mini", "Pausar", "Detener" };
  if (id < 0 || id > 4) return NULL;
  if (id == 0 && g_str_equal (name, "children-display")) return g_variant_new_string ("submenu");
  if (id > 0 && g_str_equal (name, "label")) return g_variant_new_string (labels[id]);
  if (id > 0 && g_str_equal (name, "enabled"))
    return g_variant_new_boolean (tray->active && (id != 3 || (tray->can_pause && !tray->paused)));
  if (id > 0 && g_str_equal (name, "visible")) return g_variant_new_boolean (TRUE);
  return NULL;
}

static GVariant *
entry_properties (NdTray *tray, int id, GVariant *requested)
{
  static const char *names[] = { "children-display", "label", "enabled", "visible" };
  GVariantBuilder b;
  g_variant_builder_init (&b, G_VARIANT_TYPE ("a{sv}"));
  for (guint i = 0; i < G_N_ELEMENTS (names); i++) {
    gboolean wanted = g_variant_n_children (requested) == 0;
    GVariantIter it;
    const char *s;
    g_variant_iter_init (&it, requested);
    while (g_variant_iter_next (&it, "&s", &s))
      if (g_str_equal (s, names[i])) wanted = TRUE;
    if (wanted) {
      GVariant *v = entry_property (tray, id, names[i]);
      if (v) g_variant_builder_add (&b, "{sv}", names[i], v);
    }
  }
  return g_variant_builder_end (&b);
}

static GVariant *
layout (NdTray *tray, int id, int depth, GVariant *requested)
{
  GVariantBuilder children;
  g_variant_builder_init (&children, G_VARIANT_TYPE ("av"));
  if (id == 0 && depth != 0)
    for (int i = 1; i <= 4; i++)
      g_variant_builder_add (&children, "v", layout (tray, i, depth < 0 ? -1 : depth - 1, requested));
  return g_variant_new ("(i@a{sv}@av)", id, entry_properties (tray, id, requested),
                        g_variant_builder_end (&children));
}

static const char *
action_for_event (NdTray *tray, int id, const char *event)
{
  static const char *actions[] = { NULL, "open", "mini", "pause", "stop" };
  if (!tray->active || !g_str_equal (event, "clicked") || id < 1 || id > 4 ||
      (id == 3 && (!tray->can_pause || tray->paused))) return NULL;
  return actions[id];
}

static void
item_call (GDBusConnection *bus, const char *sender, const char *path, const char *iface,
           const char *method, GVariant *params, GDBusMethodInvocation *inv, gpointer data)
{
  NdTray *tray = data;
  NdTrayAction cb = tray->callback;
  gpointer cb_data = tray->data;
  gboolean activate = tray->active && g_str_equal (method, "Activate");
  (void) bus; (void) sender; (void) path; (void) iface; (void) params;
  g_dbus_method_invocation_return_value (inv, NULL);
  if (activate && cb) cb ("open", cb_data);
}

static void
menu_call (GDBusConnection *bus, const char *sender, const char *path, const char *iface,
           const char *method, GVariant *params, GDBusMethodInvocation *inv, gpointer data)
{
  NdTray *tray = data;
  const char *action = NULL;
  NdTrayAction cb = tray->callback;
  gpointer cb_data = tray->data;
  (void) bus; (void) sender; (void) path; (void) iface;
  if (g_str_equal (method, "GetLayout")) {
    int id, depth;
    GVariant *requested;
    g_variant_get (params, "(ii@as)", &id, &depth, &requested);
    if (id < 0 || id > 4) {
      g_variant_unref (requested);
      g_dbus_method_invocation_return_dbus_error (inv, "com.canonical.dbusmenu.Error.UnknownId", "Unknown menu item");
      return;
    }
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(u@(ia{sv}av))", tray->revision, layout (tray, id, depth, requested)));
    g_variant_unref (requested);
  } else if (g_str_equal (method, "GetGroupProperties")) {
    GVariant *ids, *requested;
    GVariantIter it;
    GVariantBuilder b;
    int id;
    g_variant_get (params, "(@ai@as)", &ids, &requested);
    g_variant_builder_init (&b, G_VARIANT_TYPE ("a(ia{sv})"));
    g_variant_iter_init (&it, ids);
    while (g_variant_iter_next (&it, "i", &id))
      if (id >= 0 && id <= 4) g_variant_builder_add (&b, "(i@a{sv})", id, entry_properties (tray, id, requested));
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(@a(ia{sv}))", g_variant_builder_end (&b)));
    g_variant_unref (ids); g_variant_unref (requested);
  } else if (g_str_equal (method, "GetProperty")) {
    int id;
    const char *name;
    GVariant *v;
    g_variant_get (params, "(i&s)", &id, &name);
    v = entry_property (tray, id, name);
    if (!v) {
      g_dbus_method_invocation_return_dbus_error (inv, "com.canonical.dbusmenu.Error.UnknownProperty", "Unknown menu property");
      return;
    }
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(v)", v));
  } else if (g_str_equal (method, "Event")) {
    int id; const char *event;
    g_variant_get_child (params, 0, "i", &id);
    g_variant_get_child (params, 1, "&s", &event);
    action = action_for_event (tray, id, event);
    g_dbus_method_invocation_return_value (inv, NULL);
  } else if (g_str_equal (method, "EventGroup")) {
    GVariant *events = g_variant_get_child_value (params, 0);
    GVariantIter it; GVariant *entry; GVariantBuilder errors;
    GArray *clicked = g_array_new (FALSE, FALSE, sizeof (int));
    g_variant_builder_init (&errors, G_VARIANT_TYPE ("ai"));
    g_variant_iter_init (&it, events);
    while ((entry = g_variant_iter_next_value (&it))) {
      int id; const char *event;
      g_variant_get_child (entry, 0, "i", &id);
      g_variant_get_child (entry, 1, "&s", &event);
      if (id < 0 || id > 4) g_variant_builder_add (&errors, "i", id);
      else if (g_str_equal (event, "clicked")) g_array_append_val (clicked, id);
      g_variant_unref (entry);
    }
    g_variant_unref (events);
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(@ai)", g_variant_builder_end (&errors)));
    /* A callback may stop or dispose the tray. Re-check before every event. */
    tray->dispatches++;
    for (guint i = 0; i < clicked->len && !tray->disposed; i++) {
      int id = g_array_index (clicked, int, i);
      action = action_for_event (tray, id, "clicked");
      if (action && cb) cb (action, cb_data);
    }
    g_array_unref (clicked);
    tray->dispatches--;
    if (tray->disposed && !tray->dispatches) g_free (tray);
    return;
  } else if (g_str_equal (method, "AboutToShow")) {
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(b)", FALSE));
  } else if (g_str_equal (method, "AboutToShowGroup")) {
    g_dbus_method_invocation_return_value (inv, g_variant_new ("(@ai@ai)",
      g_variant_new_array (G_VARIANT_TYPE_INT32, NULL, 0), g_variant_new_array (G_VARIANT_TYPE_INT32, NULL, 0)));
  }
  if (action && cb) cb (action, cb_data);
}

static const GDBusInterfaceVTable item_vtable = { .method_call = item_call, .get_property = item_property };
static const GDBusInterfaceVTable menu_vtable = { .method_call = menu_call, .get_property = menu_property };

static void
register_watcher (NdTray *tray)
{
  if (!tray->active || !tray->name_owned || !tray->watcher_present || tray->registered) return;
  tray->registered = TRUE;
  g_dbus_connection_call (tray->bus, WATCHER_NAME, WATCHER_PATH, WATCHER_NAME,
      "RegisterStatusNotifierItem", g_variant_new ("(s)", tray->name), NULL,
      G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
}

static void
name_acquired (GDBusConnection *bus, const char *name, gpointer data)
{
  NdTray *tray = data;
  (void) bus; (void) name;
  tray->name_owned = TRUE;
  register_watcher (tray);
}

static void
name_lost (GDBusConnection *bus, const char *name, gpointer data)
{
  NdTray *tray = data;
  (void) bus; (void) name;
  tray->name_owned = FALSE;
  tray->registered = FALSE;
}

static void
watcher_appeared (GDBusConnection *bus, const char *name, const char *owner, gpointer data)
{
  NdTray *tray = data;
  (void) bus; (void) name; (void) owner;
  tray->watcher_present = TRUE;
  tray->registered = FALSE;
  register_watcher (tray);
}

static void
watcher_vanished (GDBusConnection *bus, const char *name, gpointer data)
{
  NdTray *tray = data;
  (void) bus; (void) name;
  tray->watcher_present = FALSE;
  tray->registered = FALSE;
}

NdTray *
nd_tray_new (GDBusConnection *bus, NdTrayAction callback, gpointer data)
{
  static gint serial;
  NdTray *tray;
  if (!bus || g_dbus_connection_is_closed (bus)) return NULL;
  tray = g_new0 (NdTray, 1);
  tray->bus = g_object_ref (bus);
  tray->callback = callback;
  tray->data = data;
  tray->name = g_strdup_printf ("org.kde.StatusNotifierItem.p%u.i%u", (guint) getpid (),
                                (guint) g_atomic_int_add (&serial, 1));
  tray->item_info = g_dbus_node_info_new_for_xml (item_xml, NULL);
  tray->menu_info = g_dbus_node_info_new_for_xml (menu_xml, NULL);
  tray->watch_id = g_bus_watch_name_on_connection (bus, WATCHER_NAME, G_BUS_NAME_WATCHER_FLAGS_NONE,
                                                   watcher_appeared, watcher_vanished, tray, NULL);
  return tray;
}

void
nd_tray_update (NdTray *tray, gboolean active, gboolean can_pause, gboolean paused)
{
  gboolean changed;
  if (!tray || tray->disposed) return;
  active = !!active; can_pause = !!can_pause; paused = !!paused;
  changed = tray->can_pause != can_pause || tray->paused != paused;
  tray->can_pause = can_pause;
  tray->paused = paused;
  if (tray->active != active) {
    tray->active = active;
    if (active) {
      GError *error = NULL;
      tray->item_id = g_dbus_connection_register_object (tray->bus, ITEM_PATH, tray->item_info->interfaces[0], &item_vtable, tray, NULL, &error);
      if (tray->item_id)
        tray->menu_id = g_dbus_connection_register_object (tray->bus, MENU_PATH, tray->menu_info->interfaces[0], &menu_vtable, tray, NULL, &error);
      if (!tray->item_id || !tray->menu_id) {
        g_warning ("Cannot export tray: %s", error ? error->message : "unknown error");
        g_clear_error (&error);
        if (tray->item_id) g_dbus_connection_unregister_object (tray->bus, tray->item_id);
        tray->item_id = 0;
        tray->active = FALSE;
        return;
      }
      tray->owner_id = g_bus_own_name_on_connection (tray->bus, tray->name, G_BUS_NAME_OWNER_FLAGS_NONE,
                                                      name_acquired, name_lost, tray, NULL);
    } else {
      if (tray->owner_id) g_bus_unown_name (tray->owner_id);
      tray->owner_id = 0; tray->name_owned = FALSE; tray->registered = FALSE;
      if (tray->item_id) g_dbus_connection_unregister_object (tray->bus, tray->item_id);
      if (tray->menu_id) g_dbus_connection_unregister_object (tray->bus, tray->menu_id);
      tray->item_id = tray->menu_id = 0;
    }
  } else if (active && changed && tray->menu_id) {
    tray->revision++;
    g_dbus_connection_emit_signal (tray->bus, NULL, MENU_PATH, MENU_IFACE, "LayoutUpdated",
                                    g_variant_new ("(ui)", tray->revision, 0), NULL);
  }
}

void
nd_tray_free (NdTray *tray)
{
  if (!tray || tray->disposed) return;
  nd_tray_update (tray, FALSE, FALSE, FALSE);
  tray->disposed = TRUE;
  if (tray->watch_id) g_bus_unwatch_name (tray->watch_id);
  g_dbus_node_info_unref (tray->item_info);
  g_dbus_node_info_unref (tray->menu_info);
  g_object_unref (tray->bus);
  g_free (tray->name);
  if (!tray->dispatches) g_free (tray);
}
