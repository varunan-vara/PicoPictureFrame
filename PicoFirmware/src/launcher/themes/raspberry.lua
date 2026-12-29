-- Light theme with Raspberry highlights, same keys as default-blue.lua.
-- Palette: White #FEFFFE, Ink Black #04080F, Raspberry #D62246, Glaucous #507DBC, Cloudy Sky #3993DD.
-- Check the colours on the real panel: RGB565 and the panel's gamma shift them.
return {
  name          = "Raspberry",

  -- surfaces
  background    = rgb565(0xFE, 0xFF, 0xFE),   -- White
  card          = rgb565(0x50, 0x7D, 0xBC),   -- Glaucous: app card with no splash image
  bar           = rgb565(0xFE, 0xFF, 0xFE),   -- White: the menu bar
  shadow        = rgb565(0x04, 0x08, 0x0F),   -- Ink Black: the menu bar's shadow at its darkest, fades to the background

  -- highlights
  accent        = rgb565(0xD6, 0x22, 0x46),   -- Raspberry: the round middle button
  focus_ring    = rgb565(0xD6, 0x22, 0x46),   -- the ring that follows the joystick
  accent_ink    = rgb565(0xFE, 0xFF, 0xFE),   -- icon drawn on the accent colour

  -- text and icons
  text          = rgb565(0x04, 0x08, 0x0F),   -- Ink Black: titles
  text_shadow   = rgb565(0xFE, 0xFF, 0xFE),   -- 1 px light halo behind titles, keeps them readable on art
  text_on_art   = rgb565(0xFE, 0xFF, 0xFE),   -- titles on a splash image: light, because art is usually dark
  text_on_art_shadow = rgb565(0x04, 0x08, 0x0F),   -- and their shadow
  dim           = rgb565(0x04, 0x08, 0x0F),   -- icons on the bar
  toast         = rgb565(0x39, 0x93, 0xDD),   -- Cloudy Sky: message banner fill
  toast_text    = rgb565(0xFE, 0xFF, 0xFE),
  status_error  = rgb565(0xD6, 0x22, 0x46),   -- Raspberry: also reads as an error
}
