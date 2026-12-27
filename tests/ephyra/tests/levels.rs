//! -O0 and -O3 have to make programs that do the same: what they print, how they end and where they panic
use ephyra::{classify, signature};
use nili_ephyra::run::{accepted, check_all, nili, run};
use nili_ephyra::{program, risky, Node};
use std::fs;
use std::path::Path;
use std::process::Command;

/// None when it does not end
fn said_by(exe: &Path, dir: &Path, program: &Node) -> Option<(String, Option<i32>)> {
    let (said, code) = run(&mut Command::new(exe), &dir.join("out"))?;
    // threads that panic at once write over each other
    let all = if program.to_string().contains("thread.map(") { said.find("panic at ") } else { None };
    Some((said[..all.unwrap_or(said.len())].to_string(), code))
}

fn same_at_both_levels(nili: &Path, dir: &Path, program: &Node) {
    let source = dir.join("a.nili");
    fs::write(&source, program.to_string()).unwrap();
    let mut results = vec![];
    for level in ["-O0", "-O3"] {
        let exe = dir.join(format!("a{level}.exe"));
        let mut build = Command::new(nili);
        build.arg("build").arg(&source).arg("-o").arg(&exe).arg(level).env("NO_COLOR", "1");
        let (said, code) =
            run(&mut build, &dir.join("out")).unwrap_or_else(|| panic!("nili build {level} does not end"));
        assert!(matches!(code, Some(0 | 1)), "nili build {level} crashed: {said}");
        if code == Some(1) {
            // the generator broke a rule. by message, so that shrinking keeps to the same rule
            let why = said.lines().next().unwrap_or("").rsplit("error: ").next().unwrap();
            signature(format!("does not build: {}", why.replace(|c: char| c.is_ascii_digit(), "")));
            panic!("the program does not build: {said}");
        }
        results.push(said_by(&exe, dir, program));
    }
    // a loop can double what the loops around it go over
    classify(results[0].is_none(), "does not end");
    if results == [None, None] {
        return;
    }
    let code = results[0].as_ref().expect("-O0 does not end, -O3 does").1;
    classify(code == Some(101), "panics");
    assert!(matches!(code, Some(0 | 101)), "the program crashed: {:?}", results[0]);
    // a Map has another order each time it runs, so then one of the runs of each has to be the same
    if results[0] != results[1] && program.to_string().contains("Map") {
        let again = |level: &str| -> Vec<_> {
            (0..30).map(|_| said_by(&dir.join(format!("a{level}.exe")), dir, program)).collect()
        };
        let slow = again("-O0");
        if again("-O3").iter().any(|r| slow.contains(r)) {
            return;
        }
    }
    assert_eq!(results[0], results[1], "-O0 and -O3 differ");
}

#[test]
fn levels_agree() {
    let nili = nili();
    check_all("levels_agree", program, |dir, p| same_at_both_levels(&nili, dir, p));
}

/// the ones with slices, maps, boxes and closures, without what the checker refuses
#[test]
fn levels_agree_on_what_is_left() {
    let nili = nili();
    check_all("levels_agree_on_what_is_left", risky::program, |dir, p| {
        if let Some(p) = accepted(&nili, dir, p) {
            same_at_both_levels(&nili, dir, &p);
        }
    });
}
