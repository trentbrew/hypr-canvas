#pragma once
// Figma-style camera gestures. Included by main.cpp after the zoom state. Off until hl.plugin.canvas.gestures(true).
#include <hyprland/src/devices/IPointer.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/layout/target/Target.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/state/ViewState.hpp>
#include <linux/input-event-codes.h>

namespace Gestures {
    using Clock = std::chrono::steady_clock;
    enum class Scroll { APP, PAN, ZOOM };

    static constexpr double MIN_ZOOM = 0.1, MAX_ZOOM = 3.0;
    static constexpr auto   SCROLL_GAP   = std::chrono::milliseconds(200);
    static constexpr auto   DOUBLE_CLICK = std::chrono::milliseconds(400);
    static constexpr double APP_ZOOM     = 0.85; // below this, windows are objects to move; from here up, apps to use

    static bool              enabled = false;
    static Vector2D          remainder; // sub-pixel part of the last shift, so slow pans do not stall
    static Scroll            scroll = Scroll::APP;
    static Clock::time_point lastScroll;
    static uint32_t          grabButton = 0; // button that is dragging the canvas, 0 when none
    static Vector2D          grabLast;
    static bool              movingWindow = false; // the grab holds a window (zoomed out) rather than the canvas
    static PHLWINDOWREF      dragged;
    static Vector2D          dragRemainder;
    static PHLWINDOWREF      lastClicked;
    static Clock::time_point lastClick;
    static double            pinchStart = 1.0;
    static bool              pinching   = false;
    static std::vector<CHyprSignalListener> listeners;

    static PHLWORKSPACE workspace() {
        auto mon = Desktop::focusState()->monitor();
        // A special workspace (dialog, scratchpad) is open on top: leave all input to it.
        auto ws = mon && !mon->m_activeSpecialWorkspace ? mon->m_activeWorkspace : nullptr;
        return ws && !Fullscreen::controller()->hasFullscreen(ws) ? ws : nullptr;
    }

    static Vector2D center() {
        auto mon = Desktop::focusState()->monitor();
        return mon ? mon->m_position + mon->m_size / 2.0 : Vector2D{};
    }

    static double factor(const PHLWORKSPACE& ws) {
        auto z = zoomOf(ws);
        return z ? z->factor : 1.0;
    }

    static std::vector<PHLWINDOW> windows(const PHLWORKSPACE& ws) {
        std::vector<PHLWINDOW> out;
        for (auto const& w : Desktop::windowState()->windows()) {
            if (w && w->mapped() && w->isFloating() && w->m_workspace == ws && w->layoutTarget())
                out.push_back(w);
        }
        return out;
    }

    static void shift(const PHLWORKSPACE& ws, const Vector2D& delta, bool animate) {
        remainder = remainder + delta;
        const Vector2D step = {std::round(remainder.x), std::round(remainder.y)};
        remainder           = remainder - step;
        if (step.x == 0 && step.y == 0)
            return;
        for (auto const& w : windows(ws)) {
            auto t = w->layoutTarget();
            g_layoutManager->moveTarget(step, t);
            if (!animate)
                t->warpPositionSize();
        }
        damageAllMonitors();
    }

    // Changes the zoom while keeping the canvas point under `at` where it is on screen.
    static void zoomAt(const PHLWORKSPACE& ws, const Vector2D& at, double to, bool animate) {
        const double from = factor(ws);
        to                = std::clamp(to, MIN_ZOOM, MAX_ZOOM);
        if (std::abs(to - 1.0) < 0.005)
            to = 1.0;
        shift(ws, (at - center()) * (1.0 / to - 1.0 / from), animate);
        setZoom(ws, to, center());
        if (!animate) {
            for (auto& z : g_zooms) {
                if (z.ws.lock() == ws)
                    z.from = z.to;
            }
        }
        damageAllMonitors();
    }

    static void fit(const PHLWORKSPACE& ws) {
        const auto ww = windows(ws);
        auto       mon = Desktop::focusState()->monitor();
        if (ww.empty() || !mon)
            return;
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (auto const& w : ww) {
            const CBox b = w->layoutTarget()->position();
            x0 = std::min(x0, b.x), y0 = std::min(y0, b.y), x1 = std::max(x1, b.x + b.w), y1 = std::max(y1, b.y + b.h);
        }
        const double f = std::clamp(0.9 * std::min(mon->m_size.x / (x1 - x0), mon->m_size.y / (y1 - y0)), MIN_ZOOM, 1.0);
        shift(ws, center() - Vector2D{(x0 + x1) / 2.0, (y0 + y1) / 2.0}, true);
        setZoom(ws, f, center());
        damageAllMonitors();
    }

