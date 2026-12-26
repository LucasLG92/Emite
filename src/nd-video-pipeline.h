#pragma once

#include <gst/gst.h>

typedef enum
{
  ND_VIDEO_PROCESSOR_CPU,
  ND_VIDEO_PROCESSOR_VAAPI,
  ND_VIDEO_PROCESSOR_CUDA
} NdVideoProcessor;

static inline const char *
nd_video_processor_name (NdVideoProcessor processor)
{
  static const char * const names[] = {
    [ND_VIDEO_PROCESSOR_CPU] = "CPU",
    [ND_VIDEO_PROCESSOR_VAAPI] = "VA-API",
    [ND_VIDEO_PROCESSOR_CUDA] = "NVIDIA CUDA",
  };
  return names[processor];
}

/* Bound software encoder parallelism on high-core-count desktops. */
static inline guint
nd_video_x264_threads (guint fps)
{
  return MIN (g_get_num_processors (), fps > 30 ? 6u : 4u);
}

static inline void
nd_video_configure_lan_x264 (GstElement *encoder, guint kbps, guint fps, guint segment_seconds)
{
  gst_util_set_object_arg (G_OBJECT (encoder), "speed-preset", "veryfast");
  gst_util_set_object_arg (G_OBJECT (encoder), "tune", "zerolatency");
  g_object_set (encoder,
                "threads", nd_video_x264_threads (fps),
                "bitrate", kbps,
                "key-int-max", segment_seconds * fps,
                NULL);
}

static inline GstElement *
nd_video_nvenc_new (const char *name, guint bitrate_kbps, gint gop_size)
{
  GstElement *encoder = gst_element_factory_make ("nvh264enc", name);
  if (!encoder)
    return NULL;
  gst_util_set_object_arg (G_OBJECT (encoder), "preset", "p3");
  gst_util_set_object_arg (G_OBJECT (encoder), "tune", "low-latency");
  gst_util_set_object_arg (G_OBJECT (encoder), "rc-mode", "cbr");
  g_object_set (encoder,
                "bitrate", bitrate_kbps,
                "gop-size", gop_size,
                "zerolatency", TRUE,
                "strict-gop", TRUE,
                "bframes", 0u,
                "rc-lookahead", 0u,
                "qos", TRUE,
                NULL);
  return encoder;
}

static inline GstElement *
nd_video_converter_new (const char *name, const char *encoder, NdVideoProcessor *processor)
{
  if (g_strcmp0 (encoder, "nvh264enc") == 0)
    {
      g_autoptr(GError) error = NULL;
      g_autoptr(GstElement) cuda = gst_parse_bin_from_description_full (
        "cudaupload ! cudaconvertscale add-borders=true qos=true",
        TRUE, NULL, GST_PARSE_FLAG_FATAL_ERRORS, &error);

      if (cuda && !error)
        {
          gst_object_set_name (GST_OBJECT (cuda), name);
          *processor = ND_VIDEO_PROCESSOR_CUDA;
          return g_steal_pointer (&cuda);
        }

      g_debug ("CUDA video scaling unavailable: %s", error ? error->message : "no converter");
    }

  GstElement *converter = NULL;
  if (g_strcmp0 (encoder, "vah264enc") == 0)
    converter = gst_element_factory_make ("vapostproc", name);

  *processor = converter ? ND_VIDEO_PROCESSOR_VAAPI : ND_VIDEO_PROCESSOR_CPU;
  if (!converter)
    converter = gst_element_factory_make ("videoconvertscale", name);
  g_object_set (converter, "add-borders", TRUE, "qos", TRUE, NULL);
  return converter;
}

static inline GstCaps *
nd_video_raw_caps_new (int width, int height, int fps, NdVideoProcessor processor)
{
  GstCaps *caps = gst_caps_new_simple ("video/x-raw",
                                      "width", G_TYPE_INT, width,
                                      "height", G_TYPE_INT, height,
                                      "framerate", GST_TYPE_FRACTION, fps, 1,
                                      "pixel-aspect-ratio", GST_TYPE_FRACTION, 1, 1,
                                      NULL);
  if (processor != ND_VIDEO_PROCESSOR_CPU)
    {
      const char *memory = processor == ND_VIDEO_PROCESSOR_CUDA ?
        "memory:CUDAMemory" : "memory:VAMemory";
      gst_caps_set_simple (caps, "format", G_TYPE_STRING, "NV12", NULL);
      gst_caps_set_features_simple (caps, gst_caps_features_new (memory, NULL));
      /* Prefer native VA surfaces. Allow direct DRM sharing only when the
       * postprocessor and encoder agree on the fourcc and modifier. */
      if (processor == ND_VIDEO_PROCESSOR_VAAPI)
        {
          GstStructure *dma = gst_structure_copy (gst_caps_get_structure (caps, 0));
          gst_structure_set (dma, "format", G_TYPE_STRING, "DMA_DRM", NULL);
          gst_caps_append_structure_full (caps, dma, gst_caps_features_new ("memory:DMABuf", NULL));
        }
    }
  return caps;
}
