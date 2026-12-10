#include "OrientationTracker.h"

#include <cmath>

#include "UiAnimator.h"
#include "UiTheme.h"

namespace rvf {

OrientationTracker::OrientationTracker(UiOrientation initial)
    : _orientation(initial), _candidate(initial) {}

void OrientationTracker::reset(UiOrientation orientation, uint32_t nowMs) {
    _initialized = false;
    _candidateActive = false;
    _orientation = orientation;
    _candidate = orientation;
    _filteredX = 0.0f;
    _filteredY = 0.0f;
    _filteredZ = 0.0f;
    _candidateSinceMs = nowMs;
    _lastCommittedAtMs = nowMs;
}

UiOrientation OrientationTracker::classify(float x, float y) const {
    const float absX = std::fabs(x);
    const float absY = std::fabs(y);
    if (absX < UiTheme::kOrientationMinAxisG && absY < UiTheme::kOrientationMinAxisG) {
        return _orientation;
    }
    if (absX > absY + UiTheme::kOrientationHysteresisG) {
        // StickS3 is physically portrait when gravity is aligned with its X axis.
        return UiOrientation::Portrait;
    }
    if (absY > absX + UiTheme::kOrientationHysteresisG) {
        return UiOrientation::Landscape;
    }
    return _orientation;
}

bool OrientationTracker::levelAngles(uint32_t nowMs,
                                     const LevelReference& reference,
                                     LevelAngles& angles) const {
    constexpr uint32_t kMaxSampleAgeMs = 250;
    if (!_available || !_initialized || uiElapsedMs(nowMs, _lastSampleAtMs) > kMaxSampleAgeMs) {
        return false;
    }

    const auto project = [this](const std::array<float, 3>& axis) {
        return _filteredX * axis[0] + _filteredY * axis[1] + _filteredZ * axis[2];
    };
    const float gravity = std::hypot(_filteredX, std::hypot(_filteredY, _filteredZ));
    if (!std::isfinite(gravity) || gravity < 0.7f || gravity > 1.3f) return false;

    // Measure roll in the camera's image plane. Near vertical pitch there is
    // too little gravity in that plane for a stable horizon.
    const float up = project(reference.up);
    const float right = project(reference.right);
    const float imagePlaneGravity = std::hypot(up, right);
    if (imagePlaneGravity < 0.25f) return false;
    angles.roll = std::atan2(right, up);
    angles.pitch = std::atan2(project(reference.lensDown), imagePlaneGravity);
    return true;
}

void OrientationTracker::sample(float accelX, float accelY, float accelZ, uint32_t nowMs) {
    if (!_available) return;
    _lastSampleAtMs = nowMs;

    if (!_initialized) {
        _filteredX = accelX;
        _filteredY = accelY;
        _filteredZ = accelZ;
        _initialized = true;
    } else {
        const float alpha = UiTheme::kOrientationLowPassAlpha;
        _filteredX += alpha * (accelX - _filteredX);
        _filteredY += alpha * (accelY - _filteredY);
        _filteredZ += alpha * (accelZ - _filteredZ);
    }
}

bool OrientationTracker::update(float accelX, float accelY, float accelZ, uint32_t nowMs) {
    if (!_available) return false;
    sample(accelX, accelY, accelZ, nowMs);

    const UiOrientation nextCandidate = classify(_filteredX, _filteredY);
    if (nextCandidate == _orientation) {
        _candidate = _orientation;
        _candidateActive = false;
        return false;
    }

    if (!_candidateActive || nextCandidate != _candidate) {
        _candidate = nextCandidate;
        _candidateSinceMs = nowMs;
        _candidateActive = true;
        return false;
    }

    if (uiElapsedMs(nowMs, _candidateSinceMs) < UiTheme::kOrientationStableMs ||
        uiElapsedMs(nowMs, _lastCommittedAtMs) < UiTheme::kOrientationMinHoldMs) {
        return false;
    }

    _orientation = _candidate;
    _lastCommittedAtMs = nowMs;
    _candidateActive = false;
    return true;
}

}  // namespace rvf
