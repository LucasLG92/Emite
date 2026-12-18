/* cc-comm.c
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

#include "cc-comm.h"

/* function decl */
static void cc_comm_close_connection (CcComm *comm,
                                      GError *error);

static gboolean
cc_comm_accept_certificate (GTlsClientConnection *conn,
                            GTlsCertificate      *cert,
                            GTlsCertificateFlags  errors,
                            gpointer              user_data)
{
  /* chromecast uses a self-signed certificate */
  if (errors & G_TLS_CERTIFICATE_UNKNOWN_CA || errors & G_TLS_CERTIFICATE_BAD_IDENTITY)
    return TRUE;

  g_print ("Certificate would have been rejected ( ");
  if (errors & G_TLS_CERTIFICATE_UNKNOWN_CA)
    g_print ("unknown-ca ");
  if (errors & G_TLS_CERTIFICATE_BAD_IDENTITY)
    g_print ("bad-identity ");
  if (errors & G_TLS_CERTIFICATE_NOT_ACTIVATED)
    g_print ("not-activated ");
  if (errors & G_TLS_CERTIFICATE_EXPIRED)
    g_print ("expired ");
  if (errors & G_TLS_CERTIFICATE_REVOKED)
    g_print ("revoked ");
  if (errors & G_TLS_CERTIFICATE_INSECURE)
    g_print ("insecure ");
  g_print (") but accepting anyway.\n");

  return TRUE;
}

static gboolean
on_read_bytes (GPollableInputStream *istream, CcComm *comm)
{
  g_autoptr(GObject) owner = g_object_ref (comm->owner);
  g_autoptr(GCancellable) session = g_object_ref (comm->cancellable);
  g_autoptr(GError) error = NULL;
  guint8 chunk[4096];
  gssize count = g_pollable_input_stream_read_nonblocking (istream, chunk, sizeof chunk, session, &error);

  if (count <= 0)
    {
      if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_WOULD_BLOCK))
        return G_SOURCE_CONTINUE;
      if (!g_cancellable_is_cancelled (session))
        cc_comm_close_connection (comm, error ? g_steal_pointer (&error) :
                                  g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CLOSED, "Cast connection closed"));
      return G_SOURCE_REMOVE;
    }

  GByteArray *buffer = comm->input_buffer;
  g_byte_array_append (buffer, chunk, count);
  while (buffer->len >= sizeof (guint32))
    {
      guint32 header;
      memcpy (&header, buffer->data, sizeof header);
      guint32 length = GUINT32_FROM_BE (header);
      if (length > 65536 || length == 0)
        {
          cc_comm_close_connection (comm, g_error_new_literal (G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Cast message size"));
          return G_SOURCE_REMOVE;
        }
      if (buffer->len - sizeof header < length)
        break;

      Cast__Channel__CastMessage *message = cast__channel__cast_message__unpack (NULL, length, buffer->data + sizeof header);
      g_byte_array_remove_range (buffer, 0, sizeof header + length);
      if (message)
        {
          comm->closure->message_received_cb (comm->closure->userdata, message);
          cast__channel__cast_message__free_unpacked (message, NULL);
          if (g_cancellable_is_cancelled (session))
            return G_SOURCE_REMOVE;
        }
    }
  return G_SOURCE_CONTINUE;
}

static gchar *
get_local_address_from_connection (GSocket *socket, GError **error)
{
  g_autoptr(GSocketAddress) address = g_socket_get_local_address (socket, error);
  if (!address)
    return NULL;
  return g_inet_address_to_string (g_inet_socket_address_get_address (G_INET_SOCKET_ADDRESS (address)));
}

static void
tls_handshake_cb (GObject      *source_object,
                  GAsyncResult *res,
                  gpointer      user_data)
{
  g_autoptr(GError) error = NULL;
  GInputStream *istream;
  gboolean success;
  CcComm *comm;

  GTlsConnection *tls_conn = G_TLS_CONNECTION (source_object);

  success = g_tls_connection_handshake_finish (tls_conn, res, &error);

  GCancellable *session = g_object_get_data (source_object, "cc-handshake-session");
  if (g_cancellable_is_cancelled (session))
    return;

  comm = (CcComm *) user_data;
  g_autoptr(GObject) owner = g_object_ref (comm->owner);

  if (!success)
    {
      GError *error_ = g_error_new (CC_ERROR,
                                    CC_ERROR_HANDSHAKE_FAILED,
                                    "Failed to perform TLS handshake: %s",
                                    error ? error->message : "none");
      g_warning ("CcComm: %s", error_->message);
      cc_comm_close_connection (comm, error_);
      return;
    }

  GSocket *socket = g_object_get_data (source_object, "cc-tcp-socket");
  g_socket_set_timeout (socket, 0);
  istream = g_io_stream_get_input_stream (comm->con);
  comm->input_source = g_pollable_input_stream_create_source (G_POLLABLE_INPUT_STREAM (istream),
                                                              comm->cancellable);
  g_source_set_callback (comm->input_source, (GSourceFunc) on_read_bytes, comm, NULL);
  g_source_attach (comm->input_source, NULL);

  comm->closure->handshake_completed (comm->closure->userdata);
}

static void
tcp_connected (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GSocketConnection) connection =
    g_socket_client_connect_finish (G_SOCKET_CLIENT (source), result, &error);
  GCancellable *session = g_object_get_data (source, "cc-tcp-session");
  if (g_cancellable_is_cancelled (session))
    return;

  CcComm *comm = data;
  g_autoptr(GObject) owner = g_object_ref (comm->owner);
  if (!connection)
    {
      cc_comm_close_connection (comm, g_steal_pointer (&error));
      return;
    }

  GSocketConnectable *receiver = g_object_get_data (source, "cc-tcp-receiver");
  GSocket *socket = g_socket_connection_get_socket (connection);
  comm->local_address = get_local_address_from_connection (socket, &error);
  if (!comm->local_address)
    {
      cc_comm_close_connection (comm, g_steal_pointer (&error));
      return;
    }
  comm->con = g_tls_client_connection_new (G_IO_STREAM (connection), receiver, &error);
  if (!comm->con)
    {
      cc_comm_close_connection (comm, g_steal_pointer (&error));
      return;
    }

  g_signal_connect (comm->con, "accept-certificate", G_CALLBACK (cc_comm_accept_certificate), NULL);
  comm->sender_id = g_strdup_printf ("%s%d", CC_DEFAULT_SENDER_ID, g_random_int_range (100, 1000));
  comm->input_buffer = g_byte_array_new ();
  g_object_set_data_full (G_OBJECT (comm->con), "cc-tcp-socket", g_object_ref (socket), g_object_unref);
  g_object_set_data_full (G_OBJECT (comm->con), "cc-handshake-session", g_object_ref (session), g_object_unref);
  g_tls_connection_handshake_async (G_TLS_CONNECTION (comm->con), G_PRIORITY_DEFAULT,
                                    session, tls_handshake_cb, comm);
}

