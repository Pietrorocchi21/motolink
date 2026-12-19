const assert = require("node:assert/strict");
const fs = require("node:fs");
const { decodeBenchImu } = require(process.argv[2]);
const frames = fs.readFileSync(process.argv[3], "utf8").trim().split("\n");
assert.equal(frames.length, 4);
for (const [i, uptimeMs] of [0xfffffff0, 0xfffffffa, 4, 14].entries()) {
  const bytes = Buffer.from(frames[i], "hex");
  // Exercise an offset view: mobile transport may supply a slice.
  const backing = Uint8Array.from([0xaa, ...bytes, 0xbb]);
  assert.deepEqual(decodeBenchImu(backing.subarray(1, 19)), {
    uptimeMs, accelerationMg: [-1000, 1000, -4000],
    gyroMilliDps: [977, -977, 32715], temperatureCentiC: 2200,
  });
  assert.equal(decodeBenchImu(backing), null);
  for (let n = 0; n < bytes.length; n++) assert.equal(decodeBenchImu(bytes.subarray(0, n)), null);
  const bad = Buffer.from(bytes);
  bad.writeInt16LE(4001, 4);
  assert.equal(decodeBenchImu(bad), null);
  bad.writeInt16LE(-1000, 4);
  bad.writeInt16LE(-4101, 16);
  assert.equal(decodeBenchImu(bad), null);
}
console.log("PASS: TypeScript reference decoded original C++ IMU wire bytes; no Bluetooth or app runtime");
