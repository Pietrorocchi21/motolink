import {fetchFeatureCatalog, InvalidCatalogError} from '../src/services/FeatureCatalog';

const item = {id: 'waveify', name: 'Waveify', category: 'media', availability: 'planned'};
const base = 'http://localhost:3000/';
const reply = payload => ({ok: true, json: async () => payload});

afterEach(() => jest.restoreAllMocks());

test('uses the read-only route and returns validated catalog data', async () => {
  const request = jest.spyOn(global, 'fetch').mockResolvedValue(reply([item]));
  await expect(fetchFeatureCatalog(base)).resolves.toEqual([item]);
  expect(request).toHaveBeenCalledWith('http://localhost:3000/features/catalog',
    expect.objectContaining({method: 'GET'}));
});

test.each([
  ['object instead of array', {}],
  ['null row', [null]],
  ['duplicate IDs', [item, item]],
  ['empty name', [{...item, name: ' '}]],
  ['unknown category', [{...item, category: 'other'}]],
  ['unexpected availability', [{...item, availability: 'active'}]],
  ['invalid ID', [{...item, id: 'Wave ify'}]],
])('rejects %s', async (_description, payload) => {
  jest.spyOn(global, 'fetch').mockResolvedValue(reply(payload));
  await expect(fetchFeatureCatalog(base)).rejects.toThrow(InvalidCatalogError);
});

test('rejects malformed JSON', async () => {
  jest.spyOn(global, 'fetch').mockResolvedValue({ok: true, json: async () => JSON.parse('{')});
  await expect(fetchFeatureCatalog(base)).rejects.toThrow(InvalidCatalogError);
});

test('rejects unsuccessful HTTP responses before parsing', async () => {
  jest.spyOn(global, 'fetch').mockResolvedValue({ok: false, status: 503});
  await expect(fetchFeatureCatalog(base)).rejects.toThrow('HTTP 503');
});
