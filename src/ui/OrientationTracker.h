#pragma once

#include <array>
#include <cstdint>

#include "UiTypes.h"

namespace rvf {

struct LevelReference {
    std::array<float, 3> up;
    std::array<float, 3> right;
    // Positive projection when the lens tilts down.
    std::array<float, 3> lensDown;
};

class OrientationTracker {
public:
    explicit OrientationTracker(UiOrientation initial = UiOrientation::Portrait);

    void reset(UiOrientation orientation, uint32_t nowMs = 0);
    void sample(float accelX, float accelY, float accelZ, uint32_t nowMs);
    bool update(float accelX, float accelY, float accelZ, uint32_t nowMs);
    void setAvailable(bool available) { _available = available; }

    bool available() const { return _available; }
    bool initialized() const { return _initialized; }
    UiOrientation orientation() const { return _orientation; }
    UiOrientation candidate() const { return _candidate; }
    bool levelAngles(uint32_t nowMs, const LevelReference& reference, LevelAngles& angles) const;
    float filteredX() const { return _filteredX; }
    float filteredY() const { return _filteredY; }

private:
    UiOrientation classify(float x, float y) const;

    bool _available = true;
    bool _initialized = false;
    bool _candidateActive = false;
    UiOrientation _orientation = UiOrientation::Portrait;
    UiOrientation _candidate = UiOrientation::Portrait;
    float _filteredX = 0.0f;
    float _filteredY = 0.0f;
    float _filteredZ = 0.0f;
    uint32_t _candidateSinceMs = 0;
    uint32_t _lastCommittedAtMs = 0;
    uint32_t _lastSampleAtMs = 0;
};

}  // namespace rvf
