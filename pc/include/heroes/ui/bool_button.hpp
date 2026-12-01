#pragma once

#include "heroes/ui/adjust_arrows.hpp"

#include <borealis/ui/bool_button.hpp>

namespace heroes::ui {

class BoolButton : public borealis::ui::BoolButton {
public:
    BoolButton(Rml::Element* parent, Props props);

    void update() override;

private:
    AdjustArrows mArrows;
};

} // namespace heroes::ui
