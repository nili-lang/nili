// node web/same.mjs: the compiler has to make the same .wasm in a browser as it does on this machine
import { readFileSync, readdirSync, mkdtempSync, rmSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { tmpdir } from "node:os";
import { run } from "./nili.mjs";

const compiler = await WebAssembly.compile(readFileSync("build/web/nili.wasm"));
const sources = new Map();
for (const dir of ["tests/run", "examples"])
    for (const name of readdirSync(dir, { recursive: true }))
        if (/\.(nili|txt|pem|bin)$/.test(name)) sources.set(`${dir}/${name}`, new Uint8Array(readFileSync(`${dir}/${name}`)));

const { HOME, XDG_CACHE_HOME, ...env } = process.env;
const tmp = mkdtempSync(`${tmpdir()}/nili-`);
let failed = 0;
let checked = 0;
for (const path of sources.keys()) {
    if (!path.endsWith(".nili")) continue;
    if (path.split("/").length > (path.startsWith("examples") ? 2 : 3)) continue;
    const files = new Map(sources);
    let said = "";
    const code = await run(compiler, {
        args: ["nili", "build", path, "-o", "out", "-O1"], files, write: (fd, bytes) => said += Buffer.from(bytes),
    });
    const native = spawnSync("build/web/nili-native", ["build", path, "-o", `${tmp}/out`, "-O1"], { env, encoding: "utf8" });
    const same = code == native.status && said == native.stdout + native.stderr &&
        (code != 0 || Buffer.from(files.get("out")).equals(readFileSync(`${tmp}/out`)));
    checked++;
    if (!same) {
        failed++;
        console.log(`FAIL ${path}: exit ${code} here, ${native.status} there\n${said.slice(0, 300)}`);
    }
}
rmSync(tmp, { recursive: true });
console.log(`${checked - failed} of ${checked} are the same`);
process.exitCode = failed ? 1 : 0;