gboolean
cc_comm_make_connection (CcComm *comm, gchar *remote_address, GError **error)
{
  g_assert (comm->con == NULL);
  g_autoptr(GSocketConnectable) receiver = g_network_address_parse (remote_address, 8009, error);
  if (!receiver)
    return FALSE;

  g_autoptr(GSocketClient) client = g_socket_client_new ();
  g_socket_client_set_family (client, G_SOCKET_FAMILY_IPV4);
  g_socket_client_set_enable_proxy (client, FALSE);
  g_socket_client_set_timeout (client, 8);
  g_object_set_data_full (G_OBJECT (client), "cc-tcp-session", g_object_ref (comm->cancellable), g_object_unref);
  g_object_set_data_full (G_OBJECT (client), "cc-tcp-receiver", g_object_ref (receiver), g_object_unref);
  g_debug ("CcComm: Connecting to: %s", remote_address);
  g_socket_client_connect_async (client, receiver, comm->cancellable, tcp_connected, comm);
  return TRUE;
}

static gboolean
cc_comm_tls_send (CcComm  * comm,
                  uint8_t * message,
                  gssize    size)
{
  GOutputStream *ostream;
  g_autoptr(GError) error = NULL;
  if (g_cancellable_is_cancelled (comm->cancellable) || !G_IS_TLS_CONNECTION (comm->con))
    return FALSE;
  ostream = g_io_stream_get_output_stream (comm->con);
  if (!g_output_stream_write_all (ostream, message, size, NULL, comm->cancellable, &error))
    {
      g_warning ("CcComm: Could not write Cast message: %s", error->message);
      return FALSE;
    }

  return TRUE;
}

