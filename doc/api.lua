---@meta
-- MOCK: the input part of the Lua API stub (doc/plans/lua.md, section 5), for completion and
-- type checks in VS Code with lua-language-server. The other tables are not written yet.

---@enum BTN
BTN = { A = 0, B = 1, JOY_SW = 3, UP = 4, DOWN = 5, LEFT = 6, RIGHT = 7 }

input = {}

---True only on the update the button went down.
---@param b BTN
---@return boolean
function input.pressed(b) end

---True every update while the button is down.
---@param b BTN
---@return boolean
function input.down(b) end

---True only on the update the button went up.
---@param b BTN
---@return boolean
function input.released(b) end

---True every update once down for the hold time (500 ms), until release.
---@param b BTN
---@return boolean
function input.held(b) end

---True only on the update `held` became true.
---@param b BTN
---@return boolean
function input.hold_started(b) end

---Stick left/right, -1.0 .. 1.0 (right is +1.0), dead zone already removed.
---@return number
function input.joy_x() end

---Stick down/up, -1.0 .. 1.0 (up is +1.0), dead zone already removed.
---@return number
function input.joy_y() end