    // Nothing under the pointer except the wallpaper.
    static bool overEmpty() {
        auto surface = g_pSeatManager->m_state.pointerFocus.lock();
        if (!surface)
            return true;
        auto wls  = Desktop::View::CWLSurface::fromResource(surface);
        auto view = wls ? wls->view() : nullptr;
        auto ls   = view ? Desktop::View::CLayerSurface::fromView(view) : nullptr;
        return ls && ls->m_layer <= 1; // background and bottom layers
    }

    // A bar, menu or launcher drawn above the windows: never part of the canvas.
    static bool overPanel() {
        auto surface = g_pSeatManager->m_state.pointerFocus.lock();
        auto wls     = surface ? Desktop::View::CWLSurface::fromResource(surface) : nullptr;
        auto view    = wls ? wls->view() : nullptr;
        auto ls      = view ? Desktop::View::CLayerSurface::fromView(view) : nullptr;
        return ls && ls->m_layer >= 2;
    }

    // The floating window under the pointer, when zoomed out far enough that it is an object rather than an app.
    static PHLWINDOW objectAt(const PHLWORKSPACE& ws, const Vector2D& pos) {
        if (factor(ws) >= APP_ZOOM || overPanel())
            return nullptr;
        auto w = Desktop::viewState()->hitTest().windowAt(pos, Desktop::View::INPUT_EXTENTS | Desktop::View::ALLOW_FLOATING);
        return w && w->isFloating() && w->m_workspace == ws && w->layoutTarget() ? w : nullptr;
    }

    static void flyTo(const PHLWORKSPACE& ws, const PHLWINDOW& w) {
        const CBox b = w->layoutTarget()->position();
        shift(ws, center() - Vector2D{b.x + b.w / 2.0, b.y + b.h / 2.0}, true);
        setZoom(ws, 1.0f, center());
        damageAllMonitors();
    }

    static bool held(uint32_t mask) {
        return ((uint32_t)g_pInputManager->getModsFromAllKBs() & mask) != 0;
    }
    static constexpr uint32_t SHIFT = 1, CTRL = 4, ALT = 8, SUPER = 64;

