//! makes random nili programs that follow the rules of the language, types and ownership too. risky makes ones that
//! don't care about ownership.
pub mod risky;
pub mod run;

use ephyra::Source;
use std::fmt;
use std::ops::ControlFlow;

/// a piece of a program: text with expressions and blocks in between, so one shrinker does for all of it
#[derive(Clone, PartialEq)]
pub struct Node {
    ty: Option<Ty>,
    parts: Vec<Part>,
}

#[derive(Clone, PartialEq)]
enum Part {
    Text(String),
    Kid(Node),
    Block(Vec<Node>),
}

#[derive(Clone, PartialEq)]
enum Ty {
    Int(&'static str, u32, bool),
    Float(&'static str),
    Bool,
    Text,
    Array(Box<Ty>),
    Vec(Box<Ty>),
    Struct(usize),
    Enum,
}

const INTS: [Ty; 8] = [
    Ty::Int("int", 64, true),
    Ty::Int("uint", 64, false),
    Ty::Int("i8", 8, true),
    Ty::Int("i16", 16, true),
    Ty::Int("i32", 32, true),
    Ty::Int("u8", 8, false),
    Ty::Int("u16", 16, false),
    Ty::Int("u32", 32, false),
];
const INT: Ty = Ty::Int("int", 64, true);

impl Ty {
    fn name(&self) -> String {
        match self {
            Ty::Int(name, ..) | Ty::Float(name) => name.to_string(),
            Ty::Bool => "bool".into(),
            Ty::Text => "String".into(),
            Ty::Array(item) => format!("[{}; 4]", item.name()),
            Ty::Vec(item) => format!("Vec[{}]", item.name()),
            Ty::Struct(i) => format!("S{i}"),
            Ty::Enum => "E".into(),
        }
    }

    fn scalar(&self) -> bool {
        matches!(self, Ty::Int(..) | Ty::Float(_) | Ty::Bool)
    }

    fn simplest(&self) -> Option<&'static str> {
        match self {
            Ty::Int(..) => Some("1"),
            Ty::Float(_) => Some("1.0"),
            Ty::Bool => Some("true"),
            _ => None,
        }
    }
}

fn text(s: impl Into<String>) -> Part {
    Part::Text(s.into())
}

fn stmt(parts: Vec<Part>) -> Node {
    Node { ty: None, parts }
}

fn expr(ty: &Ty, parts: Vec<Part>) -> Node {
    Node { ty: Some(ty.clone()), parts }
}

impl Node {
    fn write(&self, out: &mut String, depth: usize) {
        for part in &self.parts {
            match part {
                Part::Text(s) => out.push_str(s),
                Part::Kid(n) => n.write(out, depth),
                Part::Block(nodes) => {
                    for n in nodes {
                        out.push('\n');
                        out.push_str(&"    ".repeat(depth));
                        n.write(out, depth + 1);
                    }
                    out.push('\n');
                    out.push_str(&"    ".repeat(depth.saturating_sub(1)));
                }
            }
        }
    }

    /// without the statements that start on these lines
    pub fn without(&self, lines: &[usize]) -> Node {
        let mut n = self.clone();
        n.drop_lines(&mut 0, lines);
        n
    }

    fn drop_lines(&mut self, line: &mut usize, bad: &[usize]) {
        for part in &mut self.parts {
            match part {
                Part::Text(_) => {}
                Part::Kid(n) => n.drop_lines(line, bad),
                Part::Block(nodes) => {
                    nodes.retain_mut(|n| {
                        *line += 1;
                        let start = *line;
                        n.drop_lines(line, bad);
                        !bad.contains(&start)
                    });
                    *line += 1;
                }
            }
        }
    }

