# The website

The site documents itself: nothing about parameters or presets is written by hand.

| On the page | Comes from |
|---|---|
| Parameters, ranges, defaults, presets | The compiled plugin (`site/data/<slug>.json`) |
| Screenshots | The plugin's real editor (`site/data/<slug>.png`) |
| Introductions | `plugins/<slug>/README.md` |
| What's new, download | The latest GitHub release, read by the visitor's browser |

## Update it

```bash
scripts/export-docs.sh        # build the plugins and refresh site/data
npm --prefix site install     # first time only
npm --prefix site run build   # write site/dist
```

Commit the changes in `site/data`. Vercel cannot compile Mac plugins, so it builds the page from those files. CI fails if the JSON no longer matches the plugins.

A new plugin appears as soon as its JSON is exported. Its colors are set in `site/build.mjs`; without them it uses a default pair.

## Publish it

The site lives at <https://taqueria-bedoy.vercel.app>. The repository is connected to the Vercel project `taqueria-bedoy`, so every push to `main` publishes it, using the settings in `vercel.json`.
