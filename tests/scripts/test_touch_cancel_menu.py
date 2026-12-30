from pathlib import Path
import tempfile, subprocess
root=Path(__file__).resolve().parents[2]
src=(root/'h4/src/menu_button_drawn.cpp').read_text()
start=src.index('bool OnEvent(void*, SDL_Event* e)')
end=src.index('\n// The gamepad as the mouse',start)
on_event=src[start:end]
has_continue='g_continue_confirmed_click' in on_event
with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp); (work/'SDL3').mkdir()
    # Minimal SDL event ABI for the exact menu input handler; no SDL/game install required.
    (work/'SDL3/SDL.h').write_text('''#pragma once
#include <cstdint>
constexpr unsigned SDL_EVENT_MOUSE_MOTION=1, SDL_EVENT_MOUSE_BUTTON_DOWN=2, SDL_EVENT_MOUSE_BUTTON_UP=3;
constexpr unsigned SDL_BUTTON_LEFT=1, SDL_BUTTON_RIGHT=3, SDL_TOUCH_MOUSEID=0xffffffff;
struct SDL_Event { unsigned type=0; struct {float x=0,y=0;} motion;
  struct {float x=0,y=0; unsigned button=0,which=0,clicks=0;} button; };
inline uint64_t SDL_GetTicks() { return 1; }
''')
    before='''#include "touch_cancel.h"
#include <cassert>
#include <mutex>
std::mutex g_mu;
struct Picture {int w=100,h=40;};
Picture g_gear;
const Picture* g_shown_pic=&g_gear;
bool g_open=false,g_taken=false,g_pressed=false,g_clicked=false,g_released=false,g_click_right=false;
float g_drag_x=-1,g_point_x=-1,g_point_y=-1,g_click_x=0,g_click_y=0,g_press_x=0,g_press_y=0;
uint64_t g_point_ms=0;
float g_hit[4]={0,0,100,40};
'''
    if has_continue:
        before+='''bool g_continue_down=false,g_continue_confirmed_click=false,g_continue_drawn=true;
int g_icons_x=60,g_continue_width=40;
constexpr int kGearGap=8,kGearSide=40;
bool ToPicture(float x,float y,int,int,float* px,float* py) {*px=x;*py=y;return true;}
'''
        # Pull the real dispatch predicate out of ShowLanguageButton, not a second implementation.
        needle='if (shown && g_continue_drawn && g_continue_confirmed_click'
        pos=src.index(needle)
        dispatch=src[pos:src.index(';',pos)+1]
        before+='''bool Dispatch() {
  const bool shown=true, in=true; const int rx=int(g_click_x)-g_icons_x; const float py=g_click_y;
  bool g_continue_request=false;
  if (g_clicked) { '''+dispatch+''' }
  return g_continue_request;
}
'''
    else:
        before+='bool Dispatch() {return g_clicked;}\n'
    after='''void Event(unsigned type,unsigned which=0,unsigned clicks=1,float x=30) {
  SDL_Event e; e.type=type; e.button={x,20,SDL_BUTTON_LEFT,which,clicks}; OnEvent(nullptr,&e);
}
void CheckCancel() {
  Event(SDL_EVENT_MOUSE_BUTTON_DOWN);
  Event(SDL_EVENT_MOUSE_BUTTON_UP,SDL_TOUCH_MOUSEID,0);
  assert(!g_clicked && !g_pressed && g_released && g_drag_x<0 && !Dispatch());
  // Release without a new down cannot continue (other native controls retain
  // their ordinary click semantics; stale finger-up is suppressed by the latch).
}
int main() {
  // Same marker emitted for explicit finger cancel, focus/background loss and
  // transition to a second finger. Exercise the exact menu handler each time.
  for (int reason=0;reason<3;++reason) CheckCancel();
  Event(SDL_EVENT_MOUSE_BUTTON_DOWN);
  Event(SDL_EVENT_MOUSE_BUTTON_UP);
  assert(g_clicked && Dispatch());
  g_clicked=false;
  // A physical release with clicks=0 is NOT the reserved touch cancellation.
  Event(SDL_EVENT_MOUSE_BUTTON_DOWN);
  Event(SDL_EVENT_MOUSE_BUTTON_UP,17,0);
  assert(g_clicked && Dispatch());
  g_clicked=false;
  // Settings slider/press: a canceled gesture leaves no click or staged drag.
  g_open=true;
  Event(SDL_EVENT_MOUSE_BUTTON_DOWN);
  assert(g_pressed);
  g_drag_x=42;
  Event(SDL_EVENT_MOUSE_BUTTON_UP,SDL_TOUCH_MOUSEID,0);
  assert(!g_pressed && !g_clicked && g_released && g_drag_x<0);
}
'''
    (work/'test.cpp').write_text(before+on_event+after)
    subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(work),'-I'+str(root/'h4/src'),str(work/'test.cpp'),'-o',str(work/'test')],check=True)
    subprocess.run([str(work/'test')],check=True)
print('Native menu release cancellation regression passed (Continue included: '+str(has_continue)+')')
