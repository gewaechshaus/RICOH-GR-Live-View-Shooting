#include "ButtonInput.h"

#include "UiAnimator.h"

namespace rvf {

void ButtonInput::reset() {
    _buttonAWasDown = false;
    _buttonBWasDown = false;
    _resetReported = false;
    _buttonBClicks = 0;
    _buttonAPressedAtMs = 0;
    _buttonBPressedAtMs = 0;
    _buttonBReleasedAtMs = 0;
}

ButtonEvents ButtonInput::update(bool buttonADown,
                                 bool buttonBDown,
                                 bool powerOffTriggered,
                                 uint32_t nowMs,
                                 bool groupButtonBClicks) {
    ButtonEvents events;

    if (buttonADown && !_buttonAWasDown) {
        _buttonAPressedAtMs = nowMs;
        events.buttonADown = true;
    }
    if (buttonADown) {
        events.buttonAHeld = true;
        events.buttonAHoldMs = uiElapsedMs(nowMs, _buttonAPressedAtMs);
    } else if (_buttonAWasDown) {
        events.buttonAReleased = true;
        events.buttonAHoldMs = uiElapsedMs(nowMs, _buttonAPressedAtMs);
        events.buttonA = true;
    }

    if (!groupButtonBClicks) {
        _buttonBClicks = 0;
    } else if (!_buttonBWasDown && _buttonBClicks != 0 &&
               uiElapsedMs(nowMs, _buttonBReleasedAtMs) >= _clickWindowMs) {
        events.buttonBClicks = _buttonBClicks;
        _buttonBClicks = 0;
    }

    if (buttonBDown && !_buttonBWasDown) {
        _buttonBPressedAtMs = nowMs;
        _resetReported = false;
    }
    if (buttonBDown) {
        events.resetHoldMs = uiElapsedMs(nowMs, _buttonBPressedAtMs);
        const uint32_t visualDelayMs = _resetHoldVisualDelayMs < _resetHoldThresholdMs
                                           ? _resetHoldVisualDelayMs
                                           : _resetHoldThresholdMs;
        events.resetHoldActive = events.resetHoldMs >= visualDelayMs;
        if (events.resetHoldActive && _resetHoldThresholdMs <= visualDelayMs) {
            events.resetHoldProgress = 1.0f;
        } else if (events.resetHoldActive) {
            events.resetHoldProgress = uiClamp01(
                static_cast<float>(events.resetHoldMs - visualDelayMs) /
                static_cast<float>(_resetHoldThresholdMs - visualDelayMs));
        }
        if (!_resetReported && events.resetHoldMs >= _resetHoldThresholdMs) {
            _resetReported = true;
            _buttonBClicks = 0;
            events.resetPairing = true;
        }
    } else if (_buttonBWasDown) {
        const uint32_t heldMs = uiElapsedMs(nowMs, _buttonBPressedAtMs);
        if (!_resetReported && heldMs < _resetHoldThresholdMs) {
            ++_buttonBClicks;
            _buttonBReleasedAtMs = nowMs;
            if (!groupButtonBClicks || _buttonBClicks == 4) {
                events.buttonBClicks = _buttonBClicks;
                _buttonBClicks = 0;
            }
        } else {
            _buttonBClicks = 0;
        }
        _resetReported = false;
    }

    events.powerOff = powerOffTriggered;
    events.any = events.buttonADown || events.buttonAReleased || events.resetHoldActive ||
                 events.resetPairing || events.buttonBClicks != 0 || events.powerOff;
    _buttonAWasDown = buttonADown;
    _buttonBWasDown = buttonBDown;
    return events;
}

UserCommand ButtonInput::commandFromEvents(const ButtonEvents& events) {
    if (events.powerOff) return UserCommand::PowerOff;
    if (events.resetPairing) return UserCommand::ResetPairing;
    if (events.buttonBClicks == 1) return UserCommand::ToggleLiveView;
    if (events.buttonBClicks == 2) return UserCommand::ToggleDisplayMirror;
    if (events.buttonBClicks == 3) return UserCommand::CycleDisplayBrightness;
    if (events.buttonBClicks == 4) return UserCommand::ToggleLevelGuide;
    if (events.buttonADown) return UserCommand::Shoot;
    return UserCommand::None;
}

}  // namespace rvf
