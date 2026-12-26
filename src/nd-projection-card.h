#pragma once

#include <gst/gst.h>

typedef struct _NdProjectionCard NdProjectionCard;

NdProjectionCard *nd_projection_card_new (void);
NdProjectionCard *nd_projection_card_ref (NdProjectionCard *card);
void nd_projection_card_unref (NdProjectionCard *card);
void nd_projection_card_hide (NdProjectionCard *card);
/* Frame selection is serialized with pause, not downstream delivery.
 * Do not call these controls from synchronous volume-notify callbacks.
 * A TRUE result covers registered filters/volume elements only. Buffers already
 * queued downstream and independent senders are the caller's responsibility.
 * Register every volume before its branch can transmit, including branches
 * added while paused. Do not change their mute property until resume. Resume
 * restores each previous mute; destroying a paused card leaves audio muted. */
gboolean nd_projection_card_can_zoom (NdProjectionCard *card);
void nd_projection_card_set_zoom (NdProjectionCard *card, gboolean enabled);
/* Row-major positions 1..9, 5 for centre, 0 to show the full frame. */
void nd_projection_card_set_region (NdProjectionCard *card, guint region);
gboolean nd_projection_card_pause_pair (NdProjectionCard *first, NdProjectionCard *second);
gboolean nd_projection_card_freeze (NdProjectionCard *card);
gboolean nd_projection_card_pause (NdProjectionCard *card);
void nd_projection_card_resume (NdProjectionCard *card);
void nd_projection_card_watch_audio (NdProjectionCard *card, GstElement *volume);
gboolean nd_projection_card_show (NdProjectionCard *card, const char *qr_url,
                                 const char *entry_url, const char *code, GBytes **external_png);
/* Takes ownership of the floating capture element and returns a floating source bin. */
GstElement *nd_projection_card_wrap (NdProjectionCard *card, GstElement *capture, guint fps);
