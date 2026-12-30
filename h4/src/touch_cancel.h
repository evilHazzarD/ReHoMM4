#pragma once
#include <SDL3/SDL.h>

namespace h4 {
// Only the runtime's synthetic held-touch cancellation uses this combination.
// Physical mouse, gamepad and ordinary touch releases remain ordinary clicks.
inline bool IsCanceledTouchRelease(const SDL_Event& e) {
  return e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.which == SDL_TOUCH_MOUSEID &&
         e.button.clicks == 0;
}
}  // namespace h4
