-- Default theme. Data only: the menu reads these names and never a literal colour, so a new
-- theme is a new file with the same keys. rgb565() is provided by the engine.
-- Missing keys fall back to this theme, so a half-written theme still draws.
-- Palette: Graphite #353535, White #FFFFFF, Alabaster Grey #D9D9D9, Tropical Teal #48A9A6,
-- Crayola Blue #3777FF. Check the colours on the real panel: RGB565 and the panel's gamma shift them.
return {
  name          = "Default blue",

  -- surfaces
  background    = rgb565(0xFF, 0xFF, 0xFF),   -- behind everything
  card          = rgb565(0xD9, 0xD9, 0xD9),   -- Alabaster Grey: app card with no splash image
  bar           = rgb565(0xFF, 0xFF, 0xFF),   -- White: the menu bar
  shadow        = rgb565(0x35, 0x35, 0x35),   -- the menu bar's shadow at its darkest: it fades to the background

  -- highlights
  accent        = rgb565(0x37, 0x77, 0xFF),   -- Crayola Blue: the round middle button
  focus_ring    = rgb565(0x37, 0x77, 0xFF),   -- the ring that follows the joystick
  accent_ink    = rgb565(0xFF, 0xFF, 0xFF),   -- icon drawn on the accent colour

  -- text and icons
  text          = rgb565(0x35, 0x35, 0x35),   -- titles on a plain card
  text_shadow   = rgb565(0xFF, 0xFF, 0xFF),   -- 1 px light halo behind titles, keeps them readable on art
  text_on_art   = rgb565(0xFF, 0xFF, 0xFF),   -- titles on a splash image: light, because art is usually dark
  text_on_art_shadow = rgb565(0x35, 0x35, 0x35),   -- and their shadow
  dim           = rgb565(0x35, 0x35, 0x35),   -- icons on the bar
  toast         = rgb565(0x37, 0x77, 0xFF),   -- message banner fill
  toast_text    = rgb565(0xFF, 0xFF, 0xFF),
  status_error  = rgb565(214, 69, 69),        -- not in the palette: an error has to look like one
}
