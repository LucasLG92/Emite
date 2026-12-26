#include "nd-projection-card.h"
#include "nd-scale-cache.h"

#include <pango/pangocairo.h>
#include <qrencode.h>

#define CARD_WIDTH 1280
#define CARD_HEIGHT 720

typedef struct
{
  GWeakRef volume;
  gboolean was_muted;
} WatchedAudio;

static void
watched_audio_free (gpointer data)
{
  WatchedAudio *audio = data;
  g_weak_ref_clear (&audio->volume);
  g_free (audio);
}

struct _NdProjectionCard
{
  GMutex lock;
  GstBuffer *frame;
  GstBuffer *privacy_frame;
  GstBuffer *last;
  GstCaps *last_caps;
  gpointer last_owner;
  guint region, last_region;
  gboolean frozen;
  GPtrArray *audio;
  gboolean paused;
  gint visible;
};

NdProjectionCard *
nd_projection_card_new (void)
{
  NdProjectionCard *card = g_atomic_rc_box_new0 (NdProjectionCard);
  g_mutex_init (&card->lock);
  card->audio = g_ptr_array_new_with_free_func (watched_audio_free);
  return card;
}

NdProjectionCard *
nd_projection_card_ref (NdProjectionCard *card)
{
  return g_atomic_rc_box_acquire (card);
}

static void
card_free (gpointer data)
{
  NdProjectionCard *card = data;
  gst_clear_buffer (&card->frame);
  gst_clear_buffer (&card->last);
  gst_clear_caps (&card->last_caps);
  gst_clear_buffer (&card->privacy_frame);
  g_ptr_array_unref (card->audio);
  g_mutex_clear (&card->lock);
}

void
nd_projection_card_unref (NdProjectionCard *card)
{
  g_atomic_rc_box_release_full (card, card_free);
}

void
nd_projection_card_hide (NdProjectionCard *card)
{
  g_mutex_lock (&card->lock);
  g_atomic_int_set (&card->visible, FALSE);
  gst_clear_buffer (&card->frame);
  g_mutex_unlock (&card->lock);
}

static void
card_text (cairo_t *cr, int x, int y, int max_width, const char *font, double shade, const char *text)
{
  g_autoptr(PangoLayout) layout = pango_cairo_create_layout (cr);
  g_autoptr(PangoFontDescription) desc = pango_font_description_from_string (font);
  pango_layout_set_font_description (layout, desc);
  pango_layout_set_text (layout, text, -1);
  int width;
  pango_layout_get_pixel_size (layout, &width, NULL);
  double scale = width > max_width ? (double) max_width / width : 1.0;
  cairo_save (cr);
  cairo_translate (cr, x, y);
  cairo_scale (cr, scale, scale);
  cairo_move_to (cr, 0, 0);
  cairo_set_source_rgb (cr, shade, shade, shade);
  pango_cairo_show_layout (cr, layout);
  cairo_restore (cr);
}

static void
set_audio_paused (NdProjectionCard *card, gboolean pause)
{
  for (guint i = 0; i < card->audio->len; )
    {
      WatchedAudio *audio = g_ptr_array_index (card->audio, i);
      g_autoptr(GObject) volume = g_weak_ref_get (&audio->volume);
      if (!volume)
        {
          g_ptr_array_remove_index (card->audio, i);
          continue;
        }
      if (pause)
        {
          g_object_get (volume, "mute", &audio->was_muted, NULL);
          g_object_set (volume, "mute", TRUE, NULL);
        }
      else
        g_object_set (volume, "mute", audio->was_muted, NULL);
      i++;
    }
}

void
nd_projection_card_watch_audio (NdProjectionCard *card, GstElement *volume)
{
  g_return_if_fail (card != NULL);
  g_return_if_fail (GST_IS_ELEMENT (volume));
  GParamSpec *prop = g_object_class_find_property (G_OBJECT_GET_CLASS (volume), "mute");
  g_return_if_fail (prop && G_PARAM_SPEC_VALUE_TYPE (prop) == G_TYPE_BOOLEAN &&
                    (prop->flags & G_PARAM_READABLE) && (prop->flags & G_PARAM_WRITABLE));
  g_mutex_lock (&card->lock);
  for (guint i = 0; i < card->audio->len; )
    {
      WatchedAudio *audio = g_ptr_array_index (card->audio, i);
      g_autoptr(GObject) existing = g_weak_ref_get (&audio->volume);
      if (!existing)
        {
          g_ptr_array_remove_index (card->audio, i);
          continue;
        }
      if (existing == G_OBJECT (volume))
        {
          g_mutex_unlock (&card->lock);
          return;
        }
      i++;
    }
  WatchedAudio *audio = g_new0 (WatchedAudio, 1);
  g_weak_ref_init (&audio->volume, G_OBJECT (volume));
  if (card->paused)
    {
      g_object_get (volume, "mute", &audio->was_muted, NULL);
      g_object_set (volume, "mute", TRUE, NULL);
    }
  g_ptr_array_add (card->audio, audio);
  g_mutex_unlock (&card->lock);
}

