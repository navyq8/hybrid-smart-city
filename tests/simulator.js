'use strict';

const assert = require('node:assert/strict');
const child = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const vm = require('node:vm');

const root = path.resolve(__dirname, '..');
const html = fs.readFileSync(path.join(root,'index.html'), 'utf8');
const script = html.match(/<script id="model">([\s\S]*?)<\/script>/)[1];
const measure = vm.runInNewContext(script + '\nmeasure');

// Generate reference vectors from the same measurement header as the sketch.
const fixture = `
#include "CityFairMeterAuto/Measurement.h"
#include <cstdio>
int main() {
  for (int n = 0; n <= 1023; ++n) {
    meter::Window w(meter::wind1);
    for (int i = 0; i < 16; ++i) w.add(n, meter::wind1);
    meter::Reading r = w.result(5.15f, 10000, 10000, 250);
    std::printf("%d %.9g %.9g %.9g\\n", int(r.valid), r.volts, r.milliamps, r.milliwatts);
  }
}`;
const dir = fs.mkdtempSync(path.join(os.tmpdir(),'city-meter-'));
try {
  const binary = path.join(dir, 'vectors');
  child.execFileSync('c++', ['-std=c++11', '-x', 'c++', '-', '-o', binary], {cwd:root, input:fixture});
  const vectors = child.execFileSync(binary, {encoding:'utf8'}).trim().split('\n');
  assert.equal(vectors.length, 1024);
  vectors.forEach((row, n) => {
    const [valid, volts, milliamps, milliwatts] = row.split(' ').map(Number);
    const actual = measure(n, [false, false, 'Wind 1'], false, false);
    assert.equal(actual.valid, Boolean(valid));
    if (!valid) return;
    assert.equal(actual.volts, Math.fround(volts));
    assert.equal(actual.milliamps, Math.fround(milliamps));
    assert.equal(actual.milliwatts, Math.fround(milliwatts));
  });
} finally {
  fs.rmSync(dir, {recursive:true, force:true});
}
for (let mask = 0; mask < 8; ++mask) {
  const contacts = ['Solar 1','Solar 2','Wind 1'].map((name, i) => Boolean(mask & (1 << i)) && name);
  const expected = {1:'Solar 1', 2:'Solar 2', 4:'Wind 1'}[mask] || null;
  assert.equal(measure(300, contacts, false, false).source, expected);
  assert.equal(measure(300, contacts, true, false).source, null);
  assert.equal(measure(300, contacts, true, false).valid, true);
  assert.equal(measure(300, contacts, false, true).valid, false);
}
console.log('PASS | 1024 ADC codes vs firmware | 8 contact states | bounce and clipping');
