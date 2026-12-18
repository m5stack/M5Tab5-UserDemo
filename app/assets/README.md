# Artwork

Source images use tightly packed, little-endian pixels in row order from the
top left. Use `name.widthxheight.rgb565` for opaque images or
`name.widthxheight.argb8888` for premultiplied alpha.

CMake runs [embed_images.py](../../tools/embed_images.py) to check dimensions
and embed `images/common` plus either `images/tab5` or `images/tab5x`.
Keep the board-specific names in sync. Only Tab5X has `sw_s_on` and `sw_s_off`.

## Fonts

[Montserrat Medium](https://github.com/JulietaUla/Montserrat) is bundled with
its [SIL Open Font License](fonts/OFL.txt). Normal builds use the checked-in
bitmap headers. The clock and numeric readouts use tabular figures.

To regenerate the headers, fetch the pinned MooncakeUI dependency and run
`python3 tools/bake_fonts.py` from the repository root. The original build
used Python 3.12, Pillow 12.2.0 and FreeType 2.14.3 with RAQM support.
