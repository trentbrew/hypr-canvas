-- Nested try-out of hypr-canvas. Uses ALT, because the host desktop keeps SUPER.
local root = os.getenv("CANVAS_ROOT")
local function canvas(a) return hl.dsp.exec_cmd(root .. "/target/release/hypr-canvas " .. a) end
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
-- CTRL works everywhere; ALT (Option) too. SUPER (Command) only for keys the host desktop leaves alone.
for _, mod in ipairs({ "CTRL", "ALT" }) do
  for _, d in ipairs({ "left", "right", "up", "down" }) do
    hl.bind(mod .. " + " .. d, canvas("pan " .. d), { repeating = true })
    hl.bind(mod .. " + SHIFT + " .. d, canvas("look " .. d))
  end
  hl.bind(mod .. " + mouse_up", canvas("zoom in"))
  hl.bind(mod .. " + mouse_down", canvas("zoom out"))
  hl.bind(mod .. " + Return", hl.dsp.exec_cmd("kitty"))
  hl.bind(mod .. " + mouse:272", hl.dsp.window.drag(), { mouse = true })
  hl.bind(mod .. " + SHIFT + mouse:272", canvas("drag-start pan"), { non_consuming = true })
  hl.bind(mod .. " + SHIFT + mouse:272", canvas("drag-end"), { release = true, non_consuming = true })
end
for _, mod in ipairs({ "CTRL", "ALT", "SUPER" }) do
  hl.bind(mod .. " + equal", canvas("zoom in"))
  hl.bind(mod .. " + minus", canvas("zoom out"))
  hl.bind(mod .. " + 0", canvas("zoom reset"))
end
