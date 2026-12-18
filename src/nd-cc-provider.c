/* nd-cc-provider.c
 *
 * Copyright 2022 Christian Glombek <lorbus@fedoraproject.org>
 * Copyright 2022 Anupam Kumar <kyteinsky@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <avahi-gobject/ga-service-browser.h>
#include <avahi-gobject/ga-service-resolver.h>
#include <avahi-common/address.h>
#include <avahi-common/malloc.h>
#include "gnome-network-displays-config.h"
#include "nd-cc-provider.h"
#include "nd-sink.h"
#include "nd-cc-sink.h"

struct _NdCCProvider
{
  GObject        parent_instance;

  GaServiceBrowser *browser;
  GHashTable       *resolvers;
  GaClient      *avahi_client;

  GSocketClient *signalling_client;

  gboolean       discover;
};

enum {
  PROP_CLIENT = 1,

  PROP_DISCOVER,

  PROP_LAST = PROP_DISCOVER,
};

static void nd_cc_provider_provider_iface_init (NdProviderIface *iface);
static GList *nd_cc_provider_provider_get_sinks (NdProvider *provider);

G_DEFINE_TYPE_EXTENDED (NdCCProvider, nd_cc_provider, G_TYPE_OBJECT, 0,
                        G_IMPLEMENT_INTERFACE (ND_TYPE_PROVIDER,
                                               nd_cc_provider_provider_iface_init);
                       )

static GParamSpec *props[PROP_LAST] = {
  NULL,
};

static void
nd_cc_provider_get_property (GObject    *object,
                             guint       prop_id,
                             GValue     *value,
                             GParamSpec *pspec)
{
  NdCCProvider *provider = ND_CC_PROVIDER (object);

  switch (prop_id)
    {
    case PROP_CLIENT:
      g_value_set_object (value, provider->avahi_client);
      break;

    case PROP_DISCOVER:
      g_value_set_boolean (value, provider->discover);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}

static void
nd_cc_provider_set_property (GObject      *object,
                             guint         prop_id,
                             const GValue *value,
                             GParamSpec   *pspec)
{
  NdCCProvider *provider = ND_CC_PROVIDER (object);

  switch (prop_id)
    {
    case PROP_CLIENT:
      /* Construct only */
      provider->avahi_client = g_value_dup_object (value);
      break;

    case PROP_DISCOVER:
      provider->discover = g_value_get_boolean (value);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}

static void
nd_cc_provider_finalize (GObject *object)
{
  NdCCProvider *provider = ND_CC_PROVIDER (object);

  g_clear_object (&provider->browser);
  g_clear_pointer (&provider->resolvers, g_hash_table_unref);
  g_clear_object (&provider->avahi_client);
  g_clear_object (&provider->signalling_client);

  G_OBJECT_CLASS (nd_cc_provider_parent_class)->finalize (object);
}

static void
nd_cc_provider_class_init (NdCCProviderClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->get_property = nd_cc_provider_get_property;
  object_class->set_property = nd_cc_provider_set_property;
  object_class->finalize = nd_cc_provider_finalize;

  props[PROP_CLIENT] =
    g_param_spec_object ("client", "Client",
                         "The AvahiClient used to find sinks.",
                         GA_TYPE_CLIENT,
                         G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, PROP_LAST, props);

  g_object_class_override_property (object_class, PROP_DISCOVER, "discover");
}

static char *
txt_value (AvahiStringList *txt, const char *key)
{
  AvahiStringList *item = avahi_string_list_find (txt, key);
  char *value = NULL;
  size_t size = 0;
  if (!item || avahi_string_list_get_pair (item, NULL, &value, &size) != 0)
    return NULL;
  char *clean = value && size ? g_utf8_make_valid (value, size) : NULL;
  avahi_free (value);
  return clean;
}

static void
remove_resolved_sink (NdCCProvider *provider, GaServiceResolver *resolver)
{
  g_autoptr(NdCCSink) sink = g_object_steal_data (G_OBJECT (resolver), "pizarra-cast-sink");
  if (sink)
    g_signal_emit_by_name (provider, "sink-removed", sink);
}

static void
resolver_found_cb (GaServiceResolver *resolver, AvahiIfIndex iface, GaProtocol protocol,
                   const gchar *name, const gchar *type, const gchar *domain,
                   const gchar *hostname, const AvahiAddress *address, gint port,
                   AvahiStringList *txt, GaLookupResultFlags flags, NdCCProvider *provider)
{
  char ip[AVAHI_ADDRESS_STR_MAX];
  if (address->proto != AVAHI_PROTO_INET || port < 1 || port > G_MAXUINT16 ||
      !avahi_address_snprint (ip, sizeof ip, address))
    return;
  g_autofree char *name_text = txt_value (txt, "fn");
  g_autofree char *model = txt_value (txt, "md");
  g_autofree char *cast_id = txt_value (txt, "id");
  g_autofree char *display = name_text && model ? g_strdup_printf ("%s - %s", name_text, model) :
    g_utf8_make_valid (name_text ? name_text : name, -1);

  NdCCSink *previous = g_object_get_data (G_OBJECT (resolver), "pizarra-cast-sink");
  if (previous)
    {
      g_autofree char *old_ip = NULL;
      g_autofree char *old_display = NULL;
      guint old_port = GPOINTER_TO_UINT (g_object_get_data (G_OBJECT (resolver), "pizarra-cast-port"));
      g_object_get (previous, "ip", &old_ip, "display-name", &old_display, NULL);
      if (old_port == (guint) port && g_strcmp0 (old_ip, ip) == 0 && g_strcmp0 (old_display, display) == 0 &&
          g_strcmp0 (g_object_get_data (G_OBJECT (previous), "pizarra-cast-id"), cast_id) == 0)
        return;
      remove_resolved_sink (provider, resolver);
    }

  NdCCSink *sink = nd_cc_sink_new_full (provider->signalling_client, (gchar *) name, ip, display, iface, port);
  g_object_set_data_full (G_OBJECT (sink), "pizarra-cast-id", g_steal_pointer (&cast_id), g_free);
  g_object_set_data (G_OBJECT (resolver), "pizarra-cast-port", GUINT_TO_POINTER (port));
  g_object_set_data_full (G_OBJECT (resolver), "pizarra-cast-sink", sink, g_object_unref);
  g_debug ("NdCCProvider: %s at %s:%d on interface %i", display, ip, port, iface);
  g_signal_emit_by_name (provider, "sink-added", sink);
}

