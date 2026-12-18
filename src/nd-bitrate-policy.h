#pragma once

#include <glib.h>

typedef enum
{
  ND_LINK_UNCERTAIN,
  ND_LINK_HEALTHY,
  ND_LINK_CONGESTED,
  ND_LINK_SEVERELY_CONGESTED,
} NdLinkSample;

typedef struct
{
  guint bitrate;
  guint minimum;
  guint maximum;
  gint64 last_change;
  gint64 last_sample;
  gint64 healthy_since;
  guint healthy_samples;
  guint congested_samples;
} NdBitratePolicy;

static inline void
nd_bitrate_policy_init (NdBitratePolicy *policy, guint bitrate, guint maximum, gint64 now)
{
  *policy = (NdBitratePolicy) {
    .bitrate = bitrate,
    .minimum = MIN (1500u, bitrate),
    .maximum = maximum,
    .last_change = now,
    .last_sample = now,
  };
}

static inline guint
nd_bitrate_policy_update (NdBitratePolicy *policy, NdLinkSample sample, gint64 now)
{
  if (now < policy->last_sample)
    return policy->bitrate;

  if (now - policy->last_sample > 12 * G_USEC_PER_SEC)
    {
      policy->healthy_samples = 0;
      policy->congested_samples = 0;
    }
  policy->last_sample = now;

  if (sample == ND_LINK_HEALTHY)
    {
      if (!policy->healthy_samples)
        policy->healthy_since = now;
      policy->healthy_samples++;
    }
  else
    policy->healthy_samples = 0;

  if (sample >= ND_LINK_CONGESTED)
    policy->congested_samples++;
  else
    policy->congested_samples = 0;

  guint target = policy->bitrate;
  if ((sample == ND_LINK_SEVERELY_CONGESTED || policy->congested_samples >= 2) &&
      now - policy->last_change >= 3 * G_USEC_PER_SEC)
    target = MAX (policy->minimum, (target * 3 / 4) / 250 * 250);
  else if (policy->healthy_samples >= 3 &&
           now - policy->healthy_since >= 10 * G_USEC_PER_SEC &&
           now - policy->last_change >= 10 * G_USEC_PER_SEC)
    target = MIN (policy->maximum, target + 500);

  if (target != policy->bitrate)
    {
      policy->bitrate = target;
      policy->last_change = now;
      policy->healthy_samples = 0;
      policy->congested_samples = 0;
    }
  return target;
}