static void
pause_with_frame (NdProjectionCard *card, GstBuffer *frame)
{
  g_mutex_lock (&card->lock);
  card->frozen = FALSE;
  gst_clear_buffer (&card->last);
  gst_clear_caps (&card->last_caps);
  gst_buffer_replace (&card->privacy_frame, frame);
  if (!card->paused)
    {
      card->paused = TRUE;
      set_audio_paused (card, TRUE);
    }
  g_mutex_unlock (&card->lock);
}

gboolean
nd_projection_card_pause (NdProjectionCard *card)
{
  return nd_projection_card_pause_pair (card, NULL);
}

/* Both outputs use the same immutable pixels. Each keeps its own audio
 * state, timestamps and lifetime, including a viewer that arrives late. */
gboolean
nd_projection_card_pause_pair (NdProjectionCard *first, NdProjectionCard *second)
{
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_RGB24, CARD_WIDTH, CARD_HEIGHT);
  cairo_t *cr = cairo_create (surface);
  cairo_set_source_rgb (cr, .075, .075, .08);
  cairo_paint (cr);
  card_text (cr, 430, 260, 700, "Sans Bold 48", .97, "PRIVACIDAD");
  card_text (cr, 420, 355, 700, "Sans 32", .80, "Emisión en pausa");
  cairo_status_t status = cairo_status (cr);
  cairo_destroy (cr);
  cairo_surface_flush (surface);
  if (status != CAIRO_STATUS_SUCCESS || cairo_surface_status (surface) != CAIRO_STATUS_SUCCESS)
    {
      cairo_surface_destroy (surface);
      return FALSE;
    }
  gsize length = (gsize) cairo_image_surface_get_stride (surface) * CARD_HEIGHT;
  GstBuffer *frame = gst_buffer_new_wrapped_full (GST_MEMORY_FLAG_READONLY,
    cairo_image_surface_get_data (surface), length, 0, length, surface, (GDestroyNotify) cairo_surface_destroy);
  if (!frame)
    {
      cairo_surface_destroy (surface);
      return FALSE;
    }
  nd_scale_cache_tag_frame (frame);
  pause_with_frame (first, frame);
  if (second)
    pause_with_frame (second, frame);
  gst_buffer_unref (frame);
  return TRUE;
}

void
nd_projection_card_resume (NdProjectionCard *card)
{
  g_mutex_lock (&card->lock);
  if (card->paused)
    {
      set_audio_paused (card, FALSE);
      card->paused = FALSE;
      card->frozen = FALSE;
      card->last_owner = NULL;
      gst_clear_buffer (&card->last);
      gst_clear_caps (&card->last_caps);
      gst_clear_buffer (&card->privacy_frame);
    }
  g_mutex_unlock (&card->lock);
}

gboolean
nd_projection_card_can_zoom (NdProjectionCard *card)
{
  g_mutex_lock (&card->lock);
  gboolean available = !card->last_owner || card->last_caps != NULL || card->paused;
  g_mutex_unlock (&card->lock);
  return available;
}

void
nd_projection_card_set_zoom (NdProjectionCard *card, gboolean enabled)
{
  nd_projection_card_set_region (card, enabled ? 5 : 0);
}

void
nd_projection_card_set_region (NdProjectionCard *card, guint region)
{
  g_return_if_fail (region <= 9);
  g_mutex_lock (&card->lock);
  card->region = region;
  g_mutex_unlock (&card->lock);
}

gboolean
nd_projection_card_freeze (NdProjectionCard *card)
{
  g_mutex_lock (&card->lock);
  /* Freeze a frame already selected, never the next one. Without a safe
   * snapshot the caller must use the neutral privacy card instead. */
  gboolean ready = !card->paused && card->last && card->last_caps && !card->frame;
  if (ready)
    {
      card->paused = card->frozen = TRUE;
      set_audio_paused (card, TRUE);
    }
  g_mutex_unlock (&card->lock);
  return ready;
}

