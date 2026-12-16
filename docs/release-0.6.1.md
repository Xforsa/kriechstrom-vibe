KRIECHSTROM for VIBE FM 0.6.1, on KRIECHSTROM 0.6 for the FM-1. The controls now follow the VIBE FM SDK's UI guide, and everything can be played without pads.

**Changed controls**
- A chooses the track, B its sound, on every page. On SEQ A is the step and B its value: the note, on drums off, hit, accent.
- SHIFT + A is the track's level, SHIFT + B its engine. DAMAGE and WALL are on MASTER (FX).
- No MENU key? HOME, then ENTER. SHIFT + HOME is the host's library.
- On PAD FX, ENTER held plays the chosen effect.

**New**
- Without pads: SHIFT + F1-F4 mute the tracks, ENTER on MIXER mutes the selected one (SHIFT: solo).
- Tap a section of SONG, a row of AUTOMATION or a slot of MOD to choose it.
- The knobs of the VIBE's iPad page turn to the values.

**Fixed**
- While a SONG plays, the stage's rings and the STEPS page show the section you hear.
- A knob of the stage keeps turning for as long as you hold it, and a fast drag loses nothing.
- Changing the engine with SHIFT held did not work with DATA; it is SHIFT + B now.

Files: `kriechstrom.wasm` (the Playground: Load your own .wasm, or drop it onto the device), `kriechstrom.zip`
(the VIBE FM plugin: drop it onto its window). The source is this tag; `git clone --recursive` brings KRIECHSTROM's core with it.