    /// nodes, then letters: what a shrunk program has less of
    pub fn size(&self) -> (usize, usize) {
        let mut size = (1, 0);
        let mut add = |(nodes, letters)| {
            size.0 += nodes;
            size.1 += letters;
        };
        for part in &self.parts {
            match part {
                Part::Text(s) => add((0, s.len())),
                Part::Kid(n) => add(n.size()),
                Part::Block(nodes) => nodes.iter().for_each(|n| add(n.size())),
            }
        }
        size
    }
}

impl fmt::Display for Node {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        let mut out = String::new();
        self.write(&mut out, 0);
        f.write_str(out.trim_start())
    }
}

impl fmt::Debug for Node {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        write!(f, "\n{self}")
    }
}

/// a smaller program may use a name that is gone. it then fails to build, which is another failure than the one
/// being shrunk, so ephyra throws it away
pub fn shrink(n: &Node, visit: &mut dyn FnMut(Node) -> ControlFlow<()>) -> ControlFlow<()> {
    if let Some(ty) = &n.ty {
        if let Some(simple) = ty.simplest() {
            let simple = expr(ty, vec![text(format!("{}({simple})", ty.name()).replace("bool(true)", "true"))]);
            if simple.size() < n.size() {
                visit(simple)?;
            }
        }
        for part in &n.parts {
            match part {
                Part::Kid(kid) if kid.ty == n.ty => visit(kid.clone())?,
                _ => {}
            }
        }
    }
    for (at, part) in n.parts.iter().enumerate() {
        let mut with = |part: Part| {
            let mut smaller = n.clone();
            smaller.parts[at] = part;
            visit(smaller)
        };
        match part {
            Part::Text(_) => {}
            Part::Kid(kid) => shrink(kid, &mut |kid| with(Part::Kid(kid)))?,
            Part::Block(nodes) => {
                let mut step = nodes.len();
                while step > 0 {
                    for from in (0..nodes.len()).step_by(step) {
                        let mut rest = nodes.clone();
                        rest.drain(from..(from + step).min(nodes.len()));
                        with(Part::Block(rest))?;
                    }
                    step /= 2;
                }
                for (i, node) in nodes.iter().enumerate() {
                    for part in &node.parts {
                        if let Part::Block(inner) = part {
                            let mut flat = nodes.clone();
                            flat.splice(i..=i, inner.clone());
                            with(Part::Block(flat))?;
                        }
                    }
                    shrink(node, &mut |node| {
                        let mut changed = nodes.clone();
                        changed[i] = node;
                        with(Part::Block(changed))
                    })?;
                }
            }
        }
    }
    ControlFlow::Continue(())
}

#[derive(Clone)]
struct Var {
    name: String,
    ty: Ty,
    mutable: bool,
    /// a & or &mut parameter: lent on as it is, and it can't get a new value as a whole
    lent: bool,
}

struct Func {
    name: String,
    /// the type and how it is passed: "", "&" or "&mut "
    params: Vec<(Ty, &'static str)>,
    result: Ty,
    fails: bool,
}

struct Gen<'a> {
    g: &'a mut Source,
    structs: Vec<Vec<Ty>>,
    vars: Vec<Var>,
    funcs: Vec<Func>,
    names: usize,
    loops: usize,
    in_main: bool,
}

pub fn program(g: &mut Source) -> Node {
    let mut gen = Gen { g, structs: vec![], vars: vec![], funcs: vec![], names: 0, loops: 0, in_main: false };
    gen.program()
}

