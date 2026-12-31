// Generates site/dist from the plugins' exported data and the repository's Markdown.
import { cp, mkdir, readFile, readdir, rm, writeFile } from 'node:fs/promises';
import { marked } from 'marked';

const here = new URL('./', import.meta.url);
const repo = new URL('../', here);
const dist = new URL('dist/', here);

// [background, accent]: match the plugin's own theme.
const colors = {
  comal: ['#1b1817', '#ff9a5c'],
  trompo: ['#3d1217', '#ffc93c'],
  milpa: ['#12291f', '#ffd65a'],
};
const kinds = ['Effect', 'Instrument', 'Generator'];

const escape = (s) =>
  String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);

const names = (await readdir(new URL('data/', here))).filter((f) => f.endsWith('.json'));
const plugins = await Promise.all(
  names.map(async (file) => {
    const plugin = JSON.parse(await readFile(new URL(`data/${file}`, here), 'utf8'));
    const readme = await readFile(new URL(`plugins/${plugin.slug}/README.md`, repo), 'utf8');
    return { ...plugin, intro: marked.parse(readme) };
  }),
);
plugins.sort((a, b) => kinds.indexOf(a.kind) - kinds.indexOf(b.kind) || a.name.localeCompare(b.name));

const changelog = marked.parse((await readFile(new URL('CHANGELOG.md', repo), 'utf8')).replace(/^# .*\n/, ''));

const range = (p) => {
  if (p.choices) return p.choices.map(escape).join(', ');
  if (p.min === undefined) return 'On or off';
  return `${escape(p.min)} to ${escape(p.max)}`;
};

const section = (p) => {
  const [background, accent] = colors[p.slug] ?? ['#24202b', '#f2a7c8'];
  return `
<section class="plugin" id="${p.slug}" style="--bg:${background};--accent:${accent}">
  <div class="wrap">
    <h2>${escape(p.name)}</h2>
    <p class="summary">${escape(p.kind)}. ${escape(p.description)}.</p>
    <img src="${p.slug}.png" alt="The ${escape(p.name)} plugin window, showing its controls" loading="lazy">
    <div class="columns">
      <div class="intro">${p.intro}</div>
      <div>
        <h3>Presets</h3>
        <ul class="presets">${p.presets.map((name) => `<li>${escape(name)}</li>`).join('')}</ul>
      </div>
    </div>
    <details>
      <summary>All ${p.parameters.length} parameters</summary>
      <div class="scroll"><table>
        <thead><tr><th scope="col">Parameter</th><th scope="col">Range</th><th scope="col">Default</th></tr></thead>
        <tbody>${p.parameters
          .map((q) => `<tr><th scope="row">${escape(q.name)}</th><td>${range(q)}</td><td>${escape(q.default)}</td></tr>`)
          .join('')}</tbody>
      </table></div>
    </details>
  </div>
</section>`;
};

const html = (await readFile(new URL('template.html', here), 'utf8'))
  .replace('{{menu}}', () =>
    plugins
      .map((p) => `<li><a href="#${p.slug}"><strong>${escape(p.name)}</strong><span>${escape(p.description)}</span></a></li>`)
      .join(''),
  )
  .replace('{{plugins}}', () => plugins.map(section).join(''))
  .replace('{{changelog}}', () => changelog);

await rm(dist, { recursive: true, force: true });
await mkdir(dist, { recursive: true });
await writeFile(new URL('index.html', dist), html);
for (const p of plugins) await cp(new URL(`data/${p.slug}.png`, here), new URL(`${p.slug}.png`, dist));
console.log(`Built the site with ${plugins.length} plugins`);
