const fastify = require('fastify')({logger:true});
fastify.get('/health', async () => ({status:'ok'}));
fastify.listen({port:3000});