impl Gen<'_> {
    fn name(&mut self, kind: &str) -> String {
        self.names += 1;
        format!("{kind}{}", self.names)
    }

    fn scalar(&mut self) -> Ty {
        match self.g.int(0..=9) {
            0 => Ty::Bool,
            1 => Ty::Float("float"),
            2 => Ty::Float("f32"),
            3..=5 => INT,
            _ => self.g.pick(&INTS).clone(),
        }
    }

    fn any_type(&mut self) -> Ty {
        match self.g.int(0..=9) {
            0 => Ty::Text,
            1 => Ty::Array(Box::new(self.scalar())),
            2 | 3 => Ty::Vec(Box::new(self.scalar())),
            4 | 5 if !self.structs.is_empty() => Ty::Struct(self.g.index(self.structs.len())),
            6 => Ty::Enum,
            _ => self.scalar(),
        }
    }

    /// everything a variable reaches: itself, its fields and its items, as text that can be read or assigned.
    /// an index stays in range, but for a few that should stop the program
    fn places(&mut self, mutable: bool) -> Vec<(String, Ty)> {
        let mut todo: Vec<(String, Ty)> =
            self.vars.iter().filter(|v| v.mutable || !mutable).map(|v| (v.name.clone(), v.ty.clone())).collect();
        let mut at = 0;
        while at < todo.len() {
            let (path, ty) = todo[at].clone();
            match ty {
                Ty::Array(item) | Ty::Vec(item) => {
                    let index = self.index();
                    todo.push((format!("{path}[{index}]"), *item));
                }
                Ty::Struct(i) => {
                    for (f, ty) in self.structs[i].clone().into_iter().enumerate() {
                        todo.push((format!("{path}.f{f}"), ty));
                    }
                }
                _ => {}
            }
            at += 1;
        }
        todo
    }

    fn index(&mut self) -> String {
        let ints: Vec<String> = self.vars.iter().filter(|v| v.ty == INT).map(|v| v.name.clone()).collect();
        if ints.is_empty() || self.g.bool() {
            return self.g.int(0..=3).to_string();
        }
        let name = self.g.pick(&ints).clone();
        if self.g.bool_with(0.02) {
            name
        } else {
            format!("{name} & 3")
        }
    }

    fn place(&mut self, ty: &Ty, mutable: bool) -> Option<String> {
        let fit: Vec<String> = self.places(mutable).into_iter().filter(|p| p.1 == *ty).map(|p| p.0).collect();
        if fit.is_empty() {
            None
        } else {
            Some(self.g.pick(&fit).clone())
        }
    }

    fn literal(&mut self, ty: &Ty) -> Node {
        let s = match ty {
            Ty::Int(name, bits, signed) => {
                let (low, high) = if *signed {
                    (-(1i128 << (bits - 1)), (1i128 << (bits - 1)) - 1)
                } else {
                    (0, (1i128 << bits) - 1)
                };
                let n = match self.g.int(0..=5) {
                    0 => low + self.g.int(0i64..=3) as i128,
                    1 => high - self.g.int(0i64..=3) as i128,
                    2 => (self.g.int(i64::MIN..=i64::MAX) as i128).clamp(low, high),
                    _ => (self.g.int(-9i64..=9) as i128).max(low),
                };
                // a literal in uint(...) is an int first
                if n > i64::MAX as i128 {
                    format!("(~uint({}))", high - n)
                } else {
                    format!("{name}({n})")
                }
            }
            Ty::Float(name) => {
                let n = self.g.pick(&["0.0", "1.0", "-1.0", "0.1", "-2.5", "3.0e9", "1.0e19", "-1.0e30", "1.0e-30"]);
                format!("{name}({n})")
            }
            Ty::Bool => self.g.bool().to_string(),
            _ => unreachable!(),
        };
        expr(ty, vec![text(s)])
    }

    fn expr(&mut self, ty: &Ty, depth: usize) -> Node {
        if depth == 0 || self.g.bool_with(0.2) {
            return match self.place(ty, false) {
                Some(place) if self.g.bool_with(0.8) => expr(ty, vec![text(place)]),
                _ => self.literal(ty),
            };
        }
        let d = depth - 1;
        if self.g.bool_with(0.1) {
            let (c, a, b) = (self.expr(&Ty::Bool, d), self.expr(ty, d), self.expr(ty, d));
            let parts = vec![
                text("(if "),
                Part::Kid(c),
                text(" { "),
                Part::Kid(a),
                text(" } else { "),
                Part::Kid(b),
                text(" })"),
            ];
            return expr(ty, parts);
        }
        let two = |start: &str, a: Node, mid: &str, b: Node, end: &str| {
            expr(ty, vec![text(start), Part::Kid(a), text(mid), Part::Kid(b), text(end)])
        };
        match ty {
            Ty::Int(name, bits, signed) => match self.g.int(0..=11) {
                0..=3 => {
                    let f = *self.g.pick(&["wrapping_add(", "wrapping_sub(", "wrapping_mul(", "min(", "max("]);
                    two(f, self.expr(ty, d), ", ", self.expr(ty, d), ")")
                }
                4 | 5 => {
                    let op = *self.g.pick(&[" & ", " | ", " ^ "]);
                    two("(", self.expr(ty, d), op, self.expr(ty, d), ")")
                }
                6 => {
                    let op = *self.g.pick(&[" << (", " >> ("]);
                    two("(", self.expr(ty, d), op, self.expr(ty, d), &format!(" & {}))", bits - 1))
                }
                7 => {
                    let op = *self.g.pick(&[" / (", " % ("]);
                    two("(", self.expr(ty, d), op, self.expr(ty, d), " | 1))")
                }
                // these stop the program when they overflow
                8 if self.g.bool_with(0.15) => {
                    let op = *self.g.pick(&[" + ", " - ", " * "]);
                    two("(", self.expr(ty, 0), op, self.expr(ty, 0), ")")
                }
                9 => expr(ty, vec![text("(~"), Part::Kid(self.expr(ty, d)), text(")")]),
                10 if *signed && self.g.bool_with(0.15) => {
                    expr(ty, vec![text("(-"), Part::Kid(self.expr(ty, 0)), text(")")])
                }
                _ => {
                    let from = loop {
                        let from = self.scalar();
                        if from != Ty::Bool {
                            break from;
                        }
                    };
                    expr(ty, vec![text(format!("{name}(")), Part::Kid(self.expr(&from, d)), text(")")])
                }
            },
            Ty::Float(name) => {
                if self.g.bool_with(0.2) {
                    let from = self.g.pick(&INTS).clone();
                    return expr(ty, vec![text(format!("{name}(")), Part::Kid(self.expr(&from, d)), text(")")]);
                }
                let op = *self.g.pick(&[" + ", " - ", " * ", " / "]);
                two("(", self.expr(ty, d), op, self.expr(ty, d), ")")
            }
            Ty::Bool => match self.g.int(0..=4) {
                0 => expr(ty, vec![text("(!"), Part::Kid(self.expr(ty, d)), text(")")]),
                1 => {
                    let op = *self.g.pick(&[" && ", " || "]);
                    two("(", self.expr(ty, d), op, self.expr(ty, d), ")")
                }
                _ => {
                    let of = self.scalar();
                    let ops: &[&str] = if of == Ty::Bool {
                        &[" == ", " != "]
                    } else {
                        &[" == ", " != ", " < ", " <= ", " > ", " >= "]
                    };
                    let op = *self.g.pick(ops);
                    two("(", self.expr(&of, d), op, self.expr(&of, d), ")")
                }
            },
            _ => unreachable!(),
        }
    }

    /// a new value of any type
    fn value(&mut self, ty: &Ty) -> Vec<Part> {
        match ty {
            Ty::Text => {
                let s = *self.g.pick(&["", "a", "\u{e7}ay", "a longer text that does not fit in a few bytes"]);
                vec![text(format!("String.from(\"{s}\")"))]
            }
            Ty::Array(item) | Ty::Vec(item) => {
                let (start, end) = if matches!(ty, Ty::Vec(_)) { ("Vec.from([", "])") } else { ("[", "]") };
                let mut parts = vec![text(start)];
                for i in 0..4 {
                    if i > 0 {
                        parts.push(text(", "));
                    }
                    parts.push(Part::Kid(self.expr(item, 1)));
                }
                parts.push(text(end));
                parts
            }
            Ty::Struct(i) => {
                let mut parts = vec![text(format!("S{i} {{ "))];
                for (f, ty) in self.structs[*i].clone().iter().enumerate() {
                    parts.push(text(format!("{}f{f}: ", if f > 0 { ", " } else { "" })));
                    parts.extend(self.value(ty));
                }
                parts.push(text(" }"));
                parts
            }
            Ty::Enum => match self.g.int(0..=2) {
                0 => vec![text("E.Empty")],
                1 => vec![text("E.One("), Part::Kid(self.expr(&INT, 1)), text(")")],
                _ => vec![
                    text("E.Two("),
                    Part::Kid(self.expr(&INTS[5], 1)),
                    text(", "),
                    Part::Kid(self.expr(&Ty::Float("float"), 1)),
                    text(")"),
                ],
            },
            _ => vec![Part::Kid(self.expr(ty, 3))],
        }
    }

    fn declare(&mut self, mutable: bool) -> Node {
        let ty = self.any_type();
        let name = self.name("v");
        let mut parts = vec![text(format!("{}{name}: {} = ", if mutable { "mut " } else { "" }, ty.name()))];
        parts.extend(self.value(&ty));
        parts.push(text(";"));
        self.vars.push(Var { name, ty, mutable, lent: false });
        stmt(parts)
    }

    /// what a block declares is gone after it
    fn block(&mut self, depth: usize) -> Part {
        let known = self.vars.len();
        let nodes = (0..self.g.int(1..=4)).map(|_| self.stmt(depth)).collect();
        self.vars.truncate(known);
        Part::Block(nodes)
    }

    fn block_with(&mut self, depth: usize, vars: &[(&str, Ty)]) -> Part {
        let known = self.vars.len();
        self.vars.extend(vars.iter().map(|(name, ty)| Var {
            name: name.to_string(),
            ty: ty.clone(),
            mutable: false,
            lent: false,
        }));
        let block = self.block(depth);
        self.vars.truncate(known);
        block
    }

    fn stmt(&mut self, depth: usize) -> Node {
        let kind = self.g.int(0..=19);
        match kind {
            0..=2 => {
                let mutable = self.g.bool_with(0.8);
                self.declare(mutable)
            }
            3 => {
                let places = self.places(false);
                let place = self.g.pick(&places).0.clone();
                stmt(vec![text(format!("print({place});"))])
            }
            4 | 5 if depth > 0 => {
                let (c, a, b) = (self.expr(&Ty::Bool, 2), self.block(depth - 1), self.block(depth - 1));
                stmt(vec![text("if "), Part::Kid(c), text(" {"), a, text("} else {"), b, text("}")])
            }
            6 | 7 if depth > 0 && self.loops < 2 => {
                let (name, times) = (self.name("n"), self.g.int(1..=6));
                self.loops += 1;
                let mut body = self.block_with(depth - 1, &[(&name, INT)]);
                self.loops -= 1;
                if self.g.bool_with(0.3) {
                    let c = self.expr(&Ty::Bool, 1);
                    let how = *self.g.pick(&["break", "continue"]);
                    if let Part::Block(nodes) = &mut body {
                        nodes.insert(0, stmt(vec![text("if "), Part::Kid(c), text(format!(" {{ {how}; }}"))]));
                    }
                }
                stmt(vec![text(format!("for {name} in 0..{times} {{")), body, text("}")])
            }
            8 if depth > 0 => {
                let of = self.expr(&INT, 1);
                let (a, b, c) = (self.block(depth - 1), self.block(depth - 1), self.block(depth - 1));
                let parts = vec![
                    text("match "),
                    Part::Kid(of),
                    text(" { 0 | 7 => {"),
                    a,
                    text("} -5..=5 => {"),
                    b,
                    text("} _ => {"),
                    c,
                    text("} }"),
                ];
                stmt(parts)
            }
            9 if depth > 0 => {
                // a match through &mut is not in the language yet
                let mut places = self.places(false);
                places.retain(|(place, ty)| {
                    *ty == Ty::Enum && !self.vars.iter().any(|v| v.name == *place && v.lent && v.mutable)
                });
                if places.is_empty() {
                    return self.declare(true);
                }
                let place = self.g.pick(&places).0.clone();
                let (x, y, z) = (self.name("x"), self.name("x"), self.name("x"));
                let a = self.block_with(depth - 1, &[(&x, INT)]);
                let b = self.block_with(depth - 1, &[(&y, INTS[5].clone()), (&z, Ty::Float("float"))]);
                let c = self.block(depth - 1);
                let parts = vec![
                    text(format!("match {place} {{ E.One({x}) => {{")),
                    a,
                    text(format!("}} E.Two({y}, {z}) => {{")),
                    b,
                    text("} _ => {"),
                    c,
                    text("} }"),
                ];
                stmt(parts)
            }
            10 | 11 if self.loops < if self.in_main { 2 } else { 1 } => {
                self.call(false).unwrap_or_else(|| self.declare(true))
            }
            _ => self.change(),
        }
    }

    fn change(&mut self) -> Node {
        let mut places = self.places(true);
        places.retain(|(place, ty)| {
            matches!(ty, Ty::Text | Ty::Vec(_)) || !self.vars.iter().any(|v| v.name == *place && v.lent)
        });
        if places.is_empty() {
            return self.declare(true);
        }
        let (place, ty) = self.g.pick(&places).clone();
        let whole = !self.vars.iter().any(|v| v.name == place && v.lent);
        match &ty {
            Ty::Text if !whole || self.g.bool() => stmt(vec![text(format!("{place}.push(\"xy\");"))]),
            Ty::Vec(item) if !whole || self.g.bool_with(0.8) => {
                let item = self.expr(item, 2);
                match self.g.int(0..=3) {
                    0 => stmt(vec![text(format!("{place}.insert(1, ")), Part::Kid(item), text(");")]),
                    1 => stmt(vec![
                        text(format!("{place}.push(")),
                        Part::Kid(item),
                        text(format!("); {place}.remove(0);")),
                    ]),
                    2 => stmt(vec![text(format!("{place}.swap(0, len({place}) - 1);"))]),
                    _ => stmt(vec![text(format!("{place}.push(")), Part::Kid(item), text(");")]),
                }
            }
            _ => {
                let mut parts = vec![text(format!("{place} = "))];
                parts.extend(self.value(&ty));
                parts.push(text(";"));
                stmt(parts)
            }
        }
    }

    /// calls a function made before this one, so nothing recurses. every reference goes to another variable
    fn call(&mut self, may_fail: bool) -> Option<Node> {
        if self.funcs.is_empty() {
            return None;
        }
        let f = self.g.index(self.funcs.len());
        let (name, params, result, fails) = {
            let f = &self.funcs[f];
            (f.name.clone(), f.params.clone(), f.result.clone(), f.fails)
        };
        let mut lent: Vec<String> = vec![];
        let mut parts = vec![];
        for (i, (ty, how)) in params.iter().enumerate() {
            if i > 0 {
                parts.push(text(", "));
            }
            if how.is_empty() {
                parts.push(Part::Kid(self.literal(ty)));
                continue;
            }
            let fit: Vec<String> = self
                .vars
                .iter()
                .filter(|v| {
                    v.ty == *ty
                        && (if *how == "&" { !(v.lent && v.mutable) } else { v.mutable })
                        && !lent.contains(&v.name)
                })
                .map(|v| v.name.clone())
                .collect();
            if fit.is_empty() {
                return None;
            }
            let var = self.g.pick(&fit).clone();
            let is_lent = self.vars.iter().any(|v| v.name == var && v.lent);
            parts.push(text(if is_lent { var.clone() } else { format!("{how}{var}") }));
            lent.push(var);
        }
        let var = self.name("v");
        parts.insert(0, text(format!("{var}: {} = {name}(", result.name())));
        parts.push(text(")"));
        if fails && may_fail {
            parts.push(text("?"));
        } else if fails {
            parts.push(text(".unwrap_or("));
            parts.push(Part::Kid(self.literal(&result)));
            parts.push(text(")"));
        }
        parts.push(text(";"));
        self.vars.push(Var { name: var, ty: result, mutable: false, lent: false });
        Some(stmt(parts))
    }

    /// changes things and then may fail, so they have to go back
    fn undo(&mut self) -> Node {
        let known = self.vars.len();
        let mut nodes = vec![];
        for _ in 0..self.g.int(1..=4) {
            nodes.push(self.stmt(1));
        }
        nodes.extend(self.call(true));
        let c = self.expr(&Ty::Bool, 2);
        nodes.push(stmt(vec![text("if "), Part::Kid(c), text(" { return Err(String.from(\"no\")); }")]));
        nodes.push(self.stmt(1));
        self.vars.truncate(known);
        stmt(vec![text("undo {"), Part::Block(nodes), text("}")])
    }

    fn func(&mut self) -> Node {
        let globals = self.vars.len();
        let name = self.name("call");
        let mut params = vec![];
        let mut list = vec![];
        for _ in 0..self.g.int(0..=3) {
            let ty = self.any_type();
            let how = if ty.scalar() { "" } else { *self.g.pick(&["&", "&mut ", "&mut "]) };
            let param = self.name("p");
            list.push(format!("{param}: {how}{}", ty.name()));
            self.vars.push(Var { name: param, ty: ty.clone(), mutable: how == "&mut ", lent: !how.is_empty() });
            params.push((ty, how));
        }
        let (result, fails) = (self.scalar(), self.g.bool_with(0.6));
        let mut body: Vec<Node> = (0..self.g.int(1..=4)).map(|_| self.stmt(2)).collect();
        if fails {
            body.push(self.undo());
            body.push(self.stmt(1));
        }
        let back = Part::Kid(self.expr(&result, 2));
        body.push(if fails {
            stmt(vec![text("return Ok("), back, text(");")])
        } else {
            stmt(vec![text("return "), back, text(";")])
        });
        self.vars.truncate(globals);
        let returns = if fails { format!("Result[{}, String]", result.name()) } else { result.name() };
        let head = format!("func {name}({}) -> {returns} {{", list.join(", "));
        self.funcs.push(Func { name, params, result, fails });
        stmt(vec![text(head), Part::Block(body), text("}")])
    }

    fn program(&mut self) -> Node {
        let mut top = vec![stmt(vec![text("enum E { Empty, One(int), Two(u8, float) }")])];
        for i in 0..self.g.int(1..=2) {
            let fields: Vec<Ty> = (0..self.g.int(1..=5)).map(|_| self.any_type()).collect();
            let list: Vec<String> = fields.iter().enumerate().map(|(f, ty)| format!("f{f}: {}", ty.name())).collect();
            top.push(stmt(vec![text(format!("struct S{i} {{ {} }}", list.join(", ")))]));
            self.structs.push(fields);
        }
        for _ in 0..self.g.int(1..=3) {
            let (ty, name) = (self.scalar(), self.name("G"));
            top.push(stmt(vec![
                text(format!("mut {name}: {} = ", ty.name())),
                Part::Kid(self.literal(&ty)),
                text(";"),
            ]));
            self.vars.push(Var { name, ty, mutable: true, lent: false });
        }
        for _ in 0..self.g.int(1..=4) {
            top.push(self.func());
        }
        self.in_main = true;
        let mut body: Vec<Node> = (0..self.g.int(3..=6)).map(|_| self.declare(true)).collect();
        body.extend((0..self.g.int(3..=10)).map(|_| self.stmt(3)));
        for v in &self.vars {
            body.push(stmt(vec![text(format!("print(\"{0}\", {0});", v.name))]));
        }
        top.push(stmt(vec![text("func main() {"), Part::Block(body), text("}")]));
        stmt(vec![Part::Block(top)])
    }
}
