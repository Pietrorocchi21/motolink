'use strict';

const Fastify = require('fastify');

function createServer(options) {
  const server = Fastify(options);
  server.get('/health', async () => ({ status: 'ok' }));
  return server;
}

if (require.main === module) {
  const server = createServer({ logger: true });
  const host = process.env.HOST ?? '127.0.0.1';
  const port = Number(process.env.PORT ?? 3000);

  server.listen({ host, port }).catch(error => {
    server.log.error(error);
    process.exitCode = 1;
  });
}

module.exports = { createServer };
