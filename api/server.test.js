'use strict';

const assert = require('node:assert/strict');
const test = require('node:test');
const { createServer } = require('./server');

test('serves health via HTTP', async t => {
  const server = createServer();
  t.after(() => server.close());
  const address = await server.listen({ host: '127.0.0.1', port: 0 });
  const response = await fetch(`${address}/health`);
  assert.equal(response.status, 200);
  assert.deepEqual(await response.json(), { status: 'ok' });
});

test('feature placeholders are not registered', async t => {
  const server = createServer();
  t.after(() => server.close());
  const responses = await Promise.all([
    server.inject({ method: 'GET', url: '/features/catalog' }),
    server.inject({ method: 'POST', url: '/features/activate' }),
    server.inject({ method: 'POST', url: '/features/deactivate' }),
  ]);
  assert.deepEqual(responses.map(response => response.statusCode), [404, 404, 404]);
});
