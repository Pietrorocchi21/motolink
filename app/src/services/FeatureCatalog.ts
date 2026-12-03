const categories = ['navigation', 'telemetry', 'groups', 'safety', 'media', 'interface'] as const;
type Category = (typeof categories)[number];

export type CatalogFeature = Readonly<{
  id: string;
  name: string;
  category: Category;
  availability: 'planned';
}>;

export class InvalidCatalogError extends Error {}

function isCategory(value: unknown): value is Category {
  return categories.some(category => category === value);
}

export function parseCatalog(payload: unknown): CatalogFeature[] {
  if (!Array.isArray(payload)) throw new InvalidCatalogError();
  const ids = new Set<string>();
  return payload.map((item: unknown) => {
    if (typeof item !== 'object' || item === null) throw new InvalidCatalogError();
    const {id, name, category, availability} = item as Record<string, unknown>;
    if (
      typeof id !== 'string' || !/^[a-z0-9]+(?:-[a-z0-9]+)*$/.test(id) ||
      ids.has(id) || typeof name !== 'string' || !name.trim() ||
      !isCategory(category) || availability !== 'planned'
    ) {
      throw new InvalidCatalogError();
    }
    ids.add(id);
    return {id, name, category, availability};
  });
}

export async function fetchFeatureCatalog(baseUrl: string, signal?: AbortSignal): Promise<CatalogFeature[]> {
  const response = await fetch(baseUrl.replace(/\/+$/, '') + '/features/catalog', {
    method: 'GET',
    headers: {Accept: 'application/json'},
    signal,
  });
  if (!response.ok) throw new Error(`HTTP ${response.status}`);
  let payload: unknown;
  try {
    payload = await response.json();
  } catch (error) {
    if (error instanceof SyntaxError) throw new InvalidCatalogError();
    throw error;
  }
  return parseCatalog(payload);
}
