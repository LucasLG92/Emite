#include <gio/gio.h>
#include "../nd-tray.h"

#define WATCHER "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"
#define ITEM_PATH "/StatusNotifierItem"
#define ITEM_IFACE "org.kde.StatusNotifierItem"
#define MENU_PATH "/MenuBar"
#define MENU_IFACE "com.canonical.dbusmenu"

typedef struct {
  GTestDBus *daemon;
  GDBusConnection *server, *client;
  GDBusNodeInfo *watcher_info;
  guint watcher_id;
  char *service;
  char *action;
  guint calls;
} Fixture;

static void
watcher_call (GDBusConnection *bus, const char *sender, const char *path,
              const char *iface, const char *method, GVariant *params,
              GDBusMethodInvocation *invocation, gpointer data)
{
  Fixture *f = data;
  (void) bus; (void) sender; (void) path; (void) iface;
  g_assert_cmpstr (method, ==, "RegisterStatusNotifierItem");
  g_free (f->service);
  g_variant_get (params, "(s)", &f->service);
  g_dbus_method_invocation_return_value (invocation, NULL);
}

static const GDBusInterfaceVTable watcher_vtable = { .method_call = watcher_call };

static void
setup (Fixture *f, gconstpointer unused)
{
  GError *error = NULL;
  GVariant *reply;
  const char *address;
  (void) unused;
  f->daemon = g_test_dbus_new (G_TEST_DBUS_NONE);
  g_test_dbus_up (f->daemon);
  address = g_test_dbus_get_bus_address (f->daemon);
  f->server = g_dbus_connection_new_for_address_sync (address,
      G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
      NULL, NULL, &error);
  g_assert_no_error (error);
  f->client = g_dbus_connection_new_for_address_sync (address,
      G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
      NULL, NULL, &error);
  g_assert_no_error (error);
  f->watcher_info = g_dbus_node_info_new_for_xml (
      "<node><interface name='org.kde.StatusNotifierWatcher'>"
      "<method name='RegisterStatusNotifierItem'><arg type='s' direction='in'/></method>"
      "</interface></node>", &error);
  g_assert_no_error (error);
  f->watcher_id = g_dbus_connection_register_object (f->client, WATCHER_PATH,
      f->watcher_info->interfaces[0], &watcher_vtable, f, NULL, &error);
  g_assert_no_error (error);
  reply = g_dbus_connection_call_sync (f->client, "org.freedesktop.DBus", "/org/freedesktop/DBus",
      "org.freedesktop.DBus", "RequestName", g_variant_new ("(su)", WATCHER, 0u),
      G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);
  g_assert_no_error (error);
  g_variant_unref (reply);
}

static void
teardown (Fixture *f, gconstpointer unused)
{
  (void) unused;
  g_dbus_connection_unregister_object (f->client, f->watcher_id);
  g_dbus_node_info_unref (f->watcher_info);
  g_dbus_connection_close_sync (f->server, NULL, NULL);
  g_dbus_connection_close_sync (f->client, NULL, NULL);
  g_clear_object (&f->server);
  g_clear_object (&f->client);
  g_test_dbus_down (f->daemon);
  g_object_unref (f->daemon);
  g_free (f->service);
  g_free (f->action);
}

static void
on_action (const char *action, gpointer data)
{
  Fixture *f = data;
  g_free (f->action);
  f->action = g_strdup (action);
  f->calls++;
}

static void
wait_service (Fixture *f)
{
  gint64 deadline = g_get_monotonic_time () + 3 * G_TIME_SPAN_SECOND;
  while (!f->service && g_get_monotonic_time () < deadline) {
    while (g_main_context_iteration (NULL, FALSE));
    g_usleep (1000);
  }
  g_assert_nonnull (f->service);
}

typedef struct { GVariant *reply; GError *error; gboolean done; } Result;
static void
call_done (GObject *source, GAsyncResult *async, gpointer data)
{
  Result *r = data;
  r->reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), async, &r->error);
  r->done = TRUE;
}

