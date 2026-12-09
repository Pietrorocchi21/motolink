import {SaxesParser} from 'saxes';

export const GPX_INPUT_LIMIT = 500_000;
const namespaces = new Set([
  '',
  'http://www.topografix.com/GPX/1/0',
  'http://www.topografix.com/GPX/1/1',
]);

type Point = {lat: number; lon: number};
export type GpxSummary = {points: number; segments: number; distanceKm: number};

function distanceKm(from: Point, to: Point) {
  const radians = Math.PI / 180;
  const latitude = (to.lat - from.lat) * radians;
  const longitude = (to.lon - from.lon) * radians;
  const arc =
    Math.sin(latitude / 2) ** 2 +
    Math.cos(from.lat * radians) *
      Math.cos(to.lat * radians) *
      Math.sin(longitude / 2) ** 2;
  return 6371 * 2 * Math.asin(Math.sqrt(Math.min(1, arc)));
}

function coordinate(raw: string | undefined, limit: number) {
  const value = raw?.trim();
  if (!value || !/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)$/.test(value)) {
    throw new Error('La traccia contiene coordinate non valide.');
  }
  const number = Number(value);
  if (!Number.isFinite(number) || Math.abs(number) > limit) {
    throw new Error('La traccia contiene coordinate non valide.');
  }
  return number;
}

export function summarizeGpx(input: string): GpxSummary {
  if (input.length > GPX_INPUT_LIMIT) {
    throw new Error('Il contenuto GPX supera il limite consentito.');
  }
  const summary = {points: 0, segments: 0, distanceKm: 0};
  const parser = new SaxesParser({xmlns: true});
  const path: string[] = [];
  let namespace: string;
  let previous: Point | undefined;

  parser.on('error', () => {
    throw new Error('Il contenuto GPX non è un documento XML valido.');
  });
  parser.on('doctype', () => {
    throw new Error('Le dichiarazioni DOCTYPE non sono supportate.');
  });
  parser.on('opentag', tag => {
    if (path.length === 0) {
      if (tag.local !== 'gpx' || !namespaces.has(tag.uri)) {
        throw new Error('Il documento deve avere una radice GPX valida.');
      }
      namespace = tag.uri;
    }
    path.push(tag.uri === namespace ? tag.local : '');
    if (path.length > 4) {
      return;
    }
    const location = path.join('/');
    if (location === 'gpx/trk/trkseg' || location === 'gpx/rte') {
      previous = undefined;
    }
    if (location !== 'gpx/trk/trkseg/trkpt' && location !== 'gpx/rte/rtept') {
      return;
    }
    const point = {
      lat: coordinate(tag.attributes.lat?.value, 90),
      lon: coordinate(tag.attributes.lon?.value, 180),
    };
    if (previous) {
      summary.distanceKm += distanceKm(previous, point);
    } else {
      summary.segments += 1;
    }
    summary.points += 1;
    previous = point;
  });
  parser.on('closetag', () => path.pop());
  parser.write(input).close();
  if (summary.points === 0) {
    throw new Error('Il documento GPX non contiene tracce o rotte con punti.');
  }
  return summary;
}
