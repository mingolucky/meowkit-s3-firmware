# Lyrebird attribution and source

App 11 incorporates the Lyrebird bird-song synthesizer, chorus scheduler,
bird corpus, calibration tables, and galaxy layout by **Shahab Nedaei** / **variable.gallery**.

- Embedded upstream: https://github.com/sha5b/M5Stack-Lyrebird
- Pinned revision: `9e213a6a8a26f7b67444b732f2d28b52a0f24a46`
- Parent project: https://lyrebird.variable.gallery/
- Author: https://shahabnedaei.variable.gallery/
- License: **Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International**
  (CC BY-NC-SA 4.0), https://creativecommons.org/licenses/by-nc-sa/4.0/
- License legal text: https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode

Upstream's README applies this license to its code, data, generated headers,
and brand assets. This port uses an original MK bird menu icon rather than its
brand mark. The retained Lyrebird material and adaptations remain under that
license: attribution, noncommercial use, and share-alike apply when distributed.
No endorsement by the original author is implied.

The corpus has 2,423 species, 12,724 syllables, and 2,442 songs. Source recordings
were described as numeric parameters by the parent project; no recorded audio
is included. See `upstream_source.json` for original source SHA-256 and Git blob
hashes.

## MK adaptations

- M5Unified audio/input/display ownership is replaced by MK BSP adapters and the
  Mooncake app lifecycle. No upstream bootloader, power-off, or board setup is used.
- `engine/bird_data.cpp` and `galaxy_data.cpp` hold single shared flash copies of
  the generated arrays. Headers export types and declarations.
- Chorus and synth initialization reset all state on reopening the app.
- The scheduler has a minimal platform seam for deterministic host verification.
- The envelope is re-anchored at 32-sample boundaries and AM at 256 samples to
  bound float accumulation over long notes. The control-rate pitch contour
  approximation remains upstream's 32-sample ramp; this is not a claim of exact
  waveform parity with the browser implementation.

The upstream Python checker reports a worst envelope difference of 0.313. A
host comparison using the actual C++ float envelope and original closed-form
float math identifies the large discrepancy as a single-sample branch threshold
when a held note's attack extends beyond its hold knee; Python double thresholds
and the float implementation select different sides. This port's full corpus
C++ envelope check has maximum absolute difference below 0.000002 against that
float closed form. This does not establish full browser parity.
