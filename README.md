This is the beginning of my REPO/Documentation, I will add more stuff later
-

09/28/2026
-
- Updated the layout because the inductor I chose was obsolete and was discontinued, also updated all PDFs and photos as well as adding a BOM in the Parts directory 

09/02/2026
-
- Finished working out some quirks in the schematic and am looking into if the PCB is done, which it should be, and hopefully work first try

## License

MIT, see [LICENSE](LICENSE). That covers the PCB files, BOM, models and the ProtoDeck-Suite firmware, with these exceptions:

- `ProtoDeck-Suite/ProtoLink-Node/ProtoESP-Integration/` is built into NCPlyn's [ProtoESP](https://github.com/NCPlyn/ProtogenHelmet-ESP32), so it's GPL-3.0 like ProtoESP (see the LICENSE in that folder).
- The `font_mono_*.c` files in `ProtoDeck-Suite/ProtoDeck-Controller/ProtoDeck/` are generated from JetBrains Mono, under the SIL Open Font License 1.1 (`FONT_LICENSE_OFL.txt` next to them).
- Libraries the firmware downloads at build time (LVGL, Adafruit NeoPixel and others in the `platformio.ini` files) keep their own licenses.
