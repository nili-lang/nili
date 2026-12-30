// runs a .wasm that the compiler for the browser made, the compiler itself is one too. files live in a Map that the
// caller gives, a directory is null in it

class Exit {
    constructor(code) { this.code = code; }
}

// a panic on its way to the nili_try it ends
class Jump {
    constructor(at) { this.at = at; }
}

const errors = { 2: "No such file or directory", 17: "File exists", 20: "Not a directory", 21: "Is a directory", 38: "Function not implemented", 39: "Directory not empty" };
const decoder = new TextDecoder();
const encoder = new TextEncoder();

// the exit code. write gets 1 or 2 and bytes
export async function run(module, { args = [], env: given = {}, files = new Map(), stdin = new Uint8Array(), write }) {
    const env = { ...given };
    let instance;
    let error = 0;
    let read = 0;
    const open = new Map();
    let last = 2;
    const texts = new Map();
    const times = new Map();
    const started = Date.now();

    const memory = () => new Uint8Array(instance.exports.memory.buffer);
    const view = () => new DataView(instance.exports.memory.buffer);
    const room = size => Number(instance.exports.malloc(BigInt(size)));
    const text = at => {
        const all = memory();
        return decoder.decode(all.subarray(at, all.indexOf(0, at)));
    };
    const keep = (value, front = 0) => {
        const bytes = encoder.encode(value + "\0");
        const at = room(front + bytes.length);
        memory().set(bytes, at + front);
        return at;
    };
    const kept = value => {
        if (!texts.has(value)) texts.set(value, keep(value));
        return texts.get(value);
    };
    const name = at => text(at).split("/").filter(part => part && part != ".").join("/");
    // the directory for temporary files
    if (!files.has("tmp")) files.set("tmp", null);
    const fail = code => {
        error = code;
        return -1;
    };
    const inside = dir => [...files.keys()].filter(path => path.startsWith(dir && dir + "/") && path != dir);
    const is_dir = path => path == "" || files.get(path) === null || inside(path).length > 0;

    // a buffer that doubles, so many small writes stay cheap
    const put = (file, bytes) => {
        const end = file.at + bytes.length;
        if (end > file.bytes.length) {
            const larger = new Uint8Array(Math.max(end, file.bytes.length * 2));
            larger.set(file.bytes.subarray(0, file.length));
            file.bytes = larger;
        }
        file.bytes.set(bytes, file.at);
        file.at = end;
        file.length = Math.max(file.length, end);
    };

    // these return an int or a pointer
    const wide = {
        fopen(at, mode) {
            const path = name(at);
            const how = text(mode);
            if (is_dir(path)) return fail(21) + 1;
            if (how[0] == "r" && !files.has(path)) return fail(2) + 1;
            if (how.includes("x") && files.has(path)) return fail(17) + 1;
            if (!is_dir(path.split("/").slice(0, -1).join("/"))) return fail(2) + 1;
            const old = how[0] == "w" ? new Uint8Array() : files.get(path) ?? new Uint8Array();
            const file = { path, at: how[0] == "a" ? old.length : 0, bytes: old, length: old.length, writes: how[0] != "r" || how.includes("+") };
            if (file.writes) files.set(path, old);
            if (how.includes("+")) file.bytes = old.slice();
            open.set(++last, file);
            return last;
        },
        fwrite(at, size, count, file) {
            const bytes = memory().slice(at, at + size * count);
            if (file < 3) write(file, bytes);
            else put(open.get(file), bytes);
            return count;
        },
        fread(at, size, count, file) {
            const f = open.get(file);
            const bytes = f.bytes.subarray(f.at, Math.min(f.length, f.at + size * count));
            memory().set(bytes, at);
            f.at += bytes.length;
            return bytes.length;
        },
        write(file, at, size) {
            write(file, memory().slice(at, at + size));
            return size;
        },
        read(file, at, size) {
            const bytes = stdin.subarray(read, read + size);
            memory().set(bytes, at);
            read += bytes.length;
            return bytes.length;
        },
        strlen: at => memory().indexOf(0, at) - at,
        strerror: code => kept(errors[code] ?? "error " + code),
        getenv: at => env[text(at)] === undefined ? 0 : kept(env[text(at)]),
        strtol: at => parseInt(text(at)) || 0,
        clock: () => Math.floor(performance.now() * 1000),
        nili_web_now: () => Date.now(),
        nili_web_ticks: () => Math.floor(performance.now() * 1e6),
        nili_web_seek(file, at, how) {
            const f = open.get(file);
            const to = at + [0, f.at, f.length][how];
            if (to < 0) return -22;
            return f.at = to;
        },
        opendir(at) {
            const path = name(at);
            if (!is_dir(path)) return fail(files.has(path) ? 20 : 2) + 1;
            const names = new Set(inside(path).map(p => p.slice(path && path.length + 1).split("/")[0]));
            open.set(++last, { names: [...names] });
            return last;
        },
        readdir(dir) {
            const names = open.get(dir).names;
            return names.length ? keep(names.shift(), 19) : 0;
        },
    };
    const small = {
        atoi: at => parseInt(text(at)) || 0,
        abs: Math.abs,
        fflush: () => 0,
        ferror: () => 0,
        isatty: () => 0,
        fclose(file) {
            const f = open.get(file);
            if (f.writes) {
                files.set(f.path, f.bytes.slice(0, f.length));
                times.set(f.path, Date.now());
            }
            open.delete(file);
            return 0;
        },
        getchar: () => read < stdin.length ? stdin[read++] : -1,
        exit(code) { throw new Exit(code & 255); },
        nili_web_random(at, count) {
            // it gives 65536 bytes at most at once
            for (let i = 0; i < count; i += 65536) crypto.getRandomValues(memory().subarray(at + i, at + Math.min(count, i + 65536)));
        },
        nili_try_at(at, run, arg) {
            const { stack, table } = instance.exports;
            const before = stack.value;
            try {
                table.get(run)(BigInt(arg));
                return 0;
            } catch (e) {
                if (!(e instanceof Jump) || e.at != at) throw e;
                stack.value = before;
                return 1;
            }
        },
        nili_jump(at) { throw new Jump(at); },
        access: at => files.has(name(at)) || is_dir(name(at)) ? 0 : fail(2),
        mkdir(at) {
            const path = name(at);
            if (files.has(path) || is_dir(path)) return fail(17);
            files.set(path, null);
            return 0;
        },
        rmdir(at) {
            const path = name(at);
            if (!is_dir(path)) return fail(files.has(path) ? 20 : 2);
            if (inside(path).length) return fail(39);
            files.delete(path);
            return 0;
        },
        rename(from, to) {
            const [a, b] = [name(from), name(to)];
            if (!files.has(a) && !is_dir(a)) return fail(2);
            for (const path of [a, ...inside(a)]) {
                if (files.has(path)) files.set(b + path.slice(a.length), files.get(path));
                files.delete(path);
            }
            return 0;
        },
        remove(at) {
            if (files.get(name(at)) == null) return fail(2);
            files.delete(name(at));
            return 0;
        },
        closedir(dir) {
            open.delete(dir);
            return 0;
        },
        nili_web_error: () => error,
        nili_web_env(at, value) {
            if (value) env[text(at)] = text(value);
            else delete env[text(at)];
        },
        nili_web_facts(at, out) {
            const path = name(at);
            if (!files.has(path) && !is_dir(path)) return fail(2);
            // the order in the Map tells files apart
            const facts = [is_dir(path) ? 2 : 1, files.get(path)?.length ?? 0, times.get(path) ?? started, 0, 1, [...files.keys()].indexOf(path)];
            facts.forEach((fact, i) => view().setBigInt64(out + 8 * i, BigInt(fact), true));
            return 0;
        },
        // shortcut: it keeps the thread busy, a real sleep needs a page with cross origin isolation
        nili_web_sleep(ms) {
            const end = Date.now() + ms;
            while (Date.now() < end) { }
        },
        nili_web_local_time(seconds, at) {
            const d = new Date(seconds * 1000);
            const parts = [d.getSeconds(), d.getMinutes(), d.getHours(), d.getDate(), d.getMonth(), d.getFullYear() - 1900];
            parts.forEach((part, i) => view().setInt32(at + i * 4, part, true));
        },
    };
    const math = Object.fromEntries(Object.getOwnPropertyNames(Math).map(n => [n, Math[n]]));
    math.round = x => Math.sign(x) * Math.floor(Math.abs(x) + 0.5);
    math.fmod = (a, b) => a % b;

    const env_functions = {};
    for (const { name } of WebAssembly.Module.imports(module)) {
        if (wide[name]) env_functions[name] = (...given) => BigInt(wide[name](...given.map(Number)));
        else if (small[name]) env_functions[name] = (...given) => small[name](...given.map(Number));
        else env_functions[name] = math[name] ?? (() => { throw new Error(`the browser has no function ${name}`); });
    }

    instance = await WebAssembly.instantiate(module, { env: env_functions });
    try {
        const values = room(8 * (args.length + 1));
        args.forEach((arg, i) => {
            const at = keep(arg);
            view().setBigUint64(values + 8 * i, BigInt(at), true);
        });
        view().setBigUint64(values + 8 * args.length, 0n, true);
        return instance.exports.main(args.length, BigInt(values));
    } catch (e) {
        if (e instanceof Exit) return e.code;
        const why = e instanceof RangeError ? "stack overflow, a function calls itself too deep" : e.message;
        write(2, encoder.encode(`panic: ${why}\n`));
        return 101;
    }
}
