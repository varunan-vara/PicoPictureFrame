-- Launcher: the root screen. Built into the firmware (doc/spec/main-menu.md, section 3).
-- Same contract as any app: init(), update(dt), draw() (doc/spec/lua-app-package.md, section 3).
--
-- Layout (320x240): a row of app cards, the selected one large in the middle with its neighbours
-- peeking in from the screen edges, and a menu bar below with three buttons. The middle button is
-- round, in the accent colour, and overflows the bar. A focus ring follows the joystick. Touch
-- works too: tap a card or button, swipe the cards.
--
-- Every colour comes from a theme file (themes/*.lua, next to this file) by name. Nothing here is a literal colour.

resolution = "full"             -- the launcher is the only thing running, so it can use the whole screen

local W, H = canvas.width, canvas.height

-- Theme ---------------------------------------------------------------------------------------

local THEME_NAME = "default-blue"   -- later: the saved choice (storage.save)

local function load_theme(name)
    local ok, t = pcall(require, "themes." .. name)
    if ok and type(t) == "table" then return t end
end

-- A key missing from the chosen theme comes from the default theme, and from there white, so a
-- half-written theme still draws
local default_theme = load_theme("default-blue") or {}
local theme = setmetatable(load_theme(THEME_NAME) or {}, {
    __index = function(_, key) return default_theme[key] or 0xFFFF end,
})

-- Layout --------------------------------------------------------------------------------------

local CARD_W, CARD_H = 224, 138     -- the selected card, and the size an app's splash should be
local CARD_CY = 95                  -- vertical centre of every card
local CARD_R = 10
local PEEK = 0.72                   -- neighbours are this much smaller
local GAP = 18                      -- between the selected card and a neighbour
local STEP = CARD_W / 2 + GAP + CARD_W * PEEK / 2   -- centre to centre, selected to neighbour

local BAR_X, BAR_Y, BAR_W, BAR_H, BAR_R = 70, 185, 180, 39, 10
local BTN_CY = 205
local BTN_CX = { 100, 160, 220 }    -- left, middle (the round one), right
local BIG_R = 25
local ICON = 24                     -- icon size, from PicoFirmware/src/launcher/icons
-- Left to right. Icons are single-colour shapes that take their colour from the theme
local BAR_ICONS = { "arrow-up-down", "power", "settings" }

local REPEAT_MS = 160               -- while a direction is held, move this often
local EASE_MS = 70                  -- animation time constant: smaller is snappier
local TOAST_MS = 2500               -- shortest time a banner stays, longer for long messages
local TOAST_MS_PER_CHAR = 45        -- extra time per character of detail, so it can be read
local TOAST_MAX_MS = 9000
local DETAIL_CHARS = 46             -- characters per detail line, at scale 1 inside the banner
local DETAIL_LINES = 4

-- State ---------------------------------------------------------------------------------------

local apps = {}
local index = 1                     -- selected app
local scroll = 1.0                  -- eased towards index, so cards glide
local focus = "cards"               -- "cards" or "bar"
local bar = 2                       -- focused bar button, 1..3
local ring = { x = 0, y = 0, w = 0, h = 0, r = 0 }
local clock = 0
local rep = 0
local toast = { headline = nil, lines = {}, error = false, till = 0 }

local function floor(v) return math.floor(v + 0.5) end   -- an integer: canvas calls take whole pixels

-- Breaks text into lines of at most `width` characters at spaces, cutting the last allowed line
-- short with ".." only if there is more text than lines
local function wrap(text, width, max_lines)
    local lines, line = {}, ""
    for word in text:gmatch("%S+") do
        if #line > 0 and #line + 1 + #word > width then
            lines[#lines + 1], line = line, ""
        end
        while #word > width do                      -- a word longer than a whole line
            lines[#lines + 1], word = word:sub(1, width), word:sub(width + 1)
        end
        line = #line > 0 and line .. " " .. word or word
    end
    if #line > 0 then lines[#lines + 1] = line end
    if #lines > max_lines then
        lines[max_lines] = lines[max_lines]:sub(1, width - 2) .. ".."
        for i = max_lines + 1, #lines do lines[i] = nil end
    end
    return lines
end

-- A banner: a short headline, and optionally a sentence or two saying what happened and what to do
local function show_toast(headline, detail, is_error)
    toast.headline = headline
    toast.lines = detail and wrap(detail, DETAIL_CHARS, DETAIL_LINES) or {}
    toast.error = is_error or false
    local ms = TOAST_MS + #(detail or "") * TOAST_MS_PER_CHAR
    toast.till = clock + math.min(ms, TOAST_MAX_MS)
end

-- Geometry ------------------------------------------------------------------------------------

-- Rectangle of a card whose position is `pos` cards away from the middle (0 = selected, -1 = the
-- one on its left). Size shrinks to PEEK by |pos| = 1 and then stays
local function card_rect(pos)
    local t = math.min(math.abs(pos), 1)
    local s = 1 - (1 - PEEK) * t
    local w, h = CARD_W * s, CARD_H * s
    local cx = W / 2 + STEP * pos
    return floor(cx - w / 2), floor(CARD_CY - h / 2), floor(w), floor(h)
end

local function ring_target()
    if focus == "cards" then
        local x, y, w, h = card_rect(0)
        return x - 5, y - 5, w + 10, h + 10, CARD_R + 5
    elseif bar == 2 then
        return BTN_CX[2] - 30, BTN_CY - 30, 60, 60, 30     -- radius = half the side: a circle
    end
    return BTN_CX[bar] - 16, BTN_CY - 16, 32, 32, 8
end

-- Actions -------------------------------------------------------------------------------------

local function launch()
    local app = apps[index]
    if not app.can_start then
        show_toast("Can't run this app",
            app.name .. " needs engine API level " .. tostring(app.api) ..
            ", which this firmware does not have. Update the firmware, or install an older version of the app.",
            true)
        return
    end
    local err = system.launch(app.id)       -- returns only on failure
    if err then show_toast("Could not start app", app.name .. ": " .. tostring(err), true) end
end

local function activate(button)
    if button == 1 then
        show_toast("Arrows button", "This button has no action yet.")
    elseif button == 2 then
        launch()
    else
        show_toast("Settings", "The settings screen is not built yet. It will hold device settings such as brightness.")
    end
end

local function select_app(i)
    index = math.max(1, math.min(#apps, i))
end

-- Fires when the button went down, then again every REPEAT_MS while it stays held
local function stepping(btn, dt)
    if input.pressed(btn) then rep = 0; return true end
    if input.held(btn) then
        rep = rep + dt
        if rep >= REPEAT_MS then rep = rep - REPEAT_MS; return true end
    end
    return false
end

local function handle_buttons(dt)
    if input.pressed(BTN.B) then toast.till = 0 end         -- B closes a banner early
    local left, right = stepping(BTN.LEFT, dt), stepping(BTN.RIGHT, dt)
    if focus == "cards" then
        if left then select_app(index - 1) end
        if right then select_app(index + 1) end
        if input.pressed(BTN.DOWN) then focus, bar = "bar", 2 end
        if input.pressed(BTN.A) then launch() end
    else
        if left then bar = math.max(1, bar - 1) end
        if right then bar = math.min(3, bar + 1) end
        if input.pressed(BTN.UP) or input.pressed(BTN.B) then focus = "cards" end
        if input.pressed(BTN.A) then activate(bar) end
    end
end

local function handle_touch(g, x, y, start_y)
    if g == touch.SWIPE_LEFT and start_y < BAR_Y - 10 then
        focus = "cards"; select_app(index + 1)
    elseif g == touch.SWIPE_RIGHT and start_y < BAR_Y - 10 then
        focus = "cards"; select_app(index - 1)
    elseif g == touch.TAP then
        local dx, dy = x - BTN_CX[2], y - BTN_CY
        if dx * dx + dy * dy <= (BIG_R + 5) * (BIG_R + 5) then
            focus, bar = "bar", 2; activate(2)
        elseif y >= BAR_Y and y < BAR_Y + BAR_H and x >= BAR_X and x < BAR_X + BAR_W then
            focus = "bar"
            if x < BTN_CX[2] - BIG_R - 5 then bar = 1; activate(1)
            elseif x > BTN_CX[2] + BIG_R + 5 then bar = 3; activate(3) end
        elseif y < BAR_Y - 10 then
            local cx, cy, cw, ch = card_rect(0)
            if x < cx - 4 then select_app(index - 1)
            elseif x > cx + cw + 4 then select_app(index + 1)
            elseif y >= cy and y < cy + ch then focus = "cards"; launch() end
        end
    end
end

-- Drawing -------------------------------------------------------------------------------------

-- The title is left aligned in the bottom corner of the card, in the largest font that fits,
-- and cut short with ".." only if even the smallest does not
local TITLE_FONTS = { "inter24", "inter16" }

-- Cuts s with ".." until it is at most width pixels wide
local function shorten(s, width, font)
    local w, h = canvas.text_size(s, font)
    while w > width and #s > 1 do
        s = s:sub(1, #s - 3) .. ".."
        w, h = canvas.text_size(s, font)
    end
    return s, h
end

local function fit_title(name, width)
    for _, font in ipairs(TITLE_FONTS) do
        local w, h = canvas.text_size(name, font)
        if w <= width then return name, font, h end
    end
    local font = TITLE_FONTS[#TITLE_FONTS]
    local title, h = shorten(name, width, font)
    return title, font, h
end

local function draw_card(app, pos)
    local x, y, w, h = card_rect(pos)
    if x + w <= 0 or x >= W then return end
    if app.splash then
        canvas.draw_sprite_scaled(app.splash, x, y, w, h)
        canvas.round_corners(x, y, w, h, CARD_R, theme.background)
    else
        canvas.fill_round_rect(x, y, w, h, CARD_R, theme.card)
    end

    local title, font, th = fit_title(app.name, w - 24)
    local tx, ty = x + 12, y + h - 12 - th
    -- Art can be any colour, so its titles have their own pair of colours
    local ink, halo = theme.text, theme.text_shadow
    if app.splash then ink, halo = theme.text_on_art, theme.text_on_art_shadow end
    canvas.text(tx + 1, ty + 1, title, 1, halo, nil, font)
    canvas.text(tx, ty, title, 1, ink, nil, font)
    if not app.can_start then
        canvas.text(x + 12, y + 10, "UNAVAILABLE", 1, theme.status_error)
    end
end

local icons = {}                    -- sprites, loaded in init()
local wifi_icons = {}               -- [true] connected, [false] not

local function draw_icon(slot, color)
    canvas.draw_sprite_tinted(icons[slot], BTN_CX[slot] - ICON / 2, BTN_CY - ICON / 2, color)
end

-- Soft shadow under the bar, like a web box-shadow (0 4px 12px). The canvas has no blending, so
-- it is a stack of rounded rectangles, each a pixel bigger and lighter than the last, painted
-- from the biggest down. The colours are worked out once, from the theme
local SHADOW_DY, SHADOW_SPREAD, SHADOW_STRENGTH = 4, 12, 0.35
local shadow_steps = {}

local function mix(from, to, t)         -- RGB565 colour t of the way from `from` to `to`
    local function lerp(a, b) return math.floor(a + (b - a) * t + 0.5) end
    return lerp(from >> 11, to >> 11) << 11 | lerp((from >> 5) & 63, (to >> 5) & 63) << 5 | lerp(from & 31, to & 31)
end

local function build_shadow()
    for k = 0, SHADOW_SPREAD - 1 do
        local fade = 1 - k / SHADOW_SPREAD
        shadow_steps[k] = mix(theme.background, theme.shadow, SHADOW_STRENGTH * fade * fade)
    end
end

local function draw_bar_shadow()
    for k = SHADOW_SPREAD - 1, 0, -1 do
        canvas.fill_round_rect(BAR_X - k, BAR_Y - k + SHADOW_DY, BAR_W + 2 * k, BAR_H + 2 * k, BAR_R + k, shadow_steps[k])
    end
end

local function draw_bar()
    canvas.fill_round_rect(BAR_X, BAR_Y, BAR_W, BAR_H, BAR_R, theme.bar)
    draw_icon(1, theme.dim)
    draw_icon(3, theme.dim)
    canvas.fill_circle(BTN_CX[2], BTN_CY, BIG_R, theme.accent)
    draw_icon(2, theme.accent_ink)
end

-- Top right corner: the time, then the Wi-Fi icon. The time is "--:--" until the clock is set
local function draw_status()
    local x = W - ICON - 4
    canvas.draw_sprite_tinted(wifi_icons[system.wifi() and true or false], x, 0, theme.dim)
    local hour, minute = time.clock()
    local text = hour and string.format("%02d:%02d", hour, minute) or "--:--"
    local w, h = canvas.text_size(text, "inter16")
    canvas.text(x - 4 - w, (ICON - h) // 2, text, 1, theme.dim, nil, "inter16")
end

local function draw_ring()
    local x, y, w, h, r = floor(ring.x), floor(ring.y), floor(ring.w), floor(ring.h), floor(ring.r)
    canvas.round_rect(x, y, w, h, r, theme.focus_ring)
    canvas.round_rect(x + 1, y + 1, w - 2, h - 2, math.max(r - 1, 0), theme.focus_ring)
end

local function draw_toast()
    if not toast.headline or clock >= toast.till then return end
    local fill = toast.error and theme.status_error or theme.toast
    local head = shorten(toast.headline, W - 24 - 20, "inter16")
    local h = 8 + 16 + (#toast.lines > 0 and 4 + 10 * #toast.lines or 0)
    canvas.fill_round_rect(12, 4, W - 24, h, 8, fill)
    canvas.text(22, 7, head, 1, theme.toast_text, nil, "inter16")
    for i, line in ipairs(toast.lines) do
        canvas.text(22, 28 + 10 * (i - 1), line, 1, theme.toast_text)
    end
end

-- Cards nearest the middle are drawn last, so they sit on top while two cards cross
local visible = {}
local function by_distance(a, b)
    return math.abs(a - scroll) > math.abs(b - scroll)
end

local function draw_cards()
    local n = 0
    for i = math.max(1, math.floor(scroll) - 1), math.min(#apps, math.ceil(scroll) + 1) do
        n = n + 1
        visible[n] = i
    end
    for i = n + 1, #visible do visible[i] = nil end
    table.sort(visible, by_distance)
    for _, i in ipairs(visible) do draw_card(apps[i], i - scroll) end
end

-- Contract ------------------------------------------------------------------------------------

function init()
    build_shadow()
    for slot, name in ipairs(BAR_ICONS) do icons[slot] = assets.load(name) end
    wifi_icons[true], wifi_icons[false] = assets.load("wifi"), assets.load("wifi-off")
    apps = system.apps()
    -- The Debug app is the default only when there is nothing else
    index = #apps > 1 and 2 or 1
    scroll = index
    local x, y, w, h, r = ring_target()
    ring.x, ring.y, ring.w, ring.h, ring.r = x, y, w, h, r
    local err = system.last_error()
    if err then show_toast("The last app ended with an error", tostring(err), true) end
end

function update(dt)
    clock = clock + dt
    handle_buttons(dt)
    while true do
        local g, x, y, _, start_y = touch.poll()
        if not g then break end
        handle_touch(g, x, y, start_y)
    end

    local k = 1 - math.exp(-dt / EASE_MS)
    scroll = scroll + (index - scroll) * k
    if math.abs(index - scroll) < 0.002 then scroll = index end
    local x, y, w, h, r = ring_target()
    ring.x, ring.y, ring.w = ring.x + (x - ring.x) * k, ring.y + (y - ring.y) * k, ring.w + (w - ring.w) * k
    ring.h, ring.r = ring.h + (h - ring.h) * k, ring.r + (r - ring.r) * k
end

function draw()
    canvas.fill_rect(0, 0, W, H, theme.background)
    draw_status()
    draw_cards()
    draw_bar_shadow()
    draw_bar()
    draw_ring()
    draw_toast()
end
