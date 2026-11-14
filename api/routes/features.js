module.exports = async (fastify) => {
  fastify.get('/features/catalog', async () => []);
  fastify.post('/features/activate', async () => ({ok:true}));
  fastify.post('/features/deactivate', async () => ({ok:true}));
}
