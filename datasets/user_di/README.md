# User Reference DI Recordings (`datasets/user_di/`)

Place your own dry electric guitar Direct Input (DI) `.wav` recordings in this folder so `research/download_datasets.py` and the Phase 1 benchmark scripts automatically include them in `manifest.json` under the `CC0-User` license tag.

> Note: `.wav` files in this folder are ignored by `.gitignore` so personal recordings are never uploaded to Git by accident.

## Recommended Recording Protocol (60 seconds)

- **Format:** Uncompressed PCM `.wav`, **48 kHz**, **24-bit** or **32-bit float**, **mono**.
- **Signal chain:** Guitar directly into an audio interface Hi-Z / Instrument input (no amp sim, no pedals, no EQ, no compression).
- **Gain staging:** Leave clean headroom — peak levels around `-12 dBFS` to `-6 dBFS` with zero clipping (`0` clipped samples).
- **Guitar controls:** Volume at 10, Tone at 10, note pickup switch position in the filename (e.g., `my_guitar_bridge_humbucker_di.wav` or `my_guitar_neck_singlecoil_di.wav`).

### Suggested Playing Segments
1. **Open strings (10 s):** Pluck each open string (low E to high E) individually at medium pick attack and let ring cleanly.
2. **12th-fret single notes (15 s):** Play single notes around frets 10–15 across the plain and wound strings (including slight vibrato and bends).
3. **Chords & dynamics (15 s):** Strum full open and barre chords from soft to medium-hard attack.
4. **Musical riff / groove (20 s):** Play your typical clean/crunch rhythm and lead phrase (funk, blues, rock, or palm-muted riff) for realistic A/B auditioning through your amp simulator.
