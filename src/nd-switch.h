#pragma once
#include <gst/gst.h>

/* Only the capture branch changes. The clock, privacy filter, encoders,
 * audio and receiver remain connected to the same output pad. Both helpers
 * consume the floating source. The caller stops the session on any failure. */
static inline GstElement *
nd_switch_new (GstElement *source)
{
  g_autoptr(GstElement) bin = gst_bin_new (NULL);
  g_autoptr(GstPad) src = gst_element_get_static_pad (source, "src");
  if (!src || !gst_bin_add (GST_BIN (bin), source))
    {
      gst_object_unref (source);
      return NULL;
    }
  GstPad *ghost = gst_ghost_pad_new ("src", src);
  if (!ghost || !gst_element_add_pad (bin, ghost))
    {
      gst_clear_object (&ghost);
      return NULL;
    }
  return g_steal_pointer (&bin);
}

static inline gboolean
nd_switch_replace (GstElement *slot, GstElement *source)
{
  g_autoptr(GstPad) output = gst_element_get_static_pad (slot, "src");
  g_autoptr(GstPad) old = gst_ghost_pad_get_target (GST_GHOST_PAD (output));
  g_autoptr(GstElement) previous = old ? gst_pad_get_parent_element (old) : NULL;
  g_autoptr(GstPad) src = gst_element_get_static_pad (source, "src");
  if (!previous || !src || !gst_bin_add (GST_BIN (slot), source))
    {
      gst_object_unref (source);
      return FALSE;
    }
  if (gst_element_set_state (previous, GST_STATE_NULL) == GST_STATE_CHANGE_FAILURE ||
      !gst_ghost_pad_set_target (GST_GHOST_PAD (output), src) ||
      !gst_bin_remove (GST_BIN (slot), previous))
    return FALSE;
  return gst_element_sync_state_with_parent (source);
}
