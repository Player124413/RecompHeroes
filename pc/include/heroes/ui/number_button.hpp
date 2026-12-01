#pragma once

#include "heroes/ui/adjust_arrows.hpp"

#include <borealis/ui/number_button.hpp>

#include <functional>

namespace heroes::ui {

class NumberButton : public borealis::ui::NumberButton {
public:
    NumberButton(Rml::Element* parent, Props props);

    void update() override;

protected:
    bool handle_nav_command(borealis::ui::NavCommand cmd) override;

private:
    std::function<int()> mGetValue;
    int mMin;
    int mMax;
    bool mAdjustable;
    AdjustArrows mArrows;
};

} // namespace heroes::ui
