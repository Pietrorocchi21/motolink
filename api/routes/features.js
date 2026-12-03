'use strict';

const { catalog, categories } = require('../catalog');

const catalogResponse = {
  type: 'array',
  items: {
    type: 'object',
    additionalProperties: false,
    required: ['id', 'name', 'category', 'availability'],
    properties: {
      id: { type: 'string', pattern: '^[a-z0-9]+(?:-[a-z0-9]+)*$' },
      name: { type: 'string', minLength: 1 },
      category: { type: 'string', enum: categories },
      availability: { type: 'string', const: 'planned' },
    },
  },
};

module.exports = async function featureRoutes(app) {
  app.get('/features/catalog', { schema: { response: { 200: catalogResponse } } }, async () => catalog);
};
