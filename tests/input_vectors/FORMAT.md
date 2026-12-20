# Input test vectors

Each CSV file is one sample stream, written by hand from the rules in
[input-library.md](../../doc/plans/input-library.md), section 3. One row is one update:

    ms,raw_buttons,adc_x,adc_y,pressed,down,released,held,hold_started,joy_x,joy_y

- `raw_buttons` uses the hardware bits: A 0x01, B 0x02, Menu 0x04, stick switch 0x08, power switch 0x10.
- The five expected masks use `1 << button_t`: A 0x01, B 0x02, Menu 0x04, stick switch 0x08,
  up 0x10, down 0x20, left 0x40, right 0x80.
- `joy_x` and `joy_y` are compared with a tolerance of 0.002.
- Lines starting with `#` are comments. Each file starts from a clean state with the stick
  centre at 2048, 2048. A `# centre X Y` line resets the state with another centre.

Example: A goes down at 100 ms with the stick at rest.

    100,0x01,2048,2048,0x01,0x01,0x00,0x00,0x00,0,0
