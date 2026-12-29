-- Placeholder app: fills the screen with one colour and its name. Replace with the real game.
local COLOUR = rgb565(80, 100, 200)

function init()
end

function update(dt)
end

function draw()
    canvas.fill_rect(0, 0, canvas.width, canvas.height, COLOUR)
    canvas.text(8, 8, "App 3", 2, rgb565(255, 255, 255))
end
