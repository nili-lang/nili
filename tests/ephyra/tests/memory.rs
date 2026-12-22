//! what the checker lets through may not touch memory that is gone, free it twice or leak it. needs clang
use ephyra::{classify, signature};
use nili_ephyra::run::{check_all, nili, run};
use nili_ephyra::{risky, Node};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

/// takes out the lines the checker refuses until it takes the rest, None when that ends nowhere
fn accepted(nili: &Path, dir: &Path, program: &Node) -> Option<Node> {
    let mut p = program.clone();
    for _ in 0..25 {
        fs::write(dir.join("a.nili"), p.to_string()).unwrap();
        let mut check = Command::new(nili);
        check.current_dir(dir).args(["check", "a.nili"]).env("NO_COLOR", "1");
        let (said, code) = run(&mut check, &dir.join("said")).expect("nili check does not end");
        assert!(matches!(code, Some(0 | 1)), "nili check crashed: {said}\n{p}");
        if code == Some(0) {
            return Some(p);
        }
        let lines: Vec<usize> = said
            .lines()
            .filter(|l| l.contains(": error: "))
            .filter_map(|l| l.strip_prefix("a.nili:")?.split(':').next()?.parse().ok())
            .collect();
        let rest = p.without(&lines);
        if rest == p {
            if std::env::var_os("SHOW_REFUSED").is_some() {
                eprintln!("{said}");
            }
            return None;
        }
        p = rest;
    }
    None
}

/// the program that was left and what it printed
fn safe_when_accepted(nili: &Path, runtime: &Path, dir: &Path, program: &Node) -> Option<(Node, String)> {
    let p = accepted(nili, dir, program);
    classify(p.is_none(), "nothing left of it");
    let p = p?;
    classify(p.size().0 * 2 > program.size().0, "more than half is left");
    let mut lower = Command::new(nili);
    lower.current_dir(dir).args(["-l", "a.nili"]).env("NO_COLOR", "1");
    let (said, code) = run(&mut lower, &dir.join("a.txt")).expect("nili -l does not end");
    if said.contains("missing func main") {
        return None;
    }
    if code != Some(0) {
        let why = said.lines().find(|l| l.contains("error: ") || l.contains("panic")).unwrap_or("").to_string();
        signature(format!("does not build: {}", why.rsplit(": ").next().unwrap()));
        panic!("what passes the checks does not build: {said}\n{p}");
    }
    // clang only watches functions that ask for it. warnings come before the ir
    let start = said.find("%Vec = type").or(said.find("\ndeclare ")).or(said.find("\ndefine ")).unwrap_or(0);
    let start = said[..start].rfind("; ModuleID").unwrap_or(start);
    let ir: Vec<String> = said[start..]
        .lines()
        .map(|l| match l.strip_suffix('{') {
            Some(head) if l.starts_with("define ") => match head.rsplit_once(") #") {
                Some((a, b)) => format!("{a}) sanitize_address #{b}{{"),
                None => format!("{head}sanitize_address {{"),
            },
            _ => l.to_string(),
        })
        .collect();
    fs::write(dir.join("a.ll"), ir.join("\n")).unwrap();
    let mut clang = Command::new("clang");
    clang.current_dir(dir).args(["-O0", "-w", "-fsanitize=address", "-fsanitize-address-use-after-return=always"]);
    clang.arg("a.ll").arg(runtime).args(["-o", "a.exe", "-lm"]);
    let (said, code) = run(&mut clang, &dir.join("said")).expect("clang does not end");
    assert!(code == Some(0), "clang can't build the ir: {said}");
    let mut exe = Command::new(dir.join("a.exe"));
    exe.env("ASAN_OPTIONS", "detect_stack_use_after_return=1:detect_leaks=1:exitcode=99:symbolize=0");
    // a loop that gives itself more to do is no memory error
    let ran = run(&mut exe, &dir.join("ran"));
    classify(ran.is_none(), "does not end");
    let (said, code) = ran?;
    classify(code == Some(101), "panics");
    if code == Some(99) || !matches!(code, Some(0 | 101)) {
        let what = said.lines().find(|l| l.contains("ERROR: ")).unwrap_or("it crashed").to_string();
        let kind = what.split("Sanitizer: ").nth(1).unwrap_or(&what).split(' ').next().unwrap().to_string();
        // memory a panic leaves behind is no leak
        signature(kind.clone());
        let end = said.char_indices().nth(1500).map_or(said.len(), |(i, _)| i);
        panic!("{kind}, code {code:?}\n{p}\n{}", &said[..end]);
    }
    Some((p, said))
}

/// what a failed undo leaves is what was there before it
fn put_back(nili: &Path, runtime: &Path, dir: &Path, program: &Node) {
    let Some((p, said)) = safe_when_accepted(nili, runtime, dir, program) else { return };
    let undone = said.lines().any(|l| l == "undone");
    classify(undone, "undone");
    if !undone {
        return;
    }
    let lines = |when: &str| said.lines().filter_map(|l| l.strip_prefix(when)).collect::<Vec<_>>().join("\n");
    // a line that was refused is missing on one side
    let (before, after) = (lines("before "), lines("after "));
    let name = |l: &str| l.split(' ').next().unwrap().to_string();
    for was in before.lines() {
        if let Some(is) = after.lines().find(|l| name(l) == name(was)) {
            assert!(was == is, "undo left {is}\n    it was {was}\n{p}");
        }
    }
}

/// the runtime nili links programs with, from a cache of its own
fn runtime(nili: &Path, name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nili-ephyra-runtime-{name}"));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("a.nili"), "func main() {}\n").unwrap();
    let mut build = Command::new(nili);
    build.current_dir(&dir).args(["build", "a.nili", "-o", "a", "-O0"]).env("XDG_CACHE_HOME", &dir);
    assert!(build.status().unwrap().success());
    fs::read_dir(dir.join("nili")).unwrap().next().unwrap().unwrap().path()
}

#[test]
fn accepted_programs_are_safe() {
    let nili = nili();
    let runtime = runtime(&nili, "safe");
    check_all("accepted_programs_are_safe", risky::program, |dir, p| {
        safe_when_accepted(&nili, &runtime, dir, p);
    });
}

#[test]
fn undo_puts_everything_back() {
    let nili = nili();
    let runtime = runtime(&nili, "undo");
    check_all("undo_puts_everything_back", risky::undone, |dir, p| put_back(&nili, &runtime, dir, p));
}
