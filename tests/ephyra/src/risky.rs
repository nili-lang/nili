//! programs with the right types that move, lend, keep and change owned values without a thought. the checker has to
//! refuse what is not safe, so whatever it lets through may not touch memory that is gone
use crate::{stmt, text, Node, Part};
use ephyra::Source;

#[derive(Clone, PartialEq, Debug)]
enum T {
    Int,
    Text,
    View,
    Vec(Box<T>),
    Array(Box<T>),
    Map(Box<T>),
    /// a map with texts as keys
    Named(Box<T>),
    Boxed(Box<T>),
    Maybe(Box<T>),
    Slice(Box<T>),
    S,
    E,
    Tree,
    /// fields of every size, so their order in memory is not the one here
    Mixed,
    Bool,
}
use T::*;

fn of(kind: fn(Box<T>) -> T, item: T) -> T {
    kind(Box::new(item))
}

fn types() -> std::vec::Vec<T> {
    vec![
        Text,
        Text,
        Int,
        View,
        of(Vec, Text),
        of(Vec, Text),
        of(Array, Text),
        of(Map, Text),
        of(Boxed, Text),
        of(Maybe, Text),
        S,
        S,
        E,
        Tree,
        of(Slice, Text),
        of(Slice, Int),
        of(Array, Int),
        of(Vec, of(Vec, Text)),
        of(Map, of(Vec, Text)),
        of(Map, of(Array, Text)),
        of(Vec, View),
        of(Maybe, View),
        of(Boxed, S),
        of(Array, S),
        of(Maybe, S),
        of(Maybe, of(Boxed, Tree)),
        of(Vec, E),
        of(Named, Text),
        of(Named, of(Vec, Text)),
        of(Map, Int),
        of(Map, Mixed),
        of(Maybe, of(Vec, Text)),
        of(Maybe, of(Map, Text)),
        of(Maybe, Bool),
        of(Maybe, E),
        of(Maybe, of(Maybe, Text)),
        of(Vec, of(Maybe, Text)),
        of(Vec, Mixed),
        of(Vec, of(Boxed, Int)),
        Mixed,
        Mixed,
    ]
}

const PRELUDE: &str = "import std.vec; import std.thread; \
    struct S { a: String, v: Vec[String], r: [String; 2], b: Box[String] } \
    enum E { A(String), B(Vec[String]), C } \
    struct Tree { v: String, kids: Vec[Tree] } \
    struct Mixed { on: bool, n: int, t: String, k: u8, o: Option[String], w: Option[bool], l: Option[Vec[String]], h: u16 } \
    func twice(f: &func(int)) { f(0); f(1); } \
    func with[T](x: &T, f: &func(&T)) { f(x); f(x); } \
    func change[T](x: &mut T, f: &func(&mut T)) { f(x); f(x); } \
    func same[T](x: T) -> T { return x; } \
    func first(s: str) -> str { return s; }";

impl T {
    fn name(&self) -> String {
        match self {
            Int => "int".into(),
            Text => "String".into(),
            View => "str".into(),
            Vec(t) => format!("Vec[{}]", t.name()),
            Array(t) => format!("[{}; 2]", t.name()),
            Map(t) => format!("Map[int, {}]", t.name()),
            Named(t) => format!("Map[String, {}]", t.name()),
            Boxed(t) => format!("Box[{}]", t.name()),
            Maybe(t) => format!("Option[{}]", t.name()),
            Slice(t) => format!("[]{}", t.name()),
            S => "S".into(),
            E => "E".into(),
            Tree => "Tree".into(),
            Mixed => "Mixed".into(),
            Bool => "bool".into(),
        }
    }
}

#[derive(Clone)]
struct Var {
    name: String,
    ty: T,
    lent: bool,
}

#[derive(Clone)]
struct Func {
    name: String,
    method: bool,
    params: std::vec::Vec<(T, &'static str)>,
    result: Option<T>,
}

struct Gen<'a> {
    g: &'a mut Source,
    vars: std::vec::Vec<Var>,
    funcs: std::vec::Vec<Func>,
    names: usize,
    result: Option<T>,
    fails: bool,
    /// how many values this one is inside of
    inside: usize,
}

