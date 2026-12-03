'use strict';

const fastify = require('fastify');
const featureRoutes = require('./routes/features');

function buildApp(options = {}) {
  const app = fastify(options);
  app.get('/health', async () => ({ status: 'ok' }));
  app.register(featureRoutes);
  return app;
}

function readListenOptions(env = process.env) {
  const port = env.PORT ?? '3000';
  if (!/^\d{1,5}$/.test(port) || Number(port) < 1 || Number(port) > 65535) {
    throw new Error('PORT must be an integer between 1 and 65535');
  }
  const host = (env.HOST ?? '127.0.0.1').trim();
  if (!host) throw new Error('HOST must not be empty');
  return { port: Number(port), host };
}

async function start() {
  const app = buildApp({ logger: true });
  try {
    await app.listen(readListenOptions());
  } catch (error) {
    app.log.error(error);
    process.exitCode = 1;
    await app.close();
  }
}

if (require.main === module) void start();

module.exports = { buildApp, readListenOptions };
