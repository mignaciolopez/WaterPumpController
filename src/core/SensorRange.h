#pragma once

namespace CE::Core
{
    /// What the distance sensor can measure, so a client can scale its display. 0/0 = not known (left out).
    /// These are the sensor's hardware limits (the adapter says them, nothing is configured). The level is
    /// `heightCm - distance`, so it ranges from `max(0, heightCm - maxDistanceCm)` up to `heightCm - minDistanceCm`;
    /// the settings keep `distanceMarginCm` away from the closest end (see MaxLevelCm).
    struct SensorRange
    {
        float minDistanceCm = 0.0f;
        float maxDistanceCm = 0.0f;

        [[nodiscard]] bool IsKnown() const { return maxDistanceCm > 0.0f; }
        bool operator==(const SensorRange& other) const { return minDistanceCm == other.minDistanceCm && maxDistanceCm == other.maxDistanceCm; }
    };
}