pub fn program(g: &mut Source) -> Node {
    let mut make = Gen { g, vars: vec![], funcs: vec![], names: 0, result: None, fails: false, inside: 0 };
    make.program()
}

/// calls a function that changes what it can reach inside an undo and then fails. main prints everything before and
/// after, and "undone" when it did fail
pub fn undone(g: &mut Source) -> Node {
    let mut make = Gen { g, vars: vec![], funcs: vec![], names: 0, result: None, fails: false, inside: 0 };
    make.undone()
}

impl Gen<'_> {
    fn name(&mut self, kind: &str) -> String {
        self.names += 1;
        format!("{kind}{}", self.names)
    }

    fn any(&mut self) -> T {
        self.g.pick(&types()).clone()
    }

    fn places(&self) -> std::vec::Vec<(String, T, bool)> {
        let mut all: std::vec::Vec<(String, T, bool, usize)> =
            self.vars.iter().map(|v| (v.name.clone(), v.ty.clone(), v.lent, 0)).collect();
        let mut at = 0;
        while at < all.len() {
            let (p, ty, _, depth) = all[at].clone();
            at += 1;
            if depth == 3 {
                continue;
            }
            let parts = match ty {
                Vec(t) | Array(t) | Slice(t) => vec![(format!("{p}[0]"), *t.clone()), (format!("{p}[1]"), *t)],
                Map(t) => vec![(format!("{p}[1]"), *t)],
                Named(t) => vec![(format!("{p}[\"one\"]"), *t)],
                Mixed => vec![
                    (format!("{p}.n"), Int),
                    (format!("{p}.t"), Text),
                    (format!("{p}.o"), of(Maybe, Text)),
                    (format!("{p}.w"), of(Maybe, Bool)),
                    (format!("{p}.l"), of(Maybe, of(Vec, Text))),
                ],
                Boxed(t) => vec![(format!("(*{p})"), *t)],
                S => vec![
                    (format!("{p}.a"), Text),
                    (format!("{p}.v"), of(Vec, Text)),
                    (format!("{p}.r"), of(Array, Text)),
                    (format!("{p}.b"), of(Boxed, Text)),
                ],
                Tree => vec![(format!("{p}.v"), Text), (format!("{p}.kids"), of(Vec, Tree))],
                _ => vec![],
            };
            all.extend(parts.into_iter().map(|(p, t)| (p, t, false, depth + 1)));
        }
        all.into_iter().map(|(p, t, lent, _)| (p, t, lent)).collect()
    }

    /// a place of a type and if it is a whole parameter that is lent already
    fn place(&mut self, fit: impl Fn(&T) -> bool) -> Option<(String, T, bool)> {
        let all: std::vec::Vec<_> = self.places().into_iter().filter(|p| fit(&p.1)).collect();
        if all.is_empty() {
            None
        } else {
            Some(self.g.pick(&all).clone())
        }
    }

    /// a text that starts with its number. most lengths are next to where a String gets another kind of memory
    fn letters(&mut self, kind: &str, n: usize) -> String {
        let long = *self.g.pick(&[0, 1, 5, 14, 15, 16, 16, 17, 23, 24, 25, 32, 40]);
        let mut s = format!("{kind}{n} ");
        while s.len() < long {
            s.push((b'a' + (s.len() % 26) as u8) as char);
        }
        s.truncate(long);
        s
    }

    fn fresh(&mut self, ty: &T) -> std::vec::Vec<Part> {
        self.names += 1;
        let n = self.names;
        let list = |make: &mut Self, start: &str, t: &T, end: &str| {
            let mut parts = vec![text(start)];
            parts.extend(make.fresh(t));
            parts.push(text(", "));
            parts.extend(make.fresh(t));
            parts.push(text(end));
            parts
        };
        let around = |make: &mut Self, start: &str, t: &T, end: &str| {
            let mut parts = vec![text(start)];
            parts.extend(make.value(t, 1));
            parts.push(text(end));
            parts
        };
        match ty {
            Int => vec![text(self.g.int(0..=2).to_string())],
            Bool => vec![text(self.g.bool().to_string())],
            Text => vec![text(format!("String.from(\"{}\")", self.letters("t", n)))],
            View => vec![text(format!("\"{}\"", self.letters("w", n)))],
            Maybe(_) | Map(_) | Named(_) if self.g.bool_with(0.2) => {
                vec![text(if matches!(ty, Maybe(_)) { "None" } else { "Map.new()" })]
            }
            Vec(t) => list(self, "Vec.from([", t, "])"),
            Array(t) => list(self, "[", t, "]"),
            Slice(t) => list(self, "[", t, "][..]"),
            Map(_) | Named(_) => vec![text("Map.new()")],
            Boxed(t) => around(self, "box(", t, ")"),
            Maybe(t) => around(self, "Some(", t, ")"),
            S => {
                let mut parts = around(self, "S { a: ", &Text, ", v: ");
                parts.extend(self.fresh(&of(Vec, Text)));
                parts.push(text(", r: "));
                parts.extend(self.fresh(&of(Array, Text)));
                parts.push(text(", b: "));
                parts.extend(self.fresh(&of(Boxed, Text)));
                parts.push(text(" }"));
                parts
            }
            Mixed => {
                let (on, k) = (self.g.bool(), self.g.int(0..=255));
                let mut parts = around(self, &format!("Mixed {{ on: {on}, n: {n}, k: {k}, t: "), &Text, ", o: ");
                parts.extend(self.fresh(&of(Maybe, Text)));
                parts.push(text(", w: "));
                parts.extend(self.fresh(&of(Maybe, Bool)));
                parts.push(text(", l: "));
                parts.extend(self.fresh(&of(Maybe, of(Vec, Text))));
                parts.push(text(format!(", h: {} }}", self.g.int(0..=65535))));
                parts
            }
            E if self.g.bool() => around(self, "E.A(", &Text, ")"),
            E => around(self, "E.B(", &of(Vec, Text), ")"),
            Tree => {
                let mut parts = around(self, "Tree { v: ", &Text, ", kids: ");
                parts.push(text(if self.g.bool() {
                    "Vec.new() }".to_string()
                } else {
                    format!("Vec.from([Tree {{ v: String.from(\"kid {n} on the heap\"), kids: Vec.new() }}]) }}")
                }));
                parts
            }
        }
    }

    fn value(&mut self, ty: &T, depth: usize) -> std::vec::Vec<Part> {
        self.inside += 1;
        let parts = self.any_value(ty, depth);
        self.inside -= 1;
        parts
    }

    fn any_value(&mut self, ty: &T, depth: usize) -> std::vec::Vec<Part> {
        if depth > 0 && self.inside < 6 {
            match self.g.int(0..=11) {
                0..=3 => {
                    if let Some((p, ..)) = self.place(|t| t == ty) {
                        return vec![text(p)];
                    }
                }
                4 | 5 => {
                    if let Some(call) = self.call(Some(ty)) {
                        return call;
                    }
                }
                6 => {
                    let mut parts = vec![text(if self.g.bool() { "same(" } else { "(if len(\"ab\") > 1 { " })];
                    let same = matches!(&parts[0], Part::Text(s) if s == "same(");
                    parts.extend(self.value(ty, depth - 1));
                    if !same {
                        parts.push(text(" } else { "));
                        parts.extend(self.value(ty, depth - 1));
                    }
                    parts.push(text(if same { ")" } else { " })" }));
                    return parts;
                }
                7 | 8 => match ty {
                    Slice(t) => {
                        let whole = t.clone();
                        if let Some((p, ..)) = self.place(|t| *t == Array(whole.clone()) || *t == Slice(whole.clone()))
                        {
                            return vec![text(format!("{p}{}", self.g.pick(&["[..]", "[1..]", "[..][..1]"])))];
                        }
                    }
                    View => {
                        if let Some((p, ..)) = self.place(|t| *t == Text) {
                            return vec![text(if self.g.bool() { p } else { format!("first({p})") })];
                        }
                    }
                    Text | Map(_) | Named(_) | Vec(_) => {
                        if let Some((p, ..)) = self.place(|t| t == ty) {
                            return vec![text(format!("{p}.clone()"))];
                        }
                    }
                    Maybe(t) => {
                        let item = t.clone();
                        if let Some((p, ..)) = self.place(|t| *t == Vec(item.clone())) {
                            return vec![text(format!("{p}.pop()"))];
                        }
                    }
                    _ => {}
                },
                9 => {
                    let item = Box::new(ty.clone());
                    if let Some((p, t, _)) = self.place(|t| *t == Vec(item.clone()) || *t == Maybe(item.clone())) {
                        return vec![text(if matches!(t, Vec(_)) {
                            format!("{p}.remove(0)")
                        } else {
                            format!("{p}.unwrap()")
                        })];
                    }
                }
                _ => {}
            }
        }
        self.fresh(ty)
    }

    fn value_kid(&mut self, ty: &T) -> Part {
        let parts = self.value(ty, 2);
        Part::Kid(Node { ty: None, parts })
    }

    fn argument(&mut self, ty: &T, how: &str) -> std::vec::Vec<Part> {
        if how.is_empty() {
            return self.value(ty, 2);
        }
        match self.place(|t| t == ty) {
            Some((p, _, true)) => vec![text(p)],
            Some((p, ..)) => vec![text(format!("{how}{p}"))],
            None => {
                let mut parts = vec![text(how)];
                parts.extend(self.fresh(ty));
                parts
            }
        }
    }

    fn call(&mut self, result: Option<&T>) -> Option<std::vec::Vec<Part>> {
        let fit: std::vec::Vec<Func> =
            self.funcs.iter().filter(|f| result.is_none() || f.result.as_ref() == result).cloned().collect();
        if fit.is_empty() {
            return None;
        }
        let f = self.g.pick(&fit).clone();
        let mut parts = vec![];
        if f.method {
            let (p, ..) = self.place(|t| *t == S)?;
            parts.push(text(format!("{p}.")));
        }
        parts.push(text(format!("{}(", f.name)));
        for (i, (ty, how)) in f.params.iter().enumerate() {
            if i > 0 {
                parts.push(text(", "));
            }
            parts.extend(self.argument(ty, how));
        }
        parts.push(text(")"));
        Some(parts)
    }

    fn block(&mut self, depth: usize, vars: &[(&str, T, bool)]) -> Part {
        let known = self.vars.len();
        self.vars.extend(vars.iter().map(|(name, ty, lent)| Var {
            name: name.to_string(),
            ty: ty.clone(),
            lent: *lent,
        }));
        let mut nodes: std::vec::Vec<Node> =
            vars.iter().filter(|_| self.g.bool()).map(|(name, ..)| show(name)).collect();
        nodes.extend((0..self.g.int(1..=3)).map(|_| self.stmt(depth)).collect::<std::vec::Vec<_>>());
        nodes.extend(vars.iter().map(|(name, ..)| show(name)));
        self.vars.truncate(known);
        Part::Block(nodes)
    }

    fn declare(&mut self) -> Node {
        let ty = self.any();
        let value = self.value_kid(&ty);
        let name = self.name("v");
        self.vars.push(Var { name: name.clone(), ty: ty.clone(), lent: false });
        stmt(vec![text(format!("mut {name}: {} = ", ty.name())), value, text(";")])
    }

    fn stmt(&mut self, depth: usize) -> Node {
        let kind = self.g.int(0..=30);
        match kind {
            0..=3 => self.declare(),
            4 | 5 => {
                let places = self.places();
                let p = self.g.pick(&places).0.clone();
                show(&p)
            }
            6..=8 => {
                let places = self.places();
                let (p, ty, lent) = self.g.pick(&places).clone();
                let value = self.value_kid(&ty);
                stmt(vec![text(format!("{}{p} = ", if lent { "*" } else { "" })), value, text(";")])
            }
            9..=12 => self.change(),
            13 | 14 => match self.call(None) {
                Some(mut parts) => {
                    if self.g.bool_with(0.15) {
                        parts.insert(0, text("defer "));
                    }
                    parts.push(text(";"));
                    stmt(parts)
                }
                None => self.declare(),
            },
            15..=18 if depth > 0 => {
                let Some((p, ty, _)) = self.place(|t| matches!(t, Vec(_) | Array(_) | Slice(_))) else {
                    return self.declare();
                };
                let (Vec(item) | Array(item) | Slice(item)) = ty.clone() else { unreachable!() };
                let x = self.name("x");
                let body = self.block(depth - 1, &[(&x, *item, true)]);
                let part = if matches!(ty, Vec(_)) { "" } else { *self.g.pick(&["", "[..]", "[0..][..]"]) };
                stmt(vec![text(format!("for {x} in {p}{part} {{")), body, text("}")])
            }
            19 if depth > 0 => {
                let i = self.name("n");
                let body = self.block(depth - 1, &[(&i, Int, false)]);
                stmt(vec![text(format!("for {i} in 0..2 {{")), body, text("}")])
            }
            20 | 21 if depth > 0 => {
                let Some((p, ty, _)) = self.place(|t| matches!(t, Maybe(_) | E)) else { return self.declare() };
                let lend = if self.g.bool() { "&" } else { "" };
                let x = self.name("x");
                if let Maybe(item) = ty {
                    let body = self.block(depth - 1, &[(&x, *item, lend == "&")]);
                    return stmt(vec![text(format!("if let Some({x}) = {lend}{p} {{")), body, text("}")]);
                }
                let y = self.name("x");
                let a = self.block(depth - 1, &[(&x, Text, lend == "&")]);
                let b = self.block(depth - 1, &[(&y, of(Vec, Text), lend == "&")]);
                stmt(vec![
                    text(format!("match {lend}{p} {{ E.A({x}) => {{")),
                    a,
                    text(format!("}} E.B({y}) => {{")),
                    b,
                    text("} _ => {} }"),
                ])
            }
            22 if depth > 0 => {
                let i = self.name("n");
                let body = self.block(depth - 1, &[(&i, Int, false)]);
                stmt(vec![text(format!("twice(func({i}: int) {{")), body, text("});")])
            }
            23 | 24 if depth > 0 => {
                let places = self.places();
                let (p, ty, lent) = self.g.pick(&places).clone();
                let (call, how) = *self.g.pick(&[("with", "&"), ("change", "&mut ")]);
                let x = self.name("x");
                let body = self.block(depth - 1, &[(&x, ty.clone(), true)]);
                let given = if lent { p } else { format!("{how}{p}") };
                stmt(vec![text(format!("{call}({given}, func({x}: {how}{}) {{", ty.name())), body, text("});")])
            }
            25 if depth > 0 => {
                let (a, b) = (self.block(depth - 1, &[]), self.block(depth - 1, &[]));
                stmt(vec![
                    text(format!("if len(\"ab\") > {} {{", self.g.int(1..=2))),
                    a,
                    text("} else {"),
                    b,
                    text("}"),
                ])
            }
            26 if depth > 0 && self.fails => {
                let Part::Block(mut nodes) = self.block(depth - 1, &[]) else { unreachable!() };
                nodes.push(stmt(vec![text(format!("if len(\"ab\") > {} {{ return Err(1); }}", self.g.int(1..=2)))]));
                stmt(vec![text("undo {"), Part::Block(nodes), text("}")])
            }
            27 => match self.result.clone() {
                Some(ty) if !self.fails => {
                    let value = self.value_kid(&ty);
                    stmt(vec![text("if len(\"ab\") > 2 { return "), value, text("; }")])
                }
                _ => self.change(),
            },
            28 | 29 if depth > 0 => {
                let Some((p, ty, _)) = self.place(|t| matches!(t, Map(_) | Named(_))) else { return self.declare() };
                let (key, item) = match ty {
                    Map(item) => (Int, *item),
                    Named(item) => (Text, *item),
                    _ => unreachable!(),
                };
                let (k, x) = (self.name("k"), self.name("x"));
                let body = self.block(depth - 1, &[(&k, key, true), (&x, item, true)]);
                let how = if self.g.bool_with(0.3) { "mut " } else { "" };
                stmt(vec![text(format!("for {k}, {how}{x} in {p} {{")), body, text("}")])
            }
            // values that are made in one thread and let go in another
            30 => {
                let ty = self.any();
                let name = self.name("v");
                let value = self.value_kid(&ty);
                let i = self.name("n");
                let of_all = of(Vec, ty.clone());
                self.vars.push(Var { name: name.clone(), ty: of_all, lent: false });
                stmt(vec![
                    text(format!("mut {name}: Vec[{0}] = thread.map(3, func({i}: int) -> {0} {{ return ", ty.name())),
                    value,
                    text("; });"),
                ])
            }
            _ => self.change(),
        }
    }

    /// changes what a collection holds
    fn change(&mut self) -> Node {
        let Some((p, ty, _)) = self.place(|t| matches!(t, Vec(_) | Map(_) | Named(_) | Text)) else { return self.declare() };
        match ty {
            Vec(item) => {
                let item = self.value_kid(&item);
                match self.g.int(0..=5) {
                    0 | 1 => stmt(vec![text(format!("{p}.push(")), item, text(");")]),
                    2 => stmt(vec![text(format!("{p}.insert(0, ")), item, text(");")]),
                    3 => stmt(vec![text(format!("{p}.clear();"))]),
                    4 => stmt(vec![text(format!("{p}.swap(0, 1);"))]),
                    _ => stmt(vec![text(format!("{p}.remove(0);"))]),
                }
            }
            Map(item) => {
                let item = self.value_kid(&item);
                match self.g.int(0..=3) {
                    0 => stmt(vec![text(format!("{p}.remove({});", self.g.int(-1..=2)))]),
                    1 => stmt(vec![text(format!("{p}.clear();"))]),
                    2 => stmt(vec![text(format!("{p}.insert({}, ", self.g.int(-3..=40))), item, text(");")]),
                    _ => stmt(vec![text(format!("{p}.insert(1, ")), item, text(");")]),
                }
            }
            Named(item) => {
                let item = self.value_kid(&item);
                let key = self.names % 7;
                let key = if self.g.bool() { "one".to_string() } else { self.letters("key", key) };
                match self.g.int(0..=4) {
                    0 => stmt(vec![text(format!("{p}.remove(\"{key}\");"))]),
                    1 => stmt(vec![text(format!("{p}.clear();"))]),
                    _ => stmt(vec![text(format!("{p}.insert(String.from(\"{key}\"), ")), item, text(");")]),
                }
            }
            _ => {
                let view = self.value_kid(&View);
                stmt(vec![text(format!("{p}.push(")), view, text(");")])
            }
        }
    }

    fn func(&mut self) -> Node {
        let globals = self.vars.len();
        let method = self.g.bool_with(0.3);
        let name = self.name("call");
        let mut params = vec![];
        let mut list = vec![];
        if method {
            list.push(self.g.pick(&["&self", "mut self", "mut self", "self"]).to_string());
            self.vars.push(Var { name: "self".into(), ty: S, lent: false });
        }
        for _ in 0..self.g.int(1..=3) {
            let ty = self.any();
            let how =
                if matches!(ty, View | Slice(_) | Int) { "" } else { *self.g.pick(&["", "&", "&", "&mut ", "&mut "]) };
            let param = self.name("p");
            list.push(format!("{param}: {how}{}", ty.name()));
            self.vars.push(Var { name: param, ty: ty.clone(), lent: !how.is_empty() });
            params.push((ty, how));
        }
        self.fails = self.g.bool_with(0.25);
        let result = if self.fails { Int } else { self.any() };
        self.result = Some(result.clone());
        let mut body: std::vec::Vec<Node> = (0..self.g.int(1..=4)).map(|_| self.stmt(2)).collect();
        let shown: std::vec::Vec<Node> = self.vars[globals..].iter().map(|v| show(&v.name)).collect();
        body.extend(shown);
        let (returns, back) = if self.fails {
            ("Result[int, int]".to_string(), stmt(vec![text("return Ok(1);")]))
        } else {
            let value = self.value_kid(&result);
            (result.name(), stmt(vec![text("return "), value, text(";")]))
        };
        body.push(back);
        self.vars.truncate(globals);
        let (start, end) = if method { ("impl S { ", "} }") } else { ("", "}") };
        self.funcs.push(Func {
            name: name.clone(),
            method,
            params,
            result: if self.fails { None } else { Some(result) },
        });
        self.fails = false;
        stmt(vec![
            text(format!("{start}func {name}({}) -> {returns} {{", list.join(", "))),
            Part::Block(body),
            text(end),
        ])
    }

    fn undone(&mut self) -> Node {
        let mut top = vec![stmt(vec![text(PRELUDE)])];
        let declare = |make: &mut Self, ty: T, kind: &str| {
            let name = make.name(kind);
            let mut parts = vec![text(format!("mut {name}: {} = ", ty.name()))];
            parts.extend(make.fresh(&ty));
            parts.push(text(";"));
            (Var { name, ty, lent: false }, stmt(parts))
        };
        let owned = |make: &mut Self| loop {
            let ty = make.any();
            if !matches!(ty, View | Slice(_)) {
                break ty;
            }
        };
        let mut shown = vec![];
        for _ in 0..self.g.int(1..=2) {
            let ty = owned(self);
            let (var, node) = declare(self, ty, "G");
            top.push(node);
            shown.push(var.clone());
            self.vars.push(var);
        }
        for _ in 0..self.g.int(0..=2) {
            top.push(self.func());
        }
        let globals = self.vars.len();
        let (mut body, mut params, mut args) = (vec![], vec![], vec![]);
        for _ in 0..self.g.int(1..=3) {
            let ty = owned(self);
            let (var, node) = declare(self, ty.clone(), "v");
            body.push(node);
            if let Map(item) | Named(item) = &ty {
                let key = if matches!(ty, Map(_)) { "1" } else { "String.from(\"one\")" };
                let mut parts = vec![text(format!("{}.insert({key}, ", var.name))];
                parts.extend(self.fresh(item));
                parts.push(text(");"));
                body.push(stmt(parts));
            }
            args.push(format!("&mut {}", var.name));
            shown.push(var);
            let param = self.name("p");
            params.push(format!("{param}: &mut {}", ty.name()));
            self.vars.push(Var { name: param, ty, lent: true });
        }
        self.fails = true;
        let mut inside: std::vec::Vec<Node> = (0..self.g.int(2..=6)).map(|_| self.stmt(2)).collect();
        self.fails = false;
        self.vars.truncate(globals);
        inside.push(stmt(vec![text("if len(\"ab\") > 1 { return Err(1); }")]));
        top.push(stmt(vec![
            text(format!("func tried({}) -> Result[int, int] {{", params.join(", "))),
            Part::Block(vec![
                stmt(vec![text("undo {"), Part::Block(inside), text("}")]),
                stmt(vec![text("return Ok(1);")]),
            ]),
            text("}"),
        ]));
        let show = |when: &str| {
            let all = shown.iter().map(|v| stmt(vec![text(format!("print(\"{when} {0}\", {0});", v.name))]));
            all.collect::<std::vec::Vec<_>>()
        };
        body.extend(show("before"));
        body.push(stmt(vec![text(format!("if tried({}).is_err() {{ print(\"undone\"); }}", args.join(", ")))]));
        body.extend(show("after"));
        top.push(stmt(vec![text("func main() {"), Part::Block(body), text("}")]));
        stmt(vec![Part::Block(top)])
    }

    fn program(&mut self) -> Node {
        let mut top = vec![stmt(vec![text(PRELUDE)])];
        for _ in 0..self.g.int(1..=2) {
            let (ty, name) = (self.any(), self.name("G"));
            let mut parts = vec![text(format!("mut {name}: {} = ", ty.name()))];
            parts.extend(self.fresh(&ty));
            parts.push(text(";"));
            top.push(stmt(parts));
            self.vars.push(Var { name, ty, lent: false });
        }
        for _ in 0..self.g.int(1..=3) {
            top.push(self.func());
        }
        self.result = None;
        let mut body: std::vec::Vec<Node> = (0..self.g.int(2..=4)).map(|_| self.declare()).collect();
        for v in self.vars.clone() {
            if let Map(item) | Named(item) = &v.ty {
                let key = if matches!(v.ty, Map(_)) { "1" } else { "String.from(\"one\")" };
                let mut parts = vec![text(format!("{}.insert({key}, ", v.name))];
                parts.extend(self.fresh(item));
                parts.push(text(");"));
                body.push(stmt(parts));
            }
        }
        body.extend((0..self.g.int(3..=8)).map(|_| self.stmt(3)).collect::<std::vec::Vec<_>>());
        body.extend(self.vars.iter().map(|v| show(&v.name)));
        top.push(stmt(vec![text("func main() {"), Part::Block(body), text("}")]));
        stmt(vec![Part::Block(top)])
    }
}

fn show(place: &str) -> Node {
    stmt(vec![text(format!("print({place});"))])
}
