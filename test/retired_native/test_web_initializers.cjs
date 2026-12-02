/* Exercise the shipped optional plugin bootstrap blocks without a browser host. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

for (const mount of ['files', 'settings']) {
  const source = fs.readFileSync(path.join(__dirname, '../../web/pages', mount + '.js'), 'utf8');
  const start = source.lastIndexOf('\nif (typeof loadPlugins === "function") {');
  assert.ok(start >= 0, mount + ': production optional-hook guard is required');
  const bootstrap = source.slice(start);
  // A clean 404 for the retired host script leaves no global initializer.
  assert.doesNotThrow(() => vm.runInNewContext(bootstrap, {}), mount + ': absent plugin host');
  const calls = [];
  vm.runInNewContext(bootstrap, {loadPlugins: value => calls.push(value)});
  assert.deepEqual(calls, [mount], mount + ': an available upstream host still initializes once');
}
console.log('PASS: Files and Settings optional plugin hooks absent/present');