static cairo_status_t
png_chunk (void *data, const unsigned char *bytes, unsigned int length)
{
  g_byte_array_append (data, bytes, length);
  return CAIRO_STATUS_SUCCESS;
}

gboolean
nd_projection_card_show (NdProjectionCard *card, const char *qr_url, const char *entry_url, const char *code,
                         GBytes **external_png)
{
  QRcode *qr = QRcode_encodeString8bit (qr_url, 0, QR_ECLEVEL_M);
  if (!qr)
    return FALSE;
  cairo_surface_t *surface = cairo_image_surface_create (CAIRO_FORMAT_RGB24, CARD_WIDTH, CARD_HEIGHT);
  cairo_t *cr = cairo_create (surface);
  cairo_set_source_rgb (cr, 0.075, 0.075, 0.08);
  cairo_paint (cr);

  /* Four white modules around the grid and integer edges survive TV scaling. */
  int module = 476 / (qr->width + 8);
  int size = module * (qr->width + 8);
  int left = 68 + (476 - size) / 2;
  int top = (CARD_HEIGHT - size) / 2;
  cairo_set_source_rgb (cr, 1, 1, 1);
  cairo_rectangle (cr, left, top, size, size);
  cairo_fill (cr);
  cairo_set_source_rgb (cr, 0, 0, 0);
  for (int y = 0; y < qr->width; y++)
    for (int x = 0; x < qr->width; x++)
      if (qr->data[y * qr->width + x] & 1)
        cairo_rectangle (cr, left + (x + 4) * module, top + (y + 4) * module, module, module);
  cairo_fill (cr);
  QRcode_free (qr);

  card_text (cr, 602, 140, 605, "Sans Medium 21", .68, "Emite");
  card_text (cr, 600, 188, 610, "Sans Bold 37", .96, "Escanea el QR");
  card_text (cr, 602, 287, 610, "Sans 20", .79, "O abre esta dirección");
  card_text (cr, 600, 329, 610, "Sans Medium 29", .97, entry_url);
  card_text (cr, 602, 425, 610, "Sans 20", .79, "e introduce el código");
  card_text (cr, 595, 451, 610, "Monospace Bold 81", 1, code);
  cairo_destroy (cr);
  cairo_surface_flush (surface);

  /* A physical GStreamer receiver consumes the surface directly. Chrome
   * and AirPlay only need its PNG; never retain both representations. */
  if (external_png)
    {
      g_autoptr(GByteArray) png = g_byte_array_new ();
      g_mutex_lock (&card->lock);
      GstMapInfo map = GST_MAP_INFO_INIT;
      cairo_surface_t *output = surface;
      if (card->paused)
        {
          if (!gst_buffer_map (card->privacy_frame, &map, GST_MAP_READ))
            {
              g_mutex_unlock (&card->lock);
              cairo_surface_destroy (surface);
              return FALSE;
            }
          output = cairo_image_surface_create_for_data (map.data, CAIRO_FORMAT_RGB24,
            CARD_WIDTH, CARD_HEIGHT, CARD_WIDTH * 4);
        }
      cairo_status_t status = cairo_surface_write_to_png_stream (output, png_chunk, png);
      if (output != surface)
        {
          cairo_surface_destroy (output);
          gst_buffer_unmap (card->privacy_frame, &map);
        }
      g_mutex_unlock (&card->lock);
      cairo_surface_destroy (surface);
      if (status != CAIRO_STATUS_SUCCESS)
        return FALSE;
      *external_png = g_byte_array_free_to_bytes (g_steal_pointer (&png));
      return TRUE;
    }
  if (cairo_surface_status (surface) != CAIRO_STATUS_SUCCESS)
    {
      cairo_surface_destroy (surface);
      return FALSE;
    }
  gsize length = (gsize) cairo_image_surface_get_stride (surface) * CARD_HEIGHT;
  GstBuffer *frame = gst_buffer_new_wrapped_full (GST_MEMORY_FLAG_READONLY,
      cairo_image_surface_get_data (surface), length, 0, length, surface, (GDestroyNotify) cairo_surface_destroy);
  nd_scale_cache_tag_frame (frame);
  g_mutex_lock (&card->lock);
  gst_buffer_replace (&card->frame, frame);
  g_atomic_int_set (&card->visible, TRUE);
  g_mutex_unlock (&card->lock);
  gst_buffer_unref (frame);
  return TRUE;
}

/* CAPS and buffers must switch together on the capture's streaming thread.
 * A separate appsrc task could still be forwarding a slide as capture resumed. */
