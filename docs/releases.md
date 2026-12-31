# Releases

Releases are automatic. On every push to `main`, GitHub Actions builds the plugins for Apple silicon and Intel, runs the tests and `auval`, and checks the website data. If all of that passes and plugin code changed since the last release, it publishes a new one with a ZIP and notes.

| Change since the last release | Next version |
|---|---|
| Only documents, website, tests, scripts or CI | No release |
| Code in `plugins/`, `shared/`, `cmake/` or `CMakeLists.txt` | Patch: 0.1.0 → 0.1.1 |
| A new plugin | Minor: 0.1.1 → 0.2.0 |

To choose a different number, end a commit message with a trailer:

```
comal: redesign the delay

Release: minor
```

It accepts `major`, `minor` or `patch`. If several commits have one, the largest wins.

The notes list the commits that changed plugin code, grouped by the area at the start of each subject (`comal: add ...`). The version lives only in the Git tag.

To see what would be released:

```bash
scripts/release-plan.sh /tmp/notes.md && cat /tmp/notes.md
```

The plugins are signed ad hoc, not notarized. Notarizing them requires an Apple Developer account.
