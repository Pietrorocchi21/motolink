// Consumer reference for raw notification bytes from the
// existing read-only IMU bench characteristic. Not a transport, pairing path,
// stream-continuity check, or a parser for the historical framed protocol.
export interface BenchImu {
  uptimeMs: number;
  accelerationMg: readonly [number, number, number];
  gyroMilliDps: readonly [number, number, number];
  temperatureCentiC: number;
}

export function decodeBenchImu(bytes: Uint8Array): BenchImu | null {
  if (bytes.byteLength !== 18) return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const i16 = (offset: number) => view.getInt16(offset, true);
  const accelerationMg = [i16(4), i16(6), i16(8)] as const;
  const temperatureCentiC = i16(16);
  if (accelerationMg.some((mg) => mg < -4000 || mg > 4000) ||
      temperatureCentiC < -4100 || temperatureCentiC > 8700) return null;
  return {
    uptimeMs: view.getUint32(0, true),
    accelerationMg,
    gyroMilliDps: [i16(10), i16(12), i16(14)],
    temperatureCentiC,
  };
}
