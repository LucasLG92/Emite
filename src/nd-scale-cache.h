#pragma once

#include <gst/gst.h>

/* Mark an actual capture before imagefreeze makes its timed copies. */
void nd_scale_cache_tag_frame (GstBuffer *frame);
void nd_scale_cache_mark (GstElement *capture);
void nd_scale_cache_attach (GstElement *converter);