static void
resolver_failure_cb (GaServiceResolver *resolver, GError *error, NdCCProvider *provider)
{
  g_debug ("NdCCProvider: Could not resolve Cast service: %s", error->message);
  remove_resolved_sink (provider, resolver);
}

static char *
service_key (AvahiIfIndex iface, GaProtocol protocol, const char *name, const char *domain)
{
  return g_strdup_printf ("%d:%d:%s:%s", iface, protocol, domain, name);
}

static void
service_added_cb (GaServiceBrowser *browser, AvahiIfIndex iface, GaProtocol protocol,
                  const gchar *name, const gchar *type, const gchar *domain,
                  GaLookupResultFlags flags, NdCCProvider *provider)
{
  g_autofree char *key = service_key (iface, protocol, name, domain);
  if (g_hash_table_contains (provider->resolvers, key))
    return;
  GaServiceResolver *resolver = ga_service_resolver_new (iface, protocol, name, type, domain,
                                                        AVAHI_PROTO_INET, GA_LOOKUP_NO_FLAGS);
  g_signal_connect_object (resolver, "found", G_CALLBACK (resolver_found_cb), provider, 0);
  g_signal_connect_object (resolver, "failure", G_CALLBACK (resolver_failure_cb), provider, 0);
  g_autoptr(GError) error = NULL;
  if (ga_service_resolver_attach (resolver, provider->avahi_client, &error))
    g_hash_table_insert (provider->resolvers, g_steal_pointer (&key), resolver);
  else
    {
      g_debug ("NdCCProvider: Failed to attach Cast resolver: %s", error->message);
      g_object_unref (resolver);
    }
}

static void
service_removed_cb (GaServiceBrowser *browser, AvahiIfIndex iface, GaProtocol protocol,
                    const gchar *name, const gchar *type, const gchar *domain,
                    GaLookupResultFlags flags, NdCCProvider *provider)
{
  g_autofree char *key = service_key (iface, protocol, name, domain);
  GaServiceResolver *resolver = g_hash_table_lookup (provider->resolvers, key);
  if (resolver)
    {
      remove_resolved_sink (provider, resolver);
      g_hash_table_remove (provider->resolvers, key);
    }
}

static void
nd_cc_provider_init (NdCCProvider *provider)
{
  provider->discover = TRUE;
  provider->resolvers = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  provider->signalling_client = g_socket_client_new ();
}

/******************************************************************
* NdProvider interface implementation
******************************************************************/

static void
nd_cc_provider_provider_iface_init (NdProviderIface *iface)
{
  iface->get_sinks = nd_cc_provider_provider_get_sinks;
}

static GList *
nd_cc_provider_provider_get_sinks (NdProvider *provider)
{
  NdCCProvider *cc_provider = ND_CC_PROVIDER (provider);
  GList *res = NULL;

  GHashTableIter iter;
  gpointer resolver;
  g_hash_table_iter_init (&iter, cc_provider->resolvers);
  while (g_hash_table_iter_next (&iter, NULL, &resolver))
    {
      NdCCSink *sink = g_object_get_data (resolver, "pizarra-cast-sink");
      if (sink)
        res = g_list_prepend (res, sink);
    }

  return res;
}

/******************************************************************
* NdCCProvider public functions
******************************************************************/

GaClient *
nd_cc_provider_get_client (NdCCProvider *provider)
{
  return provider->avahi_client;
}

GSocketClient *
nd_cc_provider_get_signalling_client (NdCCProvider *provider)
{
  return provider->signalling_client;
}

NdCCProvider *
nd_cc_provider_new (GaClient *client)
{
  return g_object_new (ND_TYPE_CC_PROVIDER,
                       "client", client,
                       NULL);
}

gboolean
nd_cc_provider_browse (NdCCProvider *provider, GError *error)
{
  if (!provider->avahi_client)
    return FALSE;
  if (provider->browser)
    return TRUE;

  provider->browser = ga_service_browser_new ("_googlecast._tcp");
  g_signal_connect_object (provider->browser, "new-service", G_CALLBACK (service_added_cb), provider, 0);
  g_signal_connect_object (provider->browser, "removed-service", G_CALLBACK (service_removed_cb), provider, 0);
  g_autoptr(GError) attach_error = NULL;
  if (!ga_service_browser_attach (provider->browser, provider->avahi_client, &attach_error))
    {
      g_debug ("NdCCProvider: Failed to browse Cast services: %s", attach_error->message);
      g_clear_object (&provider->browser);
      return FALSE;
    }
  return TRUE;
}
