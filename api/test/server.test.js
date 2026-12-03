'use strict';

const assert = require('node:assert/strict');
const { test } = require('node:test');
const { buildApp, readListenOptions } = require('../server');

function testApp(t) {
  const app = buildApp();
  t.after(() => app.close());
  return app;
}

test('health endpoint preserves the existing response', async (t) => {
  const response = await testApp(t).inject('/health');
  assert.equal(response.statusCode, 200);
  assert.deepEqual(response.json(), { status: 'ok' });
});

test('catalog returns every documented category and stable, unique IDs', async (t) => {
  const response = await testApp(t).inject('/features/catalog');
  assert.equal(response.statusCode, 200);
  assert.match(response.headers['content-type'], /^application\/json\b/);
  const items = response.json();
  assert.equal(items.length, 26);
  assert.equal(new Set(items.map(({ id }) => id)).size, 26);
  const counts = Object.create(null);
  for (const item of items) {
    assert.deepEqual(Object.keys(item).sort(), ['availability', 'category', 'id', 'name']);
    assert.match(item.id, /^[a-z0-9]+(?:-[a-z0-9]+)*$/);
    assert.ok(item.name.trim());
    assert.equal(item.availability, 'planned');
    counts[item.category] = (counts[item.category] ?? 0) + 1;
  }
  assert.deepEqual({ ...counts }, {
    navigation: 4, telemetry: 5, groups: 5, safety: 4, media: 4, interface: 4,
  });
  assert.deepEqual(items.find(({ id }) => id === 'waveify'), {
    id: 'waveify', name: 'Waveify', category: 'media', availability: 'planned',
  });
});

test('activation endpoints do not falsely acknowledge a state change', async (t) => {
  const app = testApp(t);
  for (const verb of ['activate', 'deactivate']) {
    const response = await app.inject({
      method: 'POST', url: '/features/' + verb, payload: { featureId: 'waveify' },
    });
    assert.equal(response.statusCode, 404);
  }
});

test('listen configuration defaults to loopback and accepts configured addresses', () => {
  assert.deepEqual(readListenOptions({}), { host: '127.0.0.1', port: 3000 });
  assert.deepEqual(readListenOptions({ HOST: ' ::1 ', PORT: '65535' }), { host: '::1', port: 65535 });
});

test('listen configuration rejects invalid ports and blank hosts', () => {
  for (const port of ['', '0', '65536', '3000ms', '1.5', '-2', ' 3000']) {
    assert.throws(() => readListenOptions({ PORT: port }), /PORT/);
  }
  assert.throws(() => readListenOptions({ HOST: '  ' }), /HOST/);
});
