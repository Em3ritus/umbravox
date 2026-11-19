// gesture.h -- a press on a list (stage 4, plan decisions 1-5): pure, no clock of its own. The runner starts it when a
// queued press lands on the screen's list and samples it with the touch panel's state.
//   - A tap fires on LIFT, and only if the finger's largest excursion stayed within SLOP_PX in x and y (coming back to
//     the start does not make a drag a tap).
//   - A vertical excursion past SLOP_PX makes it a drag (never both): EV_DRAG once, then whole rows via takeRows (the
//     remainder kept, as v1's dragAccum). The runner then disarms the way out for that press.
//   - The row's key is copied at touch-down: the lift opens it even if the list reorders meanwhile (v1's HitCtx rule).
//   - touchDowns: the sampler's count of touch-down edges; a change while down means the finger lifted in between, so
//     the press ends there (a quick double tap seen as one long press by the loop).
#pragma once
#include <stdint.h>
#include <string.h>

namespace v2touch {

constexpr int SLOP_PX = 6;              // v1 measured TAP_SLOP 6 / DRAG_START 5 on these panels
constexpr bool FOLLOW_FINGER = true;    // drag up shows later rows (a phone); false: the finger pushes the viewport (v1 CYD)

// The scroll offset a drag may reach (plan decision 2): [0, max(0, total - shown)], but never forward of where the
// pager left it on a short last page.
inline int clampScroll(int total, int shown, int cur, int want) {
    const int most = total - shown > 0 ? total - shown : 0;
    if (want < 0) return 0;
    if (want <= most) return want;
    if (cur > most) return want < cur ? want : cur;
    return most;
}

class ListGesture {
public:
    enum Ev : uint8_t { EV_NONE, EV_DRAG, EV_TAP, EV_GONE };   // GONE: the press ended without a tap

    void press(int x, int y, int row, const char* key) {
        active_ = true; dragging_ = false; sampled_ = false;
        x0_ = x; y0_ = y; lastY_ = y; maxDx_ = maxDy_ = 0; accum_ = 0; row_ = row;
        size_t i = 0;
        for (; key && key[i] && i + 1 < sizeof key_; ++i) key_[i] = key[i];
        key_[i] = 0;
    }
    Ev sample(bool down, int x, int y, uint32_t touchDowns) {
        if (!active_) return EV_NONE;
        if (down && sampled_ && touchDowns != downs_) return end();   // lifted and pressed again between two samples
        if (!down) return end();
        if (!sampled_) { sampled_ = true; downs_ = touchDowns; }
        const int dx = x > x0_ ? x - x0_ : x0_ - x, dy = y > y0_ ? y - y0_ : y0_ - y;
        if (dx > maxDx_) maxDx_ = dx;
        if (dy > maxDy_) maxDy_ = dy;
        accum_ += FOLLOW_FINGER ? lastY_ - y : y - lastY_;
        lastY_ = y;
        if (!dragging_ && maxDy_ > SLOP_PX) { dragging_ = true; return EV_DRAG; }
        return EV_NONE;
    }
    // Whole rows moved since the last take (0 unless dragging), the remainder kept.
    int takeRows(int rowH) {
        if (!dragging_ || rowH <= 0) return 0;
        const int n = accum_ / rowH;
        accum_ -= n * rowH;
        return n;
    }
    bool active() const { return active_; }
    bool dragging() const { return dragging_; }
    int row() const { return row_; }
    const char* key() const { return key_; }
    void cancel() { active_ = dragging_ = false; }

private:
    Ev end() {
        const bool tap = !dragging_ && maxDx_ <= SLOP_PX && maxDy_ <= SLOP_PX;
        active_ = dragging_ = false;
        return tap ? EV_TAP : EV_GONE;
    }
    bool active_ = false, dragging_ = false, sampled_ = false;
    int x0_ = 0, y0_ = 0, lastY_ = 0, maxDx_ = 0, maxDy_ = 0, accum_ = 0, row_ = -1;
    uint32_t downs_ = 0;
    char key_[20] = "";
};

}  // namespace v2touch
