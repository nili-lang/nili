//! nili fmt changes how a program looks and nothing else, and has nothing left to do the second time
use ephyra::Source;
use nili_ephyra::run::{check_all, nili, run};
use nili_ephyra::{program, risky, Node};
use std::fs;
use std::path::Path;
use std::process::Command;

fn only_the_looks(nili: &Path, dir: &Path, program: &Node) {
    let nili = |args: &[&str]| {
        let mut command = Command::new(nili);
        command.current_dir(dir).args(args).env("NO_COLOR", "1");
        run(&mut command, &dir.join("said")).unwrap_or_else(|| panic!("nili {args:?} does not end"))
    };
    let text = program.to_string();
    for source in [text.replace('\n', " "), text] {
        fs::write(dir.join("a.nili"), &source).unwrap();
        let (tree, code) = nili(&["-p", "a.nili"]);
        assert!(code == Some(0), "the program does not parse: {tree}");
        let (said, code) = nili(&["fmt", "a.nili"]);
        assert!(code == Some(0), "nili fmt fails: {said}");
        let once = fs::read_to_string(dir.join("a.nili")).unwrap();
        assert!(nili(&["-p", "a.nili"]).0 == tree, "nili fmt changed the program:\n{once}");
        nili(&["fmt", "a.nili"]);
        let twice = fs::read_to_string(dir.join("a.nili")).unwrap();
        assert!(once == twice, "nili fmt is not done after one time:\n{once}\nthen\n{twice}");
    }
}

fn either(g: &mut Source) -> Node {
    if g.bool() {
        program(g)
    } else {
        risky::program(g)
    }
}

#[test]
fn fmt_changes_only_the_looks() {
    let nili = nili();
    check_all("fmt_changes_only_the_looks", either, |dir, p| only_the_looks(&nili, dir, p));
}
