# Taquería Bedoy

Audio plugins (AU, VST3, standalone) built with JUCE 9 and C++20. The main target is Logic Pro, which only loads AU.

## Commands

```bash
cmake -S . -B build -G Ninja                      # configure
cmake --build build                               # build everything
ctest --test-dir build --output-on-failure        # all tests
scripts/install.sh                                # build, test, install, validate with auval
scripts/export-docs.sh                            # refresh site/data from the plugins
npm --prefix site run build                       # build the website into site/dist
```

Only Apple's Command Line Tools are required, not Xcode.

## Conventions

- Commits, code, comments and documents are in English. Talk to the author in Spanish.
- Split commits by area and start the subject with it: `core:` (shared code, build, tests), `<plugin>:` such as `comal:`, `docs:`, `site:` or `ci:`. One area per commit. Release notes are built from these subjects, so write them for users.
- Plugin names come from Mexican food and its world. Each plugin gets its own colors and picture.
- Every plugin shows the signature "Made by 🌮 Bedoy" from `shared/plugin/Signature.h`. Do not remove or reword it.
- Engines (`*Engine.h`) are plain C++ without JUCE, so they can be tested alone. JUCE belongs in `Plugin.cpp` and `shared/plugin`.
- Move code to `shared/` when a second plugin needs it, not before.

## Releases

Automatic: a push to `main` that changes plugin code publishes a GitHub release. Do not create tags or edit versions by hand. Details in `docs/releases.md`.

## Hard rules

- No allocation, locks, logging or file access on the audio thread.
- Once released, never change plugin codes, bundle IDs, parameter IDs or the order of choice options: it breaks saved projects.
- After changing parameters, presets or the editor, run `scripts/export-docs.sh` and commit `site/data`.
- Claude cannot hear the result. Measure what can be measured, and ask the author to judge the sound.

To add a plugin, follow `docs/adding-a-plugin.md`.
