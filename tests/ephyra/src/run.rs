//! what every property needs: running commands with a time limit, and many programs at a time
use crate::{shrink, Node};
use ephyra::{check, Config, GenExt, Source};
use std::fs::{self, File};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

const LIMIT: Duration = Duration::from_secs(10);

/// what the command printed and its exit code, None when it ran too long
pub fn run(command: &mut Command, out: &Path) -> Option<(String, Option<i32>)> {
    let file = File::create(out).unwrap();
    let mut child = command.stdin(Stdio::null()).stderr(file.try_clone().unwrap()).stdout(file).spawn().unwrap();
    let start = Instant::now();
    loop {
        if let Some(status) = child.try_wait().unwrap() {
            return Some((String::from_utf8_lossy(&fs::read(out).unwrap()).into_owned(), status.code()));
        }
        if start.elapsed() > LIMIT {
            child.kill().unwrap();
            child.wait().unwrap();
            return None;
        }
        std::thread::sleep(Duration::from_micros(500));
    }
}

/// build/nili, or what NILI says
pub fn nili() -> PathBuf {
    let nili = std::env::var_os("NILI").map(PathBuf::from);
    let nili = nili.unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../../build/nili"));
    nili.canonicalize().expect("build nili first, or say where it is with NILI=path")
}

/// takes out the lines the checker refuses until it takes the rest, None when that ends nowhere
pub fn accepted(nili: &Path, dir: &Path, program: &Node) -> Option<Node> {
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
            return None;
        }
        p = rest;
    }
    None
}

/// as many at a time as half the cores, each with its own directory. 20 seconds, or what EPHYRA_BUDGET_MS says
pub fn check_all(name: &str, program: fn(&mut Source) -> Node, property: impl Fn(&Path, &Node) + Sync) {
    let jobs = std::thread::available_parallelism().map_or(1, |n| n.get().div_ceil(2));
    let property = &property;
    let reports: Vec<_> = std::thread::scope(|s| {
        let running: Vec<_> = (0..jobs)
            .map(|job| {
                s.spawn(move || {
                    let dir = std::env::temp_dir().join(format!("nili-ephyra-{}-{name}-{job}", std::process::id()));
                    fs::create_dir_all(&dir).unwrap();
                    let config = Config { budget_ms: Some(20_000), ..Config::default() }.name(format!("{name}_{job}"));
                    let programs = (move |g: &mut Source| program(g)).with_shrink(shrink);
                    let report = check(&config, programs, |p: Node| property(&dir, &p));
                    fs::remove_dir_all(&dir).unwrap();
                    report
                })
            })
            .collect();
        running.into_iter().map(|r| r.join().unwrap()).collect()
    });
    println!("{} programs", reports.iter().map(|r| r.tests).sum::<u64>());
    println!("{}", reports[0]);
    for report in reports {
        report.assert_passed();
    }
}
