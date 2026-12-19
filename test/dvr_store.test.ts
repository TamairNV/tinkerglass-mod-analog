// dvr.c storage guards on the host: old-clip rotation and clip naming.
// Run: pnpm test (or tsx --test mods/analog/test/dvr_store.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = tmpDir("tg-dvr-store-");

before(() => {
  execFileSync("cc", [
    "-O1", "-Wall", "-Wextra", "-std=gnu11", "-I", join(DIR, "../../../device/sdk"), "-I", join(DIR, "../gen"),
    "-o", join(BIN, "dvr_store_test"), join(DIR, "dvr_store_test.c"),
  ], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("dvr storage: rotates only finished Analog clips and keeps numbering clean", () => {
  const r = spawnSync(join(BIN, "dvr_store_test"), { encoding: "utf8", timeout: 30_000 });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