typedef struct
{
  GstElement parent;
  NdProjectionCard *card;
  GstPad *sink, *src;
  GstCaps *capture_caps, *slide_caps;
  gboolean showing;
  GstElement *crop;
  GstCaps *sent_caps;
  int dx, dy;
  guint region;
  GstClockTime original_id, cropped_id;
} CardFilter;

typedef GstElementClass CardFilterClass;
G_DEFINE_TYPE (CardFilter, card_filter, GST_TYPE_ELEMENT)

static GstStaticPadTemplate card_sink = GST_STATIC_PAD_TEMPLATE ("sink", GST_PAD_SINK, GST_PAD_ALWAYS,
  GST_STATIC_CAPS ("video/x-raw(ANY)"));
static GstStaticPadTemplate card_src = GST_STATIC_PAD_TEMPLATE ("src", GST_PAD_SRC, GST_PAD_ALWAYS,
  GST_STATIC_CAPS ("video/x-raw(ANY)"));

static void set_crop (CardFilter *filter, GstCaps *caps, guint region);

static gboolean
card_event (GstPad *pad, GstObject *parent, GstEvent *event)
{
  CardFilter *filter = (CardFilter *) parent;
  if (GST_EVENT_TYPE (event) == GST_EVENT_STREAM_START)
    {
      filter->showing = FALSE;
      gst_clear_caps (&filter->capture_caps);
      gst_clear_caps (&filter->sent_caps);
    }
  if (GST_EVENT_TYPE (event) == GST_EVENT_CAPS)
    {
      GstCaps *caps;
      gst_event_parse_caps (event, &caps);
      gst_caps_replace (&filter->capture_caps, caps);
      if (filter->showing)
        {
          gst_event_unref (event);
          return TRUE;
        }
      /* The previous crop can be larger than a newly resized window. */
      set_crop (filter, caps, 0);
      gst_caps_replace (&filter->sent_caps, caps);
    }
  return gst_pad_event_default (pad, parent, event);
}

/* Configure on the streaming thread between buffers. The existing output
 * scaler maps the selected half back to the negotiated resolution. */
static void
set_crop (CardFilter *filter, GstCaps *caps, guint region)
{
  int w, h, x = 0, y = 0;
  if (!filter->crop)
    return;
  if (region && caps && gst_structure_get_int (gst_caps_get_structure (caps, 0), "width", &w) &&
      gst_structure_get_int (gst_caps_get_structure (caps, 0), "height", &h))
    {
      x = (w / 4) & ~1;
      y = (h / 4) & ~1;
    }
  if (filter->dx == x && filter->dy == y && filter->region == region)
    return;
  filter->dx = x;
  filter->dy = y;
  filter->region = region;
  int left = region ? x * ((region - 1) % 3) : 0;
  int top = region ? y * ((region - 1) / 3) : 0;
  g_object_set (filter->crop, "left", left, "right", 2 * x - left,
                "top", top, "bottom", 2 * y - top, NULL);
}

static GstFlowReturn
card_frame (GstPad *pad, GstObject *parent, GstBuffer *input)
{
  CardFilter *filter = (CardFilter *) parent;
  NdProjectionCard *card = filter->card;
  GstBuffer *slide = NULL;
  g_autoptr(GstCaps) caps = NULL;
  guint region = 0;
  g_mutex_lock (&card->lock);
  gboolean overlay = card->paused || (card->frame && g_atomic_int_get (&card->visible));
  if (overlay)
    {
      GstBuffer *frame = card->frozen ? card->last : card->paused ? card->privacy_frame : card->frame;
      caps = gst_caps_ref (card->frozen ? card->last_caps : filter->slide_caps);
      region = card->frozen ? card->last_region : 0;
      slide = frame ? gst_buffer_copy (frame) : NULL;
    }
  else if (filter->capture_caps)
    {
      caps = gst_caps_ref (filter->capture_caps);
      /* PipeWire system memory is copied at capture. Do not pin opaque
       * DMA surfaces after the portal changes its pool or the session ends. */
      gboolean raw = gst_caps_features_contains (gst_caps_get_features (caps, 0), GST_CAPS_FEATURE_MEMORY_SYSTEM_MEMORY);
      region = raw ? card->region : 0;
      /* Tag before retaining the freeze snapshot so a writable frame stays
       * writable. The frozen copy already carries the selected view's ID. */
      if (region)
        {
          if (region != filter->region)
            filter->original_id = GST_CLOCK_TIME_NONE;
          input = nd_scale_cache_crop (input, &filter->original_id, &filter->cropped_id);
        }
      gst_buffer_replace (&card->last, raw ? input : NULL);
      gst_caps_replace (&card->last_caps, raw ? caps : NULL);
      card->last_owner = filter;
      card->last_region = region;
    }
  g_mutex_unlock (&card->lock);
  if (!caps || (overlay && !slide))
    {
      gst_clear_buffer (&slide);
      gst_buffer_unref (input);
      return GST_FLOW_ERROR;
    }
  set_crop (filter, caps, region);
  if (caps != filter->sent_caps)
    {
      if (!gst_pad_set_caps (filter->src, caps))
        {
          gst_clear_buffer (&slide);
          gst_buffer_unref (input);
          return GST_FLOW_NOT_NEGOTIATED;
        }
      gst_caps_replace (&filter->sent_caps, caps);
    }
  filter->showing = overlay;
  if (!slide)
    return gst_pad_push (filter->src, input);
  gst_buffer_copy_into (slide, input, GST_BUFFER_COPY_TIMESTAMPS, 0, -1);
  gst_buffer_unref (input);
  return gst_pad_push (filter->src, slide);
}

