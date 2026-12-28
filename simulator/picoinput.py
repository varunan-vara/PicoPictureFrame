"""MOCK: Python mirror of the input library, registered into Lupa as the Lua `input` table.

Plan: doc/plans/input-library.md (tasks T2 and T7). Same names and behaviour as
PicoFirmware/include/input/input.h; tests/input_vectors/*.csv must pass through it too.
The logic methods are not written yet. Only the shape is here.
"""

# Same numbers as button_t in input.h. MENU is left out on purpose: it belongs to the engine.
BTN = {"A": 0, "B": 1, "JOY_SW": 3, "UP": 4, "DOWN": 5, "LEFT": 6, "RIGHT": 7}


class PicoInput:
    def __init__(self, raw_source):
        """raw_source() -> (buttons_bits, adc_x, adc_y, ms), the same as input_raw_t.
        The simulator passes a function that reads the pygame keyboard."""
        self.raw_source = raw_source

    def update(self):
        """Once per frame: read raw_source() and step the logic (input_step)."""
        raise NotImplementedError

    def pressed(self, b): raise NotImplementedError
    def down(self, b): raise NotImplementedError
    def released(self, b): raise NotImplementedError
    def held(self, b): raise NotImplementedError
    def hold_started(self, b): raise NotImplementedError
    def joy_x(self): raise NotImplementedError
    def joy_y(self): raise NotImplementedError

    def register(self, lua):
        """Adds `input` and `BTN` to a lupa.LuaRuntime, like luaopen_input() on the Pico."""
        lua.globals().BTN = lua.table_from(BTN)
        lua.globals().input = lua.table_from({
            name: getattr(self, name)
            for name in ("pressed", "down", "released", "held", "hold_started", "joy_x", "joy_y")
        })
