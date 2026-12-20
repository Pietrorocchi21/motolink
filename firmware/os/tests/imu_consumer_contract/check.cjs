const assert = require("node:assert/strict");
const fs = require("node:fs");
const { decodeBenchImu } = require(process.argv[2]);
const frames = fs.readFileSync(process.argv[3], "utf8").trim().split("\n");
assert.equal(frames.length, 4);
// Freeze one complete production payload independently of both readers.
assert.equal(frames[3], "0e00000018fce80360f0d1032ffccb7f9808");
for (const [i, uptimeMs] of [0xfffffff0, 0xfffffffa, 4, 14].entries()) {
  const bytes = Buffer.from(frames[i], "hex");
  // Exercise an offset view: mobile transport may supply a slice.
  const backing = Uint8Array.from([0xaa, ...bytes, 0xbb]);
  assert.deepEqual(decodeBenchImu(backing.subarray(1, 19)), {
    uptimeMs, accelerationMg: [i % 2 ? -1000 : 0, 1000, -4000],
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

// Compare both consumers at the fake GATT boundary, including resubscription.
const dir = process.argv[4];
const report = JSON.parse(fs.readFileSync(dir + "/report.json", "utf8"));
assert.equal(report.radio_receipt_verified, false);
assert.equal(report.capture_source_verified, false);
assert.equal(report.last_before_to_first_after_ms, 180);
for (const [peer, phase, expected] of [
  [7, report.before, [[300, 1000, 977], [520, 1000, 32715]]],
  [8, report.after, [[700, -500, 977], [800, 500, -977]]],
]) {
  const capture = fs.readFileSync(dir + "/" + peer + ".hex", "ascii").trim().split("\n");
  assert.equal(phase.packets, 2);
  assert.equal(capture.length, 2);
  for (const [i, [uptimeMs, ax, gx]] of expected.entries()) {
    assert.deepEqual(decodeBenchImu(Buffer.from(capture[i], "hex")), {
      uptimeMs, accelerationMg: [ax, 0, 0], gyroMilliDps: [gx, 0, 0], temperatureCentiC: 2400,
    });
    assert.deepEqual(i ? phase.last : phase.first, {
      uptime_ms: uptimeMs, ax, ay: 0, az: 0, gx, gy: 0, gz: 0, temperature_centi_c: 2400,
    });
  }
}
console.log("PASS: Python and TypeScript agree on four simulated GATT values across reconnect");
