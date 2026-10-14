# UI asset provenance

`boot-logo.png` is the emblem supplied by the Project Lunar owner. It is retained
unchanged as project branding.

`fonts/` contains Liberation Sans Regular and Bold with the complete supplied
SIL Open Font License. `lunar-ui-text/` contains the whole-line text masks
produced by `../generate-assets.py`; the generated C data carries the same
provenance comment. Firmware consumes the committed lossless RLE data and does
not load fonts at runtime.
