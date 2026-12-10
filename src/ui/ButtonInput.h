#pragma once

#include <cstdint>

#include "UiTheme.h"
#include "UserCommand.h"

namespace rvf {

struct ButtonEvents {
    bool buttonA = false;  // Compatibility alias retained for release feedback.
    bool buttonADown = false;
    bool buttonAHeld = false;
    bool buttonAReleased = false;
    uint32_t buttonAHoldMs = 0;

    bool resetHoldActive = false;
    float resetHoldProgress = 0.0f;
    uint32_t resetHoldMs = 0;
    bool resetPairing = false;
    uint8_t buttonBClicks = 0;

    bool powerOff = false;
    bool any = false;
};

class ButtonInput {
public:
    explicit ButtonInput(uint32_t resetHoldThresholdMs = UiTheme::kResetHoldMs,
                         uint32_t clickWindowMs = UiTheme::kButtonBClickWindowMs,
                         uint32_t resetHoldVisualDelayMs = UiTheme::kResetHoldVisualDelayMs)
        : _resetHoldThresholdMs(resetHoldThresholdMs),
          _clickWindowMs(clickWindowMs),
          _resetHoldVisualDelayMs(resetHoldVisualDelayMs) {}

    void reset();
    ButtonEvents update(bool buttonADown,
                        bool buttonBDown,
                        bool powerOffTriggered,
                        uint32_t nowMs,
                        bool groupButtonBClicks = true);

    static UserCommand commandFromEvents(const ButtonEvents& events);

private:
    uint32_t _resetHoldThresholdMs = UiTheme::kResetHoldMs;
    uint32_t _clickWindowMs = UiTheme::kButtonBClickWindowMs;
    uint32_t _resetHoldVisualDelayMs = UiTheme::kResetHoldVisualDelayMs;
    bool _buttonAWasDown = false;
    bool _buttonBWasDown = false;
    bool _resetReported = false;
    uint8_t _buttonBClicks = 0;
    uint32_t _buttonAPressedAtMs = 0;
    uint32_t _buttonBPressedAtMs = 0;
    uint32_t _buttonBReleasedAtMs = 0;
};

}  // namespace rvf