static void
card_filter_finalize (GObject *object)
{
  CardFilter *filter = (CardFilter *) object;
  g_mutex_lock (&filter->card->lock);
  if (filter->card->last_owner == filter)
    {
      filter->card->last_owner = NULL;
      if (!filter->card->frozen)
        {
          gst_clear_buffer (&filter->card->last);
          gst_clear_caps (&filter->card->last_caps);
        }
    }
  g_mutex_unlock (&filter->card->lock);
  gst_clear_object (&filter->crop);
  gst_clear_caps (&filter->sent_caps);
  gst_clear_caps (&filter->capture_caps);
  gst_clear_caps (&filter->slide_caps);
  g_clear_pointer (&filter->card, nd_projection_card_unref);
  G_OBJECT_CLASS (card_filter_parent_class)->finalize (object);
}

static void
card_filter_class_init (CardFilterClass *klass)
{
  gst_element_class_set_static_metadata (klass, "Emite projection card", "Filter/Video",
    "Switch capture and QR frames on one clock", "Emite");
  gst_element_class_add_static_pad_template (klass, &card_sink);
  gst_element_class_add_static_pad_template (klass, &card_src);
  G_OBJECT_CLASS (klass)->finalize = card_filter_finalize;
}

static void
card_filter_init (CardFilter *filter)
{
  filter->sink = gst_pad_new_from_static_template (&card_sink, "sink");
  filter->src = gst_pad_new_from_static_template (&card_src, "src");
  GST_PAD_SET_PROXY_CAPS (filter->sink);
  GST_PAD_SET_PROXY_CAPS (filter->src);
  GST_PAD_SET_PROXY_ALLOCATION (filter->sink);
  gst_pad_set_chain_function (filter->sink, card_frame);
  gst_pad_set_event_function (filter->sink, card_event);
  gst_element_add_pad (GST_ELEMENT (filter), filter->sink);
  gst_element_add_pad (GST_ELEMENT (filter), filter->src);
}

GstElement *
nd_projection_card_wrap (NdProjectionCard *card, GstElement *capture, guint fps)
{
  g_autoptr(GstElement) bin = gst_bin_new (NULL);
  CardFilter *filter = g_object_new (card_filter_get_type (), NULL);
  filter->card = nd_projection_card_ref (card);
  filter->slide_caps = gst_caps_new_simple ("video/x-raw",
    "format", G_TYPE_STRING, G_BYTE_ORDER == G_LITTLE_ENDIAN ? "BGRx" : "xRGB",
    "width", G_TYPE_INT, CARD_WIDTH, "height", G_TYPE_INT, CARD_HEIGHT,
    "framerate", GST_TYPE_FRACTION, (int) fps, 1, "pixel-aspect-ratio", GST_TYPE_FRACTION, 1, 1, NULL);
  gst_bin_add_many (GST_BIN (bin), capture, GST_ELEMENT (filter), NULL);
  GstElement *crop = gst_element_factory_make ("videocrop", NULL);
  if (!crop || !gst_bin_add (GST_BIN (bin), crop))
    {
      gst_clear_object (&crop);
      return NULL;
    }
  filter->crop = gst_object_ref (crop);
  g_autoptr(GstPad) out = gst_element_get_static_pad (crop, "src");
  if (!gst_element_link_many (capture, GST_ELEMENT (filter), crop, NULL) ||
      !gst_element_add_pad (bin, gst_ghost_pad_new ("src", out)))
    return NULL;
  return g_steal_pointer (&bin);
}
