#pragma once

#include <glib.h>

typedef struct _NdSessionLog NdSessionLog;

char *nd_session_log_directory (void);
NdSessionLog *nd_session_log_new (void);
gboolean nd_session_log_write (NdSessionLog *log, const char *format, ...) G_GNUC_PRINTF (2, 3);
void nd_session_log_free (NdSessionLog *log);
