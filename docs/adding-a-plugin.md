# Adding a plugin

1. **Create `plugins/<slug>/`** with four files. Use an existing plugin of the same type as a model.
   - `CMakeLists.txt`: calls `taqueria_add_plugin`. `CODE` is four characters with exactly one capital, unique in the series.
   - `<Name>Engine.h`: the sound or note logic in plain C++, without JUCE.
   - `Plugin.cpp`: parameters, presets, colors and the animated picture.
   - `README.md`: a short introduction with no title. The website shows it as is.
2. **Register it** with `add_subdirectory` in the root `CMakeLists.txt`.
3. **Test the engine** in `tests/EngineTests.cpp`. The `<Name>Check` program is created automatically: it runs every preset, saves and restores the state and opens the editor.
4. **Install and validate** with `scripts/install.sh`. Add the plugin to the `auval` list in that script.
5. **Update the documents**: run `scripts/export-docs.sh`, then edit the table in `README.md` and the commands in `docs/INSTALL.txt`.

## Rules that protect existing projects

After a release, never change a plugin's `CODE`, bundle ID or parameter IDs, and never reorder the options of a choice parameter. Saved Logic projects refer to them.

## Rules for the audio thread

Code called from `processBlock` must not allocate or free memory, lock, log or touch files. Allocate in `prepare`.
