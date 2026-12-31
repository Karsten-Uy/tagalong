# Code conventions

How the firmware code in `esp32/src` is written.

Nothing is decided here yet. Each open question below lists what the code does today and the
options. Once one is decided, write the rule here and change the code that does not follow it.

## Open questions

### 1. Create or initialize?

Should a component allocate its own memory (`create`), or fill in a struct that the caller
already has (`init`)?

**Today:**

| Way | Used by |
|---|---|
| `x_create(&config)` returns a pointer; the struct is hidden in the `.c` | `beat_clock`, `fx_delay`, `fx_tremolo`, `midi_clock`, `novelty`, `tempogram`, `tracker` |
| `x_init(&x, ...)` fills in a struct that is visible in a header | `controls_tempo`, and the private parts of `novelty`, `tempogram` and `tracker`, such as `tracker_nco` |
| No function: the struct starts as all zeros | The other structs in `controls` |
| `x_init(&config)` with no struct, because there is only one | `driver_audio`, `driver_control`, `driver_midi` |

**The trade-off:**

| | Create | Initialize |
|---|---|---|
| Insides are hidden from other code | Yes | No |
| Size can depend on the settings | Yes | Only if the caller passes in the buffer |
| Works without allocating memory | No | Yes |
| Memory use is known when compiling | No | Yes |

**Options:**
- Keep both: `create` for components with settings to check, large buffers or hidden insides, and
  `init` for small structs of a fixed size.
- Use `init` everywhere, so that nothing is allocated.

### 2. How to name private and public functions?

Can you tell from its name whether a function is public?

**Today:** three kinds of function, and the name does not tell them apart.

| Kind | Where | Example |
|---|---|---|
| Public | `include/x.h` | `tracker_tick` |
| Private to the component | `x_priv.h` | `tracker_nco_tick` |
| Private to one file | `static` in the `.c` | `tracker_unlock` |

Most `static` functions start with the component's name, but a few do not: `send_now`
(`driver_midi`), `reorder` (`novelty_fft`), `updates_for` and `follow_level`
(`tracker_enable_fsm`).

**Options:**
- Prefix everything, as most of the code does now.
- Prefix only what other files can call, and give `static` functions short names.
- Mark the private ones, for example with `_priv` or a leading underscore.

### 3. Where do parameters go?

Where should a constant that sets how something behaves be defined?

**Today:** in four places.

| Place | What is there | Example |
|---|---|---|
| `main/app_config.h` | Pins, rates, tasks, and values that several components share | `STFT_HOP_SAMPLES` |
| `x_priv.h` | Tuned values of one component | `KNOB_MIX_MAX` |
| `include/x.h` | Values that other code needs, such as array sizes | `CONTROLS_TAP_MAX` |
| At the top of the `.c` | Values that only one file uses | `BUTTON_READS` in `driver_control.c` |

**To decide:**
- Does a value that only one file uses go in the `.c`, or in `x_priv.h` with the others?
- When does a value belong in `app_config.h` and get passed in through a config struct, instead of
  being a constant inside the component?
- When two components are involved, which one owns the limit? For example, how far the Mix knob
  reaches is in `controls`, and what the delay can handle is in `fx`.

# more
- How static variable should be defined, at top of file
- should footswitch params be renamed FOOTSWITCH so that is not confused with a switch thats not a button
- for naming variables, should they follow the type when they are clearly meant to represent something with a suffix. click_switch as hold in task_controls is confusing me
- should controls_tempo_check_hold return a bool instea dof storing the result as state in tempo
- should comments  go at the end of lines or on top or bottom of lines, for control statements this is especially confusing
- should simple 1 line if statements have brackets
- how should structs be documented, with docstrings as well?
- when to use uint32_t vs int, specifically the *32* variants
- should seperate compound boolean conditions have a brackets aorund it
- shuld everything be allocaed at init or crete and all other functions do NOT allocate
- should the fx be split into seperate folders to follow the convention of 1 create/initializer per folder

## Need to todos
- need to do a pass to see if any structs can be merged to simplify stuff, especially for controls
- we need to do a pass for any test only components, like in audio_in_driver and the audio_in dirver should be merged in with audio_driver or audio_driver be renamed audio_out_driver
- I should apply the C/C++ extension linting to ALL files
- need to do a magic number check
