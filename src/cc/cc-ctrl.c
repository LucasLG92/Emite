/* cc-ctrl.c
 *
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

#include "gnome-network-displays-config.h"
#include "cc-ctrl.h"
#include "cc-comm.h"

/* FUNCTION DECLS */

static void cc_ctrl_close_connection (CcCtrl *ctrl,
                                      GError *error);

/* SEND HELPER FUNCTIONS */

static gboolean
cc_ctrl_send_auth (CcCtrl *ctrl)
{
  if (!cc_comm_send_request (&ctrl->comm,
                             CC_DEFAULT_RECEIVER_ID,
                             CC_MESSAGE_TYPE_AUTH,
                             NULL))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send the auth message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_connect (CcCtrl *ctrl, gchar *destination_id)
{
#ifdef __aarch64__
  gchar *platform = "Wayland; Linux aarch64";
#else
  gchar *platform = "Wayland; Linux x86_64";
#endif
  g_autofree gchar *user_agent = g_strdup_printf ("GND/%s (%s)", PACKAGE_VERSION, platform);
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "CONNECT",
    "userAgent", CC_JSON_TYPE_STRING, user_agent,
    "connType", CC_JSON_TYPE_INT, 0,
    "origin", CC_JSON_TYPE_OBJECT, cc_json_helper_build_node (NULL),
    "senderInfo", CC_JSON_TYPE_OBJECT, cc_json_helper_build_node (
      "sdkType", CC_JSON_TYPE_INT, 2,
      "version", CC_JSON_TYPE_STRING, platform,
      "browserVersion", CC_JSON_TYPE_STRING, platform,
      "platform", CC_JSON_TYPE_INT, 6,
      "connectionType", CC_JSON_TYPE_INT, 1,
      NULL),
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             destination_id,
                             CC_MESSAGE_TYPE_CONNECT,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send the virtual connection message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_disconnect (CcCtrl *ctrl, gchar *destination_id)
{
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "CLOSE",
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             destination_id,
                             CC_MESSAGE_TYPE_DISCONNECT,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send the disconnect message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_get_status (CcCtrl *ctrl, gchar *destination_id)
{
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "GET_STATUS",
    "requestId", CC_JSON_TYPE_INT, ctrl->request_id++,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             destination_id,
                             CC_MESSAGE_TYPE_RECEIVER,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send the get status message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_get_app_availability (CcCtrl *ctrl, gchar *destination_id, gchar *appId)
{
  GArray *appIds = g_array_new (FALSE, FALSE, sizeof (gchar *));

  g_array_append_val (appIds, appId);

  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "GET_APP_AVAILABILITY",
    "appId", CC_JSON_TYPE_ARRAY_STRING, appIds,
    "requestId", CC_JSON_TYPE_INT, ctrl->request_id++,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             destination_id,
                             CC_MESSAGE_TYPE_RECEIVER,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send the app availability message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_launch_app (CcCtrl *ctrl, gchar *appId)
{
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "LAUNCH",
    "language", CC_JSON_TYPE_STRING, "en-US",
    "appId", CC_JSON_TYPE_STRING, appId,
    "requestId", CC_JSON_TYPE_INT, ctrl->request_id++,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             CC_DEFAULT_RECEIVER_ID,
                             CC_MESSAGE_TYPE_RECEIVER,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send launch app message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_close_app (CcCtrl *ctrl, gchar *sessionId)
{
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "STOP",
    "sessionId", CC_JSON_TYPE_STRING, sessionId,
    "requestId", CC_JSON_TYPE_INT, ctrl->request_id++,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             CC_DEFAULT_RECEIVER_ID,
                             CC_MESSAGE_TYPE_RECEIVER,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send close app message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_load (CcCtrl *ctrl, gchar *sessionId)
{
  guint port;
  CcMediaFactory *factory;

  g_object_get (ctrl->http_server, "port", &port, NULL);
  factory = (CcMediaFactory *) ctrl->http_server;

  g_autofree gchar *content_url = g_strdup_printf ("http://%s:%d/",
                                                    ctrl->comm.local_address,
                                                    port);
  ctrl->load_request_id = ctrl->request_id++;
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "LOAD",
    "media", CC_JSON_TYPE_OBJECT, cc_json_helper_build_node (
      "contentId", CC_JSON_TYPE_STRING, content_url,
      "contentUrl", CC_JSON_TYPE_STRING, content_url,
      "streamType", CC_JSON_TYPE_STRING, "LIVE",
      "contentType", CC_JSON_TYPE_STRING, content_types[cc_media_factory_profiles[factory->factory_profile].muxer],
      NULL),
    "requestId", CC_JSON_TYPE_INT, ctrl->load_request_id,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             sessionId,
                             CC_MESSAGE_TYPE_MEDIA,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send load app message");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      return FALSE;
    }

  return TRUE;
}

static gboolean
cc_ctrl_send_ping (CcCtrl *ctrl)
{
  g_debug ("CcCtrl: Sending PING");
  g_autofree gchar *json = cc_json_helper_build_string (
    "type", CC_JSON_TYPE_STRING, "PING",
    "requestId", CC_JSON_TYPE_INT, ctrl->request_id++,
    NULL);

  if (!cc_comm_send_request (&ctrl->comm,
                             CC_DEFAULT_RECEIVER_ID,
                             CC_MESSAGE_TYPE_PING,
                             json))
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_MESSAGE_SEND_FAILED,
                                    "Failed to send ping message");
      g_warning ("CcCtrl: %s", error_->message);
      ctrl->ping_timeout_handle = 0;
      cc_ctrl_close_connection (ctrl, error_);
      return G_SOURCE_REMOVE;
    }

  return G_SOURCE_CONTINUE;
}

/* */

void
cc_ctrl_send_media_request (CcCtrl *ctrl)
{
  if (ctrl->state != CC_CTRL_STATE_APP_OPEN)
    return;
  ctrl->state = CC_CTRL_STATE_STREAMING;
  cc_ctrl_send_load (ctrl, ctrl->transport_id);
}

/* HANDLE MESSAGE */

static void
cc_ctrl_handle_get_app_availability (CcCtrl *ctrl, JsonReader *reader)
{
  if (ctrl->state != CC_CTRL_STATE_LAUNCH_SENT)
    return;

  if (json_reader_read_member (reader, "availability"))
    {
      if (json_reader_read_member (reader, CC_APP_ID))
        {
          const gchar *available = json_reader_get_string_value (reader);
          if (g_strcmp0 (available, "APP_AVAILABLE") == 0)
            {
              /* launch the app now */
              cc_ctrl_send_launch_app (ctrl, CC_APP_ID);
              return;
            }

          /* the app is not available */
          GError *error_ = g_error_new (CC_ERROR,
                                        CC_ERROR_APP_UNAVAILABLE,
                                        "%s app is not available on the Chromecast device",
                                        CC_APP_ID);
          g_warning ("CcCtrl: %s", error_->message);
          cc_ctrl_close_connection (ctrl, error_);
        }
    }
}

/* handler messages for received messages */
/* reports all the open apps (the relevant stuff) */
static void
cc_ctrl_handle_receiver_status (CcCtrl *ctrl, JsonParser *parser)
{
  if (ctrl->state >= CC_CTRL_STATE_APP_OPEN)
    return;

  JsonObject *root = json_node_get_object (json_parser_get_root (parser));
  JsonObject *status = json_object_has_member (root, "status") ?
    json_object_get_object_member (root, "status") : NULL;
  JsonArray *apps = status && json_object_has_member (status, "applications") ?
    json_object_get_array_member (status, "applications") : NULL;

  for (guint i = 0; apps && i < json_array_get_length (apps); i++)
    {
      JsonObject *app = json_array_get_object_element (apps, i);
      if (!app || g_strcmp0 (json_object_get_string_member_with_default (app, "appId", NULL), CC_APP_ID) != 0)
        continue;

      const char *session = json_object_get_string_member_with_default (app, "sessionId", NULL);
      if (!session || !*session)
        continue;
      const char *transport = json_object_get_string_member_with_default (app, "transportId", session);
      ctrl->session_id = g_strdup (session);
      ctrl->transport_id = g_strdup (transport && *transport ? transport : session);
      g_clear_handle_id (&ctrl->negotiation_timeout, g_source_remove);
      ctrl->state = CC_CTRL_STATE_APP_OPEN;
      if (!cc_ctrl_send_connect (ctrl, ctrl->transport_id))
        return;

      GError *error = NULL;
      if (!cc_http_server_listen (ctrl->http_server, ctrl->comm.local_address, &error))
        {
          if (error && error->domain != CC_ERROR)
            {
              GError *listen_error = g_error_new (CC_ERROR, CC_ERROR_HTTP_SERVER_LISTEN_FAILED,
                                                   "Failed to listen for Cast media: %s", error->message);
              g_clear_error (&error);
              error = listen_error;
            }
          cc_ctrl_close_connection (ctrl, error);
          return;
        }
      ctrl->closure->server_ready (ctrl->closure->userdata);
      return;
    }

  if (ctrl->state == CC_CTRL_STATE_LAUNCH_SENT)
    return;
  ctrl->state = CC_CTRL_STATE_LAUNCH_SENT;
  if (apps && json_array_get_length (apps) > 0)
    cc_ctrl_send_get_app_availability (ctrl, CC_DEFAULT_RECEIVER_ID, CC_APP_ID);
  else
    cc_ctrl_send_launch_app (ctrl, CC_APP_ID);
}

static gboolean
cc_ctrl_is_media_reply (CcCtrl *ctrl, Cast__Channel__CastMessage *message, JsonObject *root)
{
  if (ctrl->state != CC_CTRL_STATE_STREAMING ||
      g_strcmp0 (message->namespace_, CC_NAMESPACE_MEDIA) != 0 ||
      g_strcmp0 (message->source_id, ctrl->transport_id) != 0)
    return FALSE;

  gint64 request_id = json_object_get_int_member_with_default (root, "requestId", 0);
  return request_id == 0 || request_id == ctrl->load_request_id;
}

static void
cc_ctrl_handle_media_status (CcCtrl *ctrl, JsonObject *root)
{
  JsonNode *status = json_object_get_member (root, "status");
  if (!status || !JSON_NODE_HOLDS_ARRAY (status))
    return;

  JsonArray *array = json_node_get_array (status);
  for (guint i = 0; i < json_array_get_length (array); i++)
    {
      JsonNode *item = json_array_get_element (array, i);
      if (!JSON_NODE_HOLDS_OBJECT (item))
        continue;
      JsonObject *media = json_node_get_object (item);
      const char *state = json_object_get_string_member_with_default (media, "playerState", NULL);
      static const char * const known[] = {"IDLE", "PLAYING", "PAUSED", "BUFFERING", "LOADING"};
      ctrl->player_state = "desconocido";
      for (guint j = 0; j < G_N_ELEMENTS (known); j++)
        if (g_strcmp0 (state, known[j]) == 0)
          ctrl->player_state = known[j];
      ctrl->last_status = g_get_monotonic_time ();
      if (g_strcmp0 (state, "IDLE") == 0 &&
          g_strcmp0 (json_object_get_string_member_with_default (media, "idleReason", NULL), "ERROR") == 0)
        {
          cc_ctrl_close_connection (ctrl, g_error_new_literal (CC_ERROR, CC_ERROR_LOAD_FAILED_MSG_RECEIVED,
                                                               "Cast receiver reported playback IDLE with reason ERROR"));
          return;
        }
    }
}

static void
cc_ctrl_handle_close (CcCtrl *ctrl, Cast__Channel__CastMessage *message)
{
  if (g_strcmp0 (message->source_id, CC_DEFAULT_RECEIVER_ID) != 0 &&
      g_strcmp0 (message->source_id, ctrl->transport_id) != 0)
    return;

  GError *error = ctrl->state == CC_CTRL_STATE_STREAMING ?
    g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CLOSED, "Cast receiver closed the stream connection") :
    g_error_new_literal (CC_ERROR, CC_ERROR_APP_COMMUNICATION_FAILED, "Cast receiver closed the connection during negotiation");
  cc_ctrl_close_connection (ctrl, error);
}

void
cc_ctrl_handle_received_msg (gpointer                    userdata,
                             Cast__Channel__CastMessage *message)
{
  CcCtrl *ctrl = (CcCtrl *) userdata;

  GError *error_;

  g_autoptr(GError) error = NULL;
  g_autoptr(JsonParser) parser = NULL;
  g_autoptr(JsonReader) reader = NULL;
  CcReceivedMessageTypeEnum type;

  if (ctrl->state == CC_CTRL_STATE_DISCONNECTED || ctrl->state >= CC_CTRL_STATE_CLOSING)
    return;

  if (message->payload_utf8 == NULL)
    {
      g_warning ("CcCtrl: Received message with no payload");
      cc_json_helper_dump_message (message, TRUE);
      return;
    }

  parser = json_parser_new ();
  if (!json_parser_load_from_data (parser, message->payload_utf8, -1, &error))
    {
      g_warning ("CcCtrl: Error parsing received messaage JSON: %s",
                 error ? error->message : "none");
      cc_json_helper_dump_message (message, TRUE);
      return;
    }

  JsonNode *node = json_parser_get_root (parser);
  if (!JSON_NODE_HOLDS_OBJECT (node))
    return;
  JsonObject *root = json_node_get_object (node);
  reader = json_reader_new (node);
  type = cc_json_helper_get_message_type (message, reader);

  if (!(type == CC_REC_MSG_TYPE_PING || type == CC_REC_MSG_TYPE_PONG))
    {
      g_debug ("CcComm: Received message:");
      cc_json_helper_dump_message (message, FALSE);
    }

  switch (type)
    {
    case CC_REC_MSG_TYPE_RECEIVER_STATUS:
      cc_ctrl_handle_receiver_status (ctrl, parser);
      break;

    case CC_REC_MSG_TYPE_GET_APP_AVAILABILITY:
      cc_ctrl_handle_get_app_availability (ctrl, reader);
      break;

    case CC_REC_MSG_TYPE_LAUNCH_ERROR:
      error_ = g_error_new_literal (CC_ERROR,
                                    g_strcmp0 (json_object_get_string_member_with_default (root, "reason", NULL),
                                               "NOT_FOUND") == 0 ? CC_ERROR_APP_UNAVAILABLE : CC_ERROR_LAUNCH_ERROR_MSG_RECEIVED,
                                    "The receiver could not launch the Default Media Receiver");
      g_warning ("CcCtrl: %s", error_->message);
      cc_ctrl_close_connection (ctrl, error_);
      break;

    case CC_REC_MSG_TYPE_ERROR:
    case CC_REC_MSG_TYPE_INVALID_REQUEST:
    case CC_REC_MSG_TYPE_LOAD_FAILED:
    case CC_REC_MSG_TYPE_LOAD_CANCELLED:
      if (cc_ctrl_is_media_reply (ctrl, message, root))
        {
          const char *reason = json_object_get_string_member_with_default (root, "reason", NULL);
          cc_ctrl_close_connection (ctrl, g_error_new (CC_ERROR, CC_ERROR_LOAD_FAILED_MSG_RECEIVED,
                                                       "Cast media response %s%s%s",
                                                       CcReceivedMessageTypeStrings[type],
                                                       reason ? ": " : "", reason ? reason : ""));
        }
      else if ((type == CC_REC_MSG_TYPE_ERROR || type == CC_REC_MSG_TYPE_INVALID_REQUEST) &&
               g_strcmp0 (message->namespace_, CC_NAMESPACE_RECEIVER) == 0)
        cc_ctrl_close_connection (ctrl, g_error_new (CC_ERROR, CC_ERROR_ERROR_MSG_RECEIVED,
                                                     "Cast receiver response %s", CcReceivedMessageTypeStrings[type]));
      break;

    case CC_REC_MSG_TYPE_MEDIA_STATUS:
      if (cc_ctrl_is_media_reply (ctrl, message, root))
        cc_ctrl_handle_media_status (ctrl, root);
      break;

    case CC_REC_MSG_TYPE_PING:
      {
        g_autofree char *pong = cc_json_helper_build_string ("type", CC_JSON_TYPE_STRING, "PONG", NULL);
        if (!cc_comm_send_request (&ctrl->comm, message->source_id, CC_MESSAGE_TYPE_PONG, pong))
          cc_ctrl_close_connection (ctrl, g_error_new_literal (CC_ERROR, CC_ERROR_MESSAGE_SEND_FAILED,
                                                               "Failed to answer Cast heartbeat"));
      }
      break;

    case CC_REC_MSG_TYPE_PONG:
      ctrl->last_pong = g_get_monotonic_time ();
      break;

    case CC_REC_MSG_TYPE_CLOSE:
      cc_ctrl_handle_close (ctrl, message);
      break;

    case CC_REC_MSG_TYPE_UNKNOWN:
    default:
      g_debug ("CcCtrl: Unknown message type");
      break;
    }
}

static void
cc_ctrl_close_connection (CcCtrl *ctrl, GError *error)
{
  /* avoid multiple calls */
  g_autoptr(GError) cause = error;
  if (ctrl->state == CC_CTRL_STATE_DISCONNECTED || ctrl->state >= CC_CTRL_STATE_CLOSING)
    return;
  ctrl->state = CC_CTRL_STATE_ERROR;
  ctrl->closure->end_stream (ctrl->closure->userdata, cause);
}

void
cc_ctrl_error_close_connection_cb (gpointer userdata, GError *error)
{
  CcCtrl *ctrl = (CcCtrl *) userdata;

  cc_ctrl_close_connection (ctrl, error);
}

void
cc_ctrl_handshake_completed (gpointer userdata)
{
  CcCtrl *ctrl = (CcCtrl *) userdata;

  if (ctrl->state != CC_CTRL_STATE_CONNECTING)
    return;

  if (!cc_ctrl_send_auth (ctrl))
    return;

  if (!cc_ctrl_send_connect (ctrl, CC_DEFAULT_RECEIVER_ID))
    return;

  /* since all network write calls are synchronous */
  ctrl->state = CC_CTRL_STATE_CONNECTED;

  /* keeps the connection alive */
  ctrl->ping_timeout_handle = g_timeout_add_seconds (5, G_SOURCE_FUNC (cc_ctrl_send_ping), ctrl);

  /* we can skip some message interchange if the mirroring app is already up */
  if (!cc_ctrl_send_get_status (ctrl, CC_DEFAULT_RECEIVER_ID))
    return;
}

static void
register_all_closures (CcCtrl *ctrl)
{
  CcCommClosure *comm_closure = (CcCommClosure *) g_malloc (sizeof (CcCommClosure));

  comm_closure->userdata = ctrl;
  comm_closure->message_received_cb = cc_ctrl_handle_received_msg;
  comm_closure->handshake_completed = cc_ctrl_handshake_completed;
  comm_closure->error_close_connection_cb = cc_ctrl_error_close_connection_cb;

  ctrl->comm.closure = comm_closure;
}

static gboolean
cc_ctrl_negotiation_timed_out (gpointer data)
{
  CcCtrl *ctrl = data;
  ctrl->negotiation_timeout = 0;
  gboolean connecting = ctrl->state == CC_CTRL_STATE_CONNECTING;
  cc_ctrl_close_connection (ctrl, g_error_new_literal (CC_ERROR,
                            connecting ? CC_ERROR_HANDSHAKE_FAILED : CC_ERROR_APP_COMMUNICATION_FAILED,
                            connecting ? "Cast connection timed out" : "Cast receiver app negotiation timed out"));
  return G_SOURCE_REMOVE;
}

gboolean
cc_ctrl_connection_init (CcCtrl *ctrl, gchar *remote_address)
{
  g_autoptr(GError) error = NULL;

  assert (ctrl->state == CC_CTRL_STATE_DISCONNECTED);

  ctrl->last_status = ctrl->last_pong = 0;
  ctrl->player_state = NULL;
  ctrl->request_id = 1;
  ctrl->state = CC_CTRL_STATE_CONNECTING;
  register_all_closures (ctrl);
  ctrl->negotiation_timeout = g_timeout_add_seconds (30, cc_ctrl_negotiation_timed_out, ctrl);

  if (!cc_comm_make_connection (&ctrl->comm, remote_address, &error))
    {
      cc_ctrl_close_connection (ctrl, g_steal_pointer (&error));
      return FALSE;
    }

  return TRUE;
}

void
cc_ctrl_finish (CcCtrl *ctrl)
{
  CcCtrlState previous = ctrl->state;
  if (previous == CC_CTRL_STATE_DISCONNECTED || previous == CC_CTRL_STATE_CLOSING)
    return;
  ctrl->state = CC_CTRL_STATE_CLOSING;
  g_clear_handle_id (&ctrl->negotiation_timeout, g_source_remove);
  g_clear_handle_id (&ctrl->ping_timeout_handle, g_source_remove);
  if (previous >= CC_CTRL_STATE_CONNECTED &&
      (previous < CC_CTRL_STATE_CLOSING || ctrl->session_id))
    {
      if (ctrl->session_id)
        cc_ctrl_send_close_app (ctrl, ctrl->session_id);
      cc_ctrl_send_disconnect (ctrl, CC_DEFAULT_RECEIVER_ID);
    }

  g_cancellable_cancel (ctrl->cancellable);
  cc_comm_finish (&ctrl->comm);
  g_clear_pointer (&ctrl->comm.closure, g_free);
  g_clear_pointer (&ctrl->session_id, g_free);
  g_clear_pointer (&ctrl->transport_id, g_free);
  ctrl->comm.cancellable = NULL;
  ctrl->cancellable = NULL;
  ctrl->http_server = NULL;
  ctrl->state = CC_CTRL_STATE_DISCONNECTED;
}
