use std::collections::{HashMap, HashSet};

#[allow(dead_code)]
struct User { name: String, mail: String, age: u8, admin: bool }

fn main() {
    let n = 1_000_000i64;
    let args: Vec<String> = std::env::args().collect();
    match args[1].as_str() {
        "ints" => {
            let mut all = Vec::new();
            for i in 0..n { all.push(i); }
            println!("{}", all.len());
        }
        "texts" => {
            let mut all = Vec::new();
            for i in 0..n { all.push(format!("u{i}")); }
            println!("{}", all.len());
        }
        "users" => {
            let mut all = Vec::new();
            for i in 0..n { all.push(User { name: format!("u{i}"), mail: format!("u{i}@mail.example"), age: 3, admin: false }); }
            println!("{}", all.len());
        }
        "map" => {
            let mut all = HashMap::new();
            for i in 0..n { all.insert(i * 7, i); }
            println!("{}", all.len());
        }
        "textmap" => {
            let mut all = HashMap::new();
            for i in 0..n { all.insert(format!("u{i}"), i); }
            println!("{}", all.len());
        }
        "set" => {
            let mut all = HashSet::new();
            for i in 0..n { all.insert(i); }
            println!("{}", all.len());
        }
        "smallmaps" => {
            let mut all = Vec::new();
            for i in 0..n / 5 {
                let mut one = HashMap::new();
                one.insert("a".to_string(), i);
                one.insert("b".to_string(), i);
                all.push(one);
            }
            println!("{}", all.len());
        }
        "boxes" => {
            let mut all = Vec::new();
            for i in 0..n { all.push(Box::new(i)); }
            println!("{}", all.len());
        }
        "file" => {
            let text = std::fs::read_to_string(&args[2]).unwrap();
            println!("{}", text.lines().map(|line| line.len()).sum::<usize>());
        }
        _ => println!("which one?"),
    }
}
