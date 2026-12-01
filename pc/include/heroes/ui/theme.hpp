#pragma once

#include <RmlUi/Core/Types.h>

namespace Rml {
class Context;
}

namespace heroes::ui::theme {

void attach(Rml::Context* context) noexcept;
void detach() noexcept;
void update() noexcept;
Rml::Colourb background() noexcept;

} // namespace heroes::ui::theme