static void
cc_comm_build_message (Cast__Channel__CastMessage             *message,
                       gchar                                  *sender_id,
                       gchar                                  *destination_id,
                       CcMessageType                           message_type,
                       Cast__Channel__CastMessage__PayloadType payload_type,
                       ProtobufCBinaryData                    *binary_payload,
                       gchar                                  *utf8_payload)
{
  cast__channel__cast_message__init (message);

  message->protocol_version = CAST__CHANNEL__CAST_MESSAGE__PROTOCOL_VERSION__CASTV2_1_0;
  message->source_id = sender_id;
  message->destination_id = destination_id;

  switch (message_type)
    {
    case CC_MESSAGE_TYPE_AUTH:
      message->namespace_ = CC_NAMESPACE_AUTH;
      break;

    case CC_MESSAGE_TYPE_CONNECT:
    case CC_MESSAGE_TYPE_DISCONNECT:
      message->namespace_ = CC_NAMESPACE_CONNECTION;
      break;

    case CC_MESSAGE_TYPE_PING:
    case CC_MESSAGE_TYPE_PONG:
      message->namespace_ = CC_NAMESPACE_HEARTBEAT;
      break;

    case CC_MESSAGE_TYPE_RECEIVER:
      message->namespace_ = CC_NAMESPACE_RECEIVER;
      break;

    case CC_MESSAGE_TYPE_MEDIA:
      message->namespace_ = CC_NAMESPACE_MEDIA;
      break;

    default:
      g_assert_not_reached ();
    }

  message->payload_type = payload_type;
  switch (payload_type)
    {
    case CAST__CHANNEL__CAST_MESSAGE__PAYLOAD_TYPE__BINARY:
      message->payload_binary = *binary_payload;
      message->has_payload_binary = 1;
      break;

    case CAST__CHANNEL__CAST_MESSAGE__PAYLOAD_TYPE__STRING:
      message->payload_utf8 = utf8_payload;
      message->has_payload_binary = 0;
      break;

    default:
      g_assert_not_reached ();
    }
}

gboolean
cc_comm_send_request (CcComm       *comm,
                      gchar        *destination_id,
                      CcMessageType message_type,
                      gchar        *utf8_payload)
{
  Cast__Channel__CastMessage message;
  guint32 packed_size = 0;
  guint32 packed_size_be;
  g_autofree uint8_t *sock_buffer = NULL;

  switch (message_type)
    {
    /* CAST__CHANNEL__CAST_MESSAGE__PROTOCOL_VERSION__CASTV2_1_3 allows for binary payloads over utf8 */
    case CC_MESSAGE_TYPE_AUTH:
      {
        ProtobufCBinaryData binary_payload;
        binary_payload.data = NULL;
        binary_payload.len = 0;

        cc_comm_build_message (&message,
                               comm->sender_id,
                               destination_id,
                               message_type,
                               CAST__CHANNEL__CAST_MESSAGE__PAYLOAD_TYPE__BINARY,
                               &binary_payload,
                               NULL);
        break;
      }

    default:
      cc_comm_build_message (&message,
                             comm->sender_id,
                             destination_id,
                             message_type,
                             CAST__CHANNEL__CAST_MESSAGE__PAYLOAD_TYPE__STRING,
                             NULL,
                             utf8_payload);
    }

  packed_size = cast__channel__cast_message__get_packed_size (&message);
  sock_buffer = malloc (4 + packed_size);

  packed_size_be = GUINT32_TO_BE (packed_size);

  memcpy (sock_buffer, &packed_size_be, 4);
  cast__channel__cast_message__pack (&message, 4 + sock_buffer);

  if (message_type != CC_MESSAGE_TYPE_PING &&
      message_type != CC_MESSAGE_TYPE_PONG &&
      message_type != CC_MESSAGE_TYPE_AUTH)
    {
      g_debug ("CcComm: Sending message:");
      cc_json_helper_dump_message (&message, FALSE);
    }

  return cc_comm_tls_send (comm,
                           sock_buffer,
                           packed_size + 4);
}

static void
cc_comm_close_connection (CcComm *comm, GError *error)
{
  if (comm->closure)
    comm->closure->error_close_connection_cb (comm->closure->userdata, error);
}

void
cc_comm_finish (CcComm *comm)
{
  g_autoptr(GError) error = NULL;
  g_debug ("CcComm: Finishing");

  g_clear_pointer (&comm->sender_id, g_free);
  g_clear_pointer (&comm->local_address, g_free);
  if (comm->input_source)
    {
      g_source_destroy (comm->input_source);
      g_clear_pointer (&comm->input_source, g_source_unref);
    }
  g_clear_pointer (&comm->input_buffer, g_byte_array_unref);

  /* close the socket connection */
  if (comm->con != NULL)
    {
      if (!g_io_stream_close (G_IO_STREAM (comm->con), NULL, &error))
        g_warning ("CcComm: Error closing communication client connection: %s",
                   error ? error->message : "none");

      g_clear_object (&comm->con);
    }
}