    static void onAxis(const IPointer::SAxisEvent& e, Event::SCallbackInfo& info) {
        auto ws = enabled ? workspace() : nullptr;
        if (!ws)
            return;
        // One swipe keeps its meaning, even when a window slides under the pointer halfway through.
        const auto now = Clock::now();
        if (now - lastScroll > SCROLL_GAP)
            scroll = held(CTRL | SUPER) ? Scroll::ZOOM : held(ALT) || overEmpty() || (factor(ws) < APP_ZOOM && !overPanel()) ? Scroll::PAN : Scroll::APP;
        lastScroll = now;
        if (scroll == Scroll::APP)
            return;
        info.cancelled = true;
        if (scroll == Scroll::ZOOM) {
            if (e.axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
                zoomAt(ws, g_pInputManager->getMouseCoordsInternal(), factor(ws) * std::exp(-e.delta * 0.01), false);
            return;
        }
        const double d = -e.delta / factor(ws);
        shift(ws, e.axis == WL_POINTER_AXIS_VERTICAL_SCROLL ? Vector2D{0.0, d} : Vector2D{d, 0.0}, false);
    }

    static void onButton(const IPointer::SButtonEvent& e, Event::SCallbackInfo& info) {
        if (e.state != WL_POINTER_BUTTON_STATE_PRESSED) {
            if (grabButton && e.button == grabButton) {
                grabButton     = 0;
                movingWindow   = false;
                dragged.reset();
                info.cancelled = true;
            }
            return;
        }
        if (!enabled || grabButton || !workspace())
            return;
        const auto pos = g_pInputManager->getMouseCoordsInternal();
        if (e.button == BTN_LEFT && !held(SHIFT | CTRL | ALT | SUPER)) {
            if (auto w = objectAt(workspace(), pos)) {
                const auto now    = Clock::now();
                const bool twice  = lastClicked.lock() == w && now - lastClick < DOUBLE_CLICK;
                lastClicked       = twice ? PHLWINDOWREF{} : PHLWINDOWREF{w};
                lastClick         = now;
                grabButton        = e.button; // also swallows the release, so the app never sees half a click
                grabLast          = pos;
                dragRemainder     = {};
                info.cancelled    = true;
                Desktop::focusState()->fullWindowFocus(w, Desktop::FOCUS_REASON_CLICK);
                Desktop::windowState()->raise(w);
                movingWindow = true;
                if (twice)
                    flyTo(workspace(), w); // and leave the window alone until the button is released
                else
                    dragged = w;
                return;
            }
        }
        const bool anywhere = e.button == BTN_MIDDLE || (e.button == BTN_LEFT && held(SHIFT) && held(CTRL));
        if (anywhere || (e.button == BTN_LEFT && overEmpty())) {
            grabButton     = e.button;
            grabLast       = g_pInputManager->getMouseCoordsInternal();
            info.cancelled = true;
        }
    }

    static void onMove(const Vector2D& pos) {
        auto ws = grabButton ? workspace() : nullptr;
        if (!ws)
            return;
        const Vector2D delta = (pos - grabLast) / factor(ws);
        grabLast             = pos;
        if (!movingWindow) {
            shift(ws, delta, false);
            return;
        }
        auto w = dragged.lock();
        auto t = w && w->layoutTarget() && factor(ws) < APP_ZOOM ? w->layoutTarget() : nullptr;
        if (!t)
            return;
        dragRemainder       = dragRemainder + delta;
        const Vector2D step = {std::round(dragRemainder.x), std::round(dragRemainder.y)};
        dragRemainder       = dragRemainder - step;
        if (step.x == 0 && step.y == 0)
            return;
        g_layoutManager->moveTarget(step, t);
        t->warpPositionSize();
        damageAllMonitors();
    }

    static void init() {
        auto& ev = Event::bus()->m_events;
        listeners.push_back(ev.input.mouse.axis.listen([](const IPointer::SAxisEvent& e, Event::SCallbackInfo& i) { onAxis(e, i); }));
        listeners.push_back(ev.input.mouse.button.listen([](const IPointer::SButtonEvent& e, Event::SCallbackInfo& i) { onButton(e, i); }));
        listeners.push_back(ev.input.mouse.move.listen([](const Vector2D& p, Event::SCallbackInfo&) { onMove(p); }));
        listeners.push_back(ev.gesture.pinch.begin.listen([](const IPointer::SPinchBeginEvent& e, Event::SCallbackInfo& i) {
            auto ws = enabled && e.fingers == 2 ? workspace() : nullptr;
            if (!(pinching = ws != nullptr))
                return;
            pinchStart  = factor(ws);
            i.cancelled = true;
        }));
        listeners.push_back(ev.gesture.pinch.update.listen([](const IPointer::SPinchUpdateEvent& e, Event::SCallbackInfo& i) {
            auto ws = pinching ? workspace() : nullptr;
            if (!ws)
                return;
            i.cancelled = true;
            shift(ws, e.delta / factor(ws), false);
            zoomAt(ws, g_pInputManager->getMouseCoordsInternal(), pinchStart * e.scale, false);
        }));
        listeners.push_back(ev.gesture.pinch.end.listen([](const IPointer::SPinchEndEvent&, Event::SCallbackInfo& i) {
            i.cancelled = pinching;
            pinching    = false;
        }));

        auto fn = [](const char* name, PLUGIN_LUA_FN f) { HyprlandAPI::addLuaFunction(PHANDLE, "canvas", name, f); };
        fn("gestures", [](lua_State* L) -> int { enabled = lua_toboolean(L, 1); return 0; });
        fn("pan", [](lua_State* L) -> int { // screen pixels; moves the camera, so windows go the other way
            if (auto ws = workspace())
                shift(ws, Vector2D{-luaL_checknumber(L, 1), -luaL_checknumber(L, 2)} / factor(ws), true);
            return 0;
        });
        fn("zoom_by", [](lua_State* L) -> int {
            if (auto ws = workspace())
                zoomAt(ws, center(), factor(ws) * luaL_checknumber(L, 1), true);
            return 0;
        });
        fn("zoom_to", [](lua_State* L) -> int {
            if (auto ws = workspace())
                zoomAt(ws, center(), luaL_checknumber(L, 1), true);
            return 0;
        });
        fn("fit", [](lua_State*) -> int {
            if (auto ws = workspace())
                fit(ws);
            return 0;
        });
        fn("factor", [](lua_State* L) -> int {
            auto ws = workspace();
            lua_pushnumber(L, ws ? factor(ws) : 1.0);
            return 1;
        });
        // Nested sessions get no pinch events; this feeds a two-finger pinch through the same listeners.
        fn("simulate_pinch", [](lua_State* L) -> int {
            const double         scale = luaL_checknumber(L, 1);
            Event::SCallbackInfo i;
            auto&                p = Event::bus()->m_events.gesture.pinch;
            p.begin.emit(IPointer::SPinchBeginEvent{.timeMs = 0, .fingers = 2}, i);
            for (int s = 1; s <= 10; ++s)
                p.update.emit(IPointer::SPinchUpdateEvent{.timeMs = 0, .fingers = 2, .delta = {}, .scale = 1.0 + (scale - 1.0) * s / 10.0, .rotation = 0.0}, i);
            p.end.emit(IPointer::SPinchEndEvent{}, i);
            return 0;
        });
    }

    static void exit() {
        listeners.clear();
        enabled = false;
    }
}
