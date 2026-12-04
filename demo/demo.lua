-- Nested try-out of hypr-canvas. Uses ALT, because the host desktop keeps SUPER.
local root = os.getenv("CANVAS_ROOT")
hl.monitor({ output = "", mode = "preferred", position = "auto", scale = 1 })
hl.config({
  general = { gaps_in = 0, gaps_out = 0, border_size = 2 },
  decoration = { rounding = 8 },
  binds = { scroll_event_delay = 30 },
  misc = { disable_hyprland_logo = true, disable_splash_rendering = true, background_color = 0xff161616 },
})
hl.window_rule({ name = "float", match = { class = ".*" }, float = true })
hl.window_rule({ name = "nomax", match = { class = ".*" }, suppress_event = "maximize fullscreen" })
hl.on("hyprland.start", function() hl.exec_cmd("bash " .. root .. "/demo/start.sh") end)
-- Scroll, pinch and drag gestures live in the plugin (plugin/gestures.hpp). These are the keys.
-- CTRL works everywhere; ALT (Option) too. SUPER (Command) only for keys the host desktop leaves alone.
local function plugin(name, ...)
  local args = { ... }
  return function() if hl.plugin.canvas then hl.plugin.canvas[name](table.unpack(args)) end end
end
for _, mod in ipairs({ "CTRL", "ALT" }) do
  hl.bind(mod .. " + left", plugin("pan", -250, 0), { repeating = true })
  hl.bind(mod .. " + right", plugin("pan", 250, 0), { repeating = true })
  hl.bind(mod .. " + up", plugin("pan", 0, -250), { repeating = true })
  hl.bind(mod .. " + down", plugin("pan", 0, 250), { repeating = true })
  hl.bind(mod .. " + Return", hl.dsp.exec_cmd("kitty"))
  hl.bind(mod .. " + mouse:272", hl.dsp.window.drag(), { mouse = true })
end
for _, mod in ipairs({ "CTRL", "ALT", "SUPER" }) do
  hl.bind(mod .. " + equal", plugin("zoom_by", 1.2))
  hl.bind(mod .. " + minus", plugin("zoom_by", 1 / 1.2))
  hl.bind(mod .. " + 0", plugin("zoom_to", 1))
  hl.bind(mod .. " + 1", plugin("fit"))
end
