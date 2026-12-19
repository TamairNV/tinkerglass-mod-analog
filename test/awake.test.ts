// N3 keep-awake logic (awake_n3.h) on the host against a fake idle manager and UI queue.
// Run: pnpm test (or tsx --test mods/analog/test/awake.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { hostC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = hostC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = tmpDir("tg-awake-");

before(() => {
  execFileSync("cc", [
    "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
    "-o", join(BIN, "awake_test"), join(DIR, "awake_test.c"),
  ], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("N3 keep-awake: hold, release, recovery and failure scenarios", () => {
  const r = spawnSync(join(BIN, "awake_test"), { encoding: "utf8", timeout: 30_000 });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
