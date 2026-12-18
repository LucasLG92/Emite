#include "../nd-bitrate-policy.h"

static guint
sample (NdBitratePolicy *policy, NdLinkSample quality, gint seconds)
{
  return nd_bitrate_policy_update (policy, quality, seconds * (gint64) G_USEC_PER_SEC);
}

static void
test_recovery_has_delay (void)
{
  NdBitratePolicy policy;
  nd_bitrate_policy_init (&policy, 4000, 8000, 0);
  g_assert_cmpuint (sample (&policy, ND_LINK_CONGESTED, 3), ==, 4000);
  g_assert_cmpuint (sample (&policy, ND_LINK_CONGESTED, 4), ==, 3000);
  g_assert_cmpuint (sample (&policy, ND_LINK_SEVERELY_CONGESTED, 5), ==, 3000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 6), ==, 3000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 11), ==, 3000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 16), ==, 3500);
}

static void
test_missing_reports_and_limits (void)
{
  NdBitratePolicy policy;
  nd_bitrate_policy_init (&policy, 4000, 4250, 0);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 1), ==, 4000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 8), ==, 4000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 21), ==, 4000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 26), ==, 4000);
  g_assert_cmpuint (sample (&policy, ND_LINK_HEALTHY, 31), ==, 4250);
  for (gint seconds = 34; seconds <= 49; seconds += 3)
    sample (&policy, ND_LINK_SEVERELY_CONGESTED, seconds);
  g_assert_cmpuint (policy.bitrate, ==, 1500);
  g_assert_cmpuint (sample (&policy, ND_LINK_UNCERTAIN, 61), ==, 1500);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/bitrate/recovery", test_recovery_has_delay);
  g_test_add_func ("/bitrate/limits", test_missing_reports_and_limits);
  return g_test_run ();
}
