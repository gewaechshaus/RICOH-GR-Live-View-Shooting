#pragma once

#include "ButtonInput.h"
#include "../camera_protocol_profile.h"

namespace rvf {

enum class PairingGuideAction : uint8_t {
    None,
    SelectionChanged,
    Confirmed,
};

class PairingGuide {
public:
    void activate(RicohProtocolGeneration selection = RicohProtocolGeneration::Gr3Family) {
        _active = true;
        _selection = selection;
    }

    void dismiss() { _active = false; }

    PairingGuideAction handle(const ButtonEvents& events) {
        if (!_active) return PairingGuideAction::None;

        if (events.buttonADown) {
            _active = false;
            return PairingGuideAction::Confirmed;
        }

        // Each short B press selects the next model. A long press is ignored.
        if (events.buttonBClicks != 0) {
            switch (_selection) {
                case RicohProtocolGeneration::Gr2Family:
                    _selection = RicohProtocolGeneration::Gr3Family;
                    break;
                case RicohProtocolGeneration::Gr3Family:
                    _selection = RicohProtocolGeneration::Gr4Family;
                    break;
                case RicohProtocolGeneration::Gr4Family:
                case RicohProtocolGeneration::Unknown:
                    _selection = RicohProtocolGeneration::Gr2Family;
                    break;
            }
            return PairingGuideAction::SelectionChanged;
        }

        return PairingGuideAction::None;
    }

    bool active() const { return _active; }
    RicohProtocolGeneration selection() const { return _selection; }

private:
    bool _active = false;
    RicohProtocolGeneration _selection = RicohProtocolGeneration::Gr3Family;
};

}  // namespace rvf
