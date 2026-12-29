-- Light pink theme, same keys as default-blue.lua. Background #FBEAF1, the rest from the
-- Blush Pop / Lilac / Lilac Ash / Charcoal palette. Text is dark here because the background is light.
-- Check the colours on the real panel: RGB565 and the panel's gamma shift them.
return {
  name          = "Pink",

  -- surfaces
  background    = rgb565(0xFB, 0xEA, 0xF1),   -- #FBEAF1
  card          = rgb565(0xD1, 0x99, 0xB6),   -- Lilac #D199B6, app card with no splash image
  bar           = rgb565(0xFF, 0xFF, 0xFF),   -- White: the menu bar
  shadow        = rgb565(0xA6, 0x8B, 0xA5),   -- the menu bar's shadow at its darkest: it fades to the background

  -- highlights
  accent        = rgb565(0x5C, 0x5D, 0x67),   -- Charcoal #5C5D67, the round middle button
  focus_ring    = rgb565(0x5C, 0x5D, 0x67),   -- Charcoal: the ring has to stand out from the cards
  accent_ink    = rgb565(0xFB, 0xEA, 0xF1),   -- icon on the accent colour

  -- text and icons
  text          = rgb565(0x5C, 0x5D, 0x67),   -- Charcoal
  text_shadow   = rgb565(0xFB, 0xEA, 0xF1),   -- light 1 px halo, keeps titles readable on art
  text_on_art   = rgb565(0xFB, 0xEA, 0xF1),   -- titles on a splash image: light, because art is usually dark
  text_on_art_shadow = rgb565(0x5C, 0x5D, 0x67),   -- and their shadow
  dim           = rgb565(0x5C, 0x5D, 0x67),   -- icons on the bar
  toast         = rgb565(0x5C, 0x5D, 0x67),
  toast_text    = rgb565(0xFB, 0xEA, 0xF1),
  status_error  = rgb565(0xBE, 0x3C, 0x50),
}
