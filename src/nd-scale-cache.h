#pragma once

#include <gst/gst.h>

/* Mark an actual capture before imagefreeze makes its timed copies. */
void nd_scale_cache_tag_frame (GstBuffer *frame);
/* Takes ownership of the buffer. Reset original_id on every crop change. */
GstBuffer *nd_scale_cache_crop (GstBuffer *buffer, GstClockTime *original_id, GstClockTime *cropped_id);
void nd_scale_cache_mark (GstElement *capture);
void nd_scale_cache_attach (GstElement *converter);
