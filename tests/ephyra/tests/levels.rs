//! -O0 and -O2 have to make programs that do the same: what they print, how they end and where they panic
use ephyra::{check, classify, signature, Config, GenExt, Source};
use nili_ephyra::{program, shrink, Node};
use std::fs::{self, File};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

const LIMIT: Duration = Duration::from_secs(10);

/// what the command printed and its exit code, None when it ran too long
fn run(command: &mut Command, out: &Path) -> Option<(String, Option<i32>)> {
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

fn same_at_both_levels(nili: &Path, dir: &Path, program: &Node) {
    let source = dir.join("a.nili");
    fs::write(&source, program.to_string()).unwrap();
    let mut results = vec![];
    for level in ["-O0", "-O2"] {
        let exe = dir.join(format!("a{level}.exe"));
        let built = run(
            Command::new(nili).arg("build").arg(&source).arg("-o").arg(&exe).arg(level).env("NO_COLOR", "1"),
            &dir.join("out"),
        );
        let (said, code) = built.unwrap_or_else(|| panic!("nili build {level} does not end"));
        assert!(matches!(code, Some(0 | 1)), "nili build {level} crashed: {said}");
        if code == Some(1) {
            // the generator broke a rule. by message, so that shrinking keeps to the same rule
            let why = said.lines().next().unwrap_or("").rsplit("error: ").next().unwrap();
            signature(format!("does not build: {}", why.replace(|c: char| c.is_ascii_digit(), "")));
            panic!("the program does not build: {said}");
        }
        results.push(
            run(&mut Command::new(&exe), &dir.join("out"))
                .unwrap_or_else(|| panic!("the {level} program does not end")),
        );
    }
    let code = results[0].1;
    classify(code == Some(101), "panics");
    assert!(matches!(code, Some(0 | 101)), "the program crashed: {:?}", results[0]);
    assert_eq!(results[0], results[1], "-O0 and -O2 differ");
}

/// as many at a time as half the cores, EPHYRA_BUDGET_MS says for how long
#[test]
fn levels_agree() {
    let nili = std::env::var_os("NILI")
        .map(PathBuf::from)
        .unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../../build/nili"));
    let nili = nili.canonicalize().expect("build nili first, or say where it is with NILI=path");
    let jobs = std::thread::available_parallelism().map_or(1, |n| n.get().div_ceil(2));
    let reports: Vec<_> = std::thread::scope(|s| {
        let running: Vec<_> = (0..jobs)
            .map(|job| {
                let nili = &nili;
                s.spawn(move || {
                    let dir = std::env::temp_dir().join(format!("nili-ephyra-{}-{job}", std::process::id()));
                    fs::create_dir_all(&dir).unwrap();
                    let config = Config::default().name(format!("levels_agree_{job}"));
                    let programs = (|g: &mut Source| program(g)).with_shrink(shrink);
                    let report = check(&config, programs, |p: Node| same_at_both_levels(nili, &dir, &p));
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