static GVariant *
call (Fixture *f, const char *path, const char *iface, const char *method, GVariant *params)
{
  Result r = { 0 };
  g_dbus_connection_call (f->client, f->service, path, iface, method, params, NULL,
      G_DBUS_CALL_FLAGS_NONE, 3000, NULL, call_done, &r);
  while (!r.done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_no_error (r.error);
  return r.reply;
}

static void
test_activation (Fixture *f, gconstpointer unused)
{
  NdTray *tray;
  GVariant *reply;
  (void) unused;
  tray = nd_tray_new (f->server, on_action, f);
  g_assert_nonnull (tray);
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  wait_service (f);
  reply = call (f, ITEM_PATH, ITEM_IFACE, "Activate", g_variant_new ("(ii)", 0, 0));
  g_variant_unref (reply);
  g_assert_cmpstr (f->action, ==, "open");
  nd_tray_free (tray);
}

static void
event (Fixture *f, int id, const char *kind)
{
  GVariant *reply = call (f, MENU_PATH, MENU_IFACE, "Event",
      g_variant_new ("(isvu)", id, kind, g_variant_new_int32 (0), 0u));
  g_variant_unref (reply);
}

static gboolean
enabled (Fixture *f, int id)
{
  GVariant *reply = call (f, MENU_PATH, MENU_IFACE, "GetProperty",
                           g_variant_new ("(is)", id, "enabled"));
  GVariant *value;
  gboolean result;
  g_variant_get (reply, "(v)", &value);
  result = g_variant_get_boolean (value);
  g_variant_unref (value);
  g_variant_unref (reply);
  return result;
}

static void
test_menu_and_pause_safety (Fixture *f, gconstpointer unused)
{
  NdTray *tray = nd_tray_new (f->server, on_action, f);
  GVariant *reply, *layout, *children;
  guint revision;
  (void) unused;
  nd_tray_update (tray, TRUE, FALSE, FALSE);
  wait_service (f);
  reply = call (f, MENU_PATH, MENU_IFACE, "GetLayout",
      g_variant_new ("(ii@as)", 0, -1, g_variant_new_strv (NULL, 0)));
  g_variant_get (reply, "(u@(ia{sv}av))", &revision, &layout);
  children = g_variant_get_child_value (layout, 2);
  g_assert_cmpuint (g_variant_n_children (children), ==, 4);
  g_variant_unref (children); g_variant_unref (layout); g_variant_unref (reply);
  g_assert_false (enabled (f, 3));
  event (f, 3, "clicked");
  g_assert_cmpuint (f->calls, ==, 0);
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  g_assert_true (enabled (f, 3));
  event (f, 3, "clicked");
  g_assert_cmpstr (f->action, ==, "pause");
  g_assert_cmpuint (f->calls, ==, 1);
  nd_tray_update (tray, TRUE, TRUE, TRUE);
  g_assert_false (enabled (f, 3));
  event (f, 3, "clicked");
  event (f, 3, "hovered");
  event (f, 99, "clicked");
  g_assert_cmpuint (f->calls, ==, 1);
  event (f, 1, "clicked"); g_assert_cmpstr (f->action, ==, "open");
  event (f, 2, "clicked"); g_assert_cmpstr (f->action, ==, "mini");
  event (f, 4, "clicked"); g_assert_cmpstr (f->action, ==, "stop");
  g_assert_cmpuint (f->calls, ==, 4);
  nd_tray_free (tray);
}

static void
test_event_group (Fixture *f, gconstpointer unused)
{
  NdTray *tray = nd_tray_new (f->server, on_action, f);
  GVariantBuilder events;
  GVariant *reply;
  (void) unused;
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  wait_service (f);
  g_variant_builder_init (&events, G_VARIANT_TYPE ("a(isvu)"));
  g_variant_builder_add (&events, "(isvu)", 1, "clicked", g_variant_new_int32 (0), 0u);
  g_variant_builder_add (&events, "(isvu)", 2, "clicked", g_variant_new_int32 (0), 0u);
  reply = call (f, MENU_PATH, MENU_IFACE, "EventGroup", g_variant_new ("(@a(isvu))", g_variant_builder_end (&events)));
  g_variant_unref (reply);
  g_assert_cmpuint (f->calls, ==, 2);
  g_assert_cmpstr (f->action, ==, "mini");
  nd_tray_free (tray);
}

typedef struct { Fixture *fixture; NdTray *tray; } FreeOnAction;
static void
free_on_action (const char *action, gpointer data)
{
  FreeOnAction *state = data;
  on_action (action, state->fixture);
  nd_tray_free (state->tray);
  state->tray = NULL;
}

static void
test_group_disposal (Fixture *f, gconstpointer unused)
{
  FreeOnAction state = { f, NULL };
  GVariantBuilder events;
  GVariant *reply;
  (void) unused;
  state.tray = nd_tray_new (f->server, free_on_action, &state);
  nd_tray_update (state.tray, TRUE, TRUE, FALSE);
  wait_service (f);
  g_variant_builder_init (&events, G_VARIANT_TYPE ("a(isvu)"));
  g_variant_builder_add (&events, "(isvu)", 4, "clicked", g_variant_new_int32 (0), 0u);
  g_variant_builder_add (&events, "(isvu)", 2, "clicked", g_variant_new_int32 (0), 0u);
  reply = call (f, MENU_PATH, MENU_IFACE, "EventGroup", g_variant_new ("(@a(isvu))", g_variant_builder_end (&events)));
  g_variant_unref (reply);
  g_assert_null (state.tray);
  g_assert_cmpuint (f->calls, ==, 1);
  g_assert_cmpstr (f->action, ==, "stop");
}

static void
watcher_request (Fixture *f, const char *method)
{
  GError *error = NULL;
  GVariant *reply;
  if (g_str_equal (method, "ReleaseName"))
    reply = g_dbus_connection_call_sync (f->client, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        method, g_variant_new ("(s)", WATCHER), G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);
  else
    reply = g_dbus_connection_call_sync (f->client, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        method, g_variant_new ("(su)", WATCHER, 0u), G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);
  g_assert_no_error (error);
  g_variant_unref (reply);
}

static void
test_watcher_restart (Fixture *f, gconstpointer unused)
{
  NdTray *tray = nd_tray_new (f->server, on_action, f);
  GVariant *reply;
  (void) unused;
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  wait_service (f);
  watcher_request (f, "ReleaseName");
  g_clear_pointer (&f->service, g_free);
  watcher_request (f, "RequestName");
  wait_service (f);
  reply = call (f, ITEM_PATH, ITEM_IFACE, "Activate", g_variant_new ("(ii)", 0, 0));
  g_variant_unref (reply);
  g_assert_cmpstr (f->action, ==, "open");
  nd_tray_free (tray);
}

static gboolean
name_has_owner (Fixture *f)
{
  GError *error = NULL;
  gboolean owned;
  GVariant *reply = g_dbus_connection_call_sync (f->client, "org.freedesktop.DBus", "/org/freedesktop/DBus",
      "org.freedesktop.DBus", "NameHasOwner", g_variant_new ("(s)", f->service),
      G_VARIANT_TYPE ("(b)"), G_DBUS_CALL_FLAGS_NONE, 1000, NULL, &error);
  g_assert_no_error (error);
  g_variant_get (reply, "(b)", &owned);
  g_variant_unref (reply);
  return owned;
}

static void
assert_item_unavailable (Fixture *f)
{
  Result r = { 0 };
  g_dbus_connection_call (f->client, g_dbus_connection_get_unique_name (f->server),
      ITEM_PATH, ITEM_IFACE, "Activate", g_variant_new ("(ii)", 0, 0), NULL,
      G_DBUS_CALL_FLAGS_NONE, 3000, NULL, call_done, &r);
  while (!r.done) g_main_context_iteration (NULL, TRUE);
  g_assert_null (r.reply);
  g_assert_nonnull (r.error);
  g_clear_error (&r.error);
  g_assert_cmpuint (f->calls, ==, 0);
}

static void
test_lifecycle (Fixture *f, gconstpointer unused)
{
  NdTray *tray;
  gint64 deadline;
  (void) unused;
  nd_tray_update (NULL, TRUE, TRUE, FALSE);
  nd_tray_free (NULL);
  g_assert_null (nd_tray_new (NULL, on_action, f));
  tray = nd_tray_new (f->server, on_action, f);
  while (g_main_context_iteration (NULL, FALSE));
  g_assert_null (f->service);
  assert_item_unavailable (f);
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  wait_service (f);
  g_assert_true (name_has_owner (f));
  nd_tray_update (tray, FALSE, TRUE, FALSE);
  deadline = g_get_monotonic_time () + 3 * G_TIME_SPAN_SECOND;
  while (name_has_owner (f) && g_get_monotonic_time () < deadline) {
    while (g_main_context_iteration (NULL, FALSE));
    g_usleep (1000);
  }
  g_assert_false (name_has_owner (f));
  assert_item_unavailable (f);
  g_clear_pointer (&f->service, g_free);
  nd_tray_update (tray, TRUE, TRUE, FALSE);
  wait_service (f);
  g_assert_true (name_has_owner (f));
  nd_tray_free (tray);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/tray/activation", Fixture, NULL, setup, test_activation, teardown);
  g_test_add ("/tray/menu-and-pause-safety", Fixture, NULL, setup, test_menu_and_pause_safety, teardown);
  g_test_add ("/tray/event-group", Fixture, NULL, setup, test_event_group, teardown);
  g_test_add ("/tray/group-disposal", Fixture, NULL, setup, test_group_disposal, teardown);
  g_test_add ("/tray/watcher-restart", Fixture, NULL, setup, test_watcher_restart, teardown);
  g_test_add ("/tray/lifecycle", Fixture, NULL, setup, test_lifecycle, teardown);
  return g_test_run ();
}
