# Lyrebird (MK app11)

Offline synthesized birdsong, adapted from
[sha5b/M5Stack-Lyrebird](https://github.com/sha5b/M5Stack-Lyrebird).
The complete 2,423-species corpus is compiled into Flash; no network, SD card,
recorded samples, or microphone input is needed.

| MK control | Action |
| --- | --- |
| Joystick left / right | Previous / next bird; wraps through ALL BIRDS and all species |
| Hold left / right | Repeat; advances 10 species at a time after 2.5 seconds |
| Joystick up / down | Volume + / - 5%; hold to repeat |
| A, short release | Chorus / solo for a selected species; ALL BIRDS stays a chorus |
| Hold A, 0.7 seconds | Return to ALL BIRDS |
| B, short release | Pause / resume |
| Hold B, 1 second | Exit to the MK apps menu |

Boots into ALL BIRDS, a rotating sample of 12 species with two individuals each.
Single-species chorus uses four individuals; solo plays one bird's songs in
sequence. The graphic shows the currently sounding birds as growing coloured
threads, following pitch and envelope with a moving camera. Quiet gaps are part
of the chorus. Pause preserves the picture and mutes the amplifier.

The 320 x 240 interface uses a dark player layout with a large sans-serif species
name, quiet secondary information, blue playback control, and rounded physical-key
hints. A compact volume overlay appears while adjusting volume, with a smoothly
moving indicator. Names scroll when needed and use antialiased UTF-8 glyphs,
including all accented letters present in the corpus.

The song occupies a 304 x 146 region. Its picture and all controls are composed in
one PSRAM frame before being pushed to the LCD. Pause reuses the saved song image
without advancing its geometry. The original MK bird icon retains the existing
70 x 70 menu format.

Audio uses the existing ES8311 / NS4150B BSP at 22,050 Hz, with signed 16-bit PCM.
The app suspends system sounds, owns I2S0 on a separate task, and restores system
audio on close. Commands and coherent snapshots pass between the display and
audio tasks; the display never reads live oscillator state. Audio volume stays
within `SPK_VOLUME_MAX`. No upstream board power-off or automatic shutdown is used.

The pinned Arduino S3 linker script has an 8 MB DROM limit, which includes its
instruction-region padding. `build_scripts/flash_rodata.py` generates a local
16 MB DROM layout for MK's complete app corpus, within the S3 address window;
it leaves the installed SDK and flash partition table unchanged.

See [THIRD_PARTY.md](THIRD_PARTY.md) for attribution, licensing, pinned upstream
revision, and synthesis approximation limits.
