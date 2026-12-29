-- Lua spike benchmark (doc/plans/lua.md, section 8): the same scene as the C test in main.c.
-- 24 bouncing keyed sprites, a checkerboard background drawn by one C call, a "player" and the
-- FPS text. The C side calls init(w, h) once, then frame(n, fps) for every frame.
local N, SIZE = 24, 8
local W, H
local sprites = {}

local WHITE, RED, BLACK, YELLOW = 0xFFFF, 0xF800, 0x0000, 0xFFE0
local function rgb(r, g, b) return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3) end
local GREEN_A, GREEN_B = rgb(24, 96, 48), rgb(32, 128, 64)
local PLAYER = rgb(220, 40, 40)

function init(w, h)
    W, H = w, h
    math.randomseed(1)
    for i = 1, N do
        sprites[i] = {
            x = math.random(0, W - SIZE - 1), y = math.random(0, H - SIZE - 1),
            dx = math.random(-100, 99) / 50, dy = math.random(-100, 99) / 50,
            art = canvas.test_sprite(SIZE, rgb(80 + math.random(0, 175), 80 + math.random(0, 175), 80 + math.random(0, 175))),
        }
    end
end

function frame(n, fps)
    canvas.checkerboard(n, n // 2, GREEN_A, GREEN_B)

    for i = 1, N do
        local s = sprites[i]
        s.x = s.x + s.dx
        s.y = s.y + s.dy
        if s.x < 0 or s.x > W - SIZE then s.dx = -s.dx end
        if s.y < 0 or s.y > H - SIZE then s.dy = -s.dy end
        canvas.draw_sprite(s.art, math.floor(s.x), math.floor(s.y))
    end

    local px = W // 2 + math.floor(50 * math.sin(n * 0.05))
    local py = H // 2 + math.floor(30 * math.sin(n * 0.08))
    canvas.fill_rect(px - 5, py - 5, 10, 10, WHITE)
    canvas.fill_rect(px - 3, py - 3, 6, 6, PLAYER)
    canvas.rect_outline(0, 0, W, H, RED)

    -- string.format makes a new string every frame: this is the garbage the collector must clean up
    canvas.text(4, 4, string.format("FPS %.0f", fps), 1, YELLOW, BLACK, "8")
end
