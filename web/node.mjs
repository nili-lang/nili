// node web/node.mjs program.wasm [arguments]: runs it here with the files it names, for the tests
import { readFileSync, writeSync, existsSync, statSync } from "node:fs";
import { run } from "./nili.mjs";

const [, , program, ...args] = process.argv;
const files = new Map();
for (const arg of args) {
    const parts = arg.split("/").filter(Boolean);
    if (arg.startsWith("/")) for (let i = 1; i < parts.length; i++) files.set(parts.slice(0, i).join("/"), null);
    if (existsSync(arg) && statSync(arg).isDirectory()) files.set(parts.join("/"), null);
}
for (const arg of args) if (existsSync(arg) && statSync(arg).isFile()) files.set(arg.replace(/^\//, ""), new Uint8Array(readFileSync(arg)));
let stdin = new Uint8Array();
try { stdin = new Uint8Array(readFileSync(0)); } catch { }
const module = await WebAssembly.compile(readFileSync(program));
process.exitCode = await run(module, { args: [program, ...args], files, stdin, write: (fd, bytes) => writeSync(fd, bytes) });
