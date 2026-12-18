#include "../wfd/wfd-video-codec.h"

static void
combined_profile (void)
{
  g_autoptr(WfdVideoCodec) offer = wfd_video_codec_new_from_desc (0,
    "03 02 00000080 00000000 00000000 00 0000 0000 01 none none");
  g_assert_nonnull (offer);
  g_assert_cmpint (wfd_pick_profile (offer->profile, TRUE, FALSE), ==, WFD_H264_PROFILE_HIGH);
  g_assert_cmpint (wfd_pick_profile (offer->profile, FALSE, TRUE), ==, WFD_H264_PROFILE_BASE);
  g_assert_cmpint (wfd_pick_profile (offer->profile, TRUE, TRUE), ==, WFD_H264_PROFILE_BASE);
  g_assert_cmpint (wfd_pick_profile (offer->profile, FALSE, FALSE), ==, 0);
  g_assert_cmpint (wfd_pick_profile (WFD_H264_PROFILE_HIGH, FALSE, TRUE), ==, 0);
  g_autoptr(WfdVideoCodec) selected = wfd_video_codec_copy (offer);
  selected->profile = wfd_pick_profile (offer->profile, TRUE, FALSE);
  WfdResolution mode = {1920, 1080, 30, FALSE};
  g_autofree char *descriptor = wfd_video_codec_get_descriptor_for_resolution (selected, &mode);
  g_assert_true (g_str_has_prefix (descriptor, "00 00 02 02 00000080"));
  g_assert_cmpuint (offer->profile, ==, 3);
  g_assert_true (selected->frame_skipping_allowed);
  g_assert_true (offer->native != selected->native);
}

int main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/miracast/combined-profile", combined_profile);
  return g_test_run ();
}
