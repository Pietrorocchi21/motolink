import {GPX_INPUT_LIMIT, summarizeGpx} from '../src/gpx/summarizeGpx';

test('somma solo le distanze interne a ogni segmento, inclusi i percorsi GPX', () => {
  const result = summarizeGpx(`
    <g:gpx xmlns:g="http://www.topografix.com/GPX/1/1" xmlns:extra="urn:other">
      <g:trk>
        <g:trkseg><g:trkpt lat="0" lon="0"/><g:trkpt lat="0" lon="1"/></g:trkseg>
        <g:trkseg><g:trkpt lat="10" lon="10"/><extra:trkpt lat="20" lon="20"/></g:trkseg>
        <g:trkseg/>
      </g:trk>
      <g:rte><g:rtept lat="45" lon="179"/><g:rtept lat="45" lon="-180"/></g:rte>
      <g:wpt lat="10" lon="10"/>
    </g:gpx>`);
  expect(result).toMatchObject({points: 5, segments: 3});
  expect(result.distanceKm).toBeCloseTo(189.82, 1);
});

test.each([
  ['<gpx>', /XML valido/],
  ['<gpx/><gpx/>', /XML valido/],
  ['<html/>', /radice GPX/],
  ['<gpx><wpt lat="0" lon="0"/></gpx>', /non contiene/],
  ['<gpx><rte><rtept lat="91" lon="1"/></rte></gpx>', /coordinate/],
  ['<gpx><rte><rtept lat="0x1" lon="1"/></rte></gpx>', /coordinate/],
  ['<gpx><rte><rtept lat="1"/></rte></gpx>', /coordinate/],
  ['<!DOCTYPE gpx [<!ENTITY x "a">]><gpx/>', /DOCTYPE/],
  [' '.repeat(GPX_INPUT_LIMIT + 1), /limite/],
])('rifiuta input non valido %#', (input, message) => {
  expect(() => summarizeGpx(input)).toThrow(message);
});
