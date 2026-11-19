// runner.h -- the 2.0 screen runner: which theme, and which of its screens, is current.
//
// Stage 1: every screen is one classic block, drawn by today's engine screens
// (device/engine_adapter.cpp) and navigated by today's router (ui/router.h). The
// runner follows the router: when the router goes to an engine screen, the current
// theme screen becomes the one whose classic block draws it (the loader guarantees
// there is exactly one). escape() is the firmware-owned way out: it switches to the
// built-in theme's menu, whatever the active theme does.
#pragma once
#include "theme.h"
#include "../router.h"

namespace v2run {

static_assert((int)v2theme::C_SCAN == (int)uinav::Screen::Scan && (int)v2theme::C_DOMAIN == (int)uinav::Screen::Domain &&
              (int)v2theme::C_CODEX == (int)uinav::Screen::Codex && (int)v2theme::C_MENU == (int)uinav::Screen::Menu &&
              (int)v2theme::C_MESH == (int)uinav::Screen::Mesh && (int)v2theme::C_OMENS == (int)uinav::Screen::Omens &&
              (int)v2theme::C_ECHOES == (int)uinav::Screen::Echoes && (int)v2theme::C_ATTUNE == (int)uinav::Screen::Attune &&
              (int)v2theme::C_ASPECT == (int)uinav::Screen::Aspect && (int)v2theme::C_DETAIL == (int)uinav::Screen::Detail &&
              (int)v2theme::C_FILES == (int)uinav::Screen::Files && (int)v2theme::C_N == (int)uinav::Screen::Files + 1,
              "v2theme::Classic must list the engine screens in uinav::Screen order");

class Runner {
public:
    void begin(const v2theme::Theme* active, const v2theme::Theme* builtin) {
        theme_ = active; builtin_ = builtin; screen_ = active->start;
    }
    const v2theme::Theme& theme() const { return *theme_; }
    bool onBuiltin() const { return theme_ == builtin_; }
    int screen() const { return screen_; }

    // What the current screen's classic block draws.
    uinav::Screen classic() const {
        const v2theme::Screen& s = theme_->screens[screen_];
        return (uinav::Screen)theme_->blocks[s.first].classic;
    }

    void follow(uinav::Screen s) {
        const int i = theme_->screenFor((v2theme::Classic)s);
        if (i >= 0) screen_ = i;
    }

    void escape() {
        theme_ = builtin_;
        const int i = builtin_->screenFor(v2theme::C_MENU);
        screen_ = i >= 0 ? i : builtin_->start;
    }

private:
    const v2theme::Theme* theme_ = nullptr;
    const v2theme::Theme* builtin_ = nullptr;
    int screen_ = 0;
};

}  // namespace v2run
