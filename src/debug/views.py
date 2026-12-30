# shows the values of a nili program the way print does, in gdb and in lldb. nili debug loads it by itself. for an editor or
# a debugger of your own: nili debug --views > views.py, then "source views.py" in gdb or "command script import views.py" in lldb
import struct

ITEMS = 100
LETTERS = 2000
DEPTH = 8
# how many more letters the value being shown may take, a tree of vecs would go on for ever
left = 0


def whole(v):
    global left
    left = 2 * LETTERS
    return show(v)


class Unreadable(Exception):
    pass


def quoted(text, mark):
    out = mark
    for c in text:
        if c in (mark, "\\"):
            out += "\\" + c
        elif c in "\n\r\t\0":
            out += {"\n": "\\n", "\r": "\\r", "\t": "\\t", "\0": "\\0"}[c]
        else:
            out += c
    return out + mark


def is_named(name, *starts):
    return name is not None and name.startswith(starts)


# whether a type is one of those with a name that no struct of the program can have
def is_ours(name):
    return name in ("String", "str") or is_named(name, "Vec[", "[]", "Map[", "Box[", "&", "func(", "extern func(")


def show(v, depth=0):
    global left
    if left < 0:
        return "..."
    before = left
    try:
        out = show_any(v, depth)
    except Unreadable:
        out = "<cannot be read>"
    left = min(left, before - len(out))
    return out


def show_any(v, depth):
    name = v.name()
    if depth > DEPTH:
        return "..."
    if name in ("String", "str"):
        n = v.field("len").number()
        if n < 0 or n > 1 << 40:
            return "<nothing yet>"
        most = min(n, LETTERS if depth == 0 else LETTERS // 10)
        text = v.field("ptr").memory(most) if n > 0 else b""
        return quoted(text.decode("utf-8", "replace"), '"') + ("..." if n > most else "")
    if is_named(name, "Vec[", "[]"):
        n = v.field("len").number()
        if n < 0 or n > 1 << 40:
            return "<nothing yet>"
        at = v.field("ptr")
        return listed(first(at, n, depth), n, "[", "]")
    if is_named(name, "Map["):
        return show_map(v, depth)
    if is_named(name, "Box[", "&"):
        return show(v.item(0), depth) if v.number() != 0 else "<moved>"
    if is_named(name, "func(", "extern func("):
        return v.code_name(v.number()) if v.number() != 0 else "<nothing yet>"
    kind = v.kind()
    if kind == "array":
        n = v.count()
        return listed(first(v, n, depth), n, "[", "]")
    if kind == "struct":
        fields = v.fields()
        if len(fields) > 0 and fields[0] == "tag" and v.field("tag").kind() == "enum":
            variant = v.field("tag").variant()
            inside = [show(v.field(f), depth + 1) for f in fields[1:] if f.startswith(variant + ".")]
            return variant + ("(" + ", ".join(inside) + ")" if inside else "")
        if is_named(name, "("):
            return "(" + ", ".join(show(v.field(f), depth + 1) for f in fields) + ")"
        inside = ", ".join(f + ": " + show(v.field(f), depth + 1) for f in fields)
        return (name or "") + (" { " + inside + " }" if inside else " {}")
    if kind == "char":
        n = v.number() & 0xFFFFFFFF
        return quoted(chr(n), "'") if n < 0x110000 else "<nothing yet>"
    if kind == "bool":
        return "true" if v.number() & 1 else "false"
    if kind == "float":
        return v.float()
    if kind == "pointer":
        return hex(v.number())
    return str(v.number())


def first(at, count, depth):
    out = []
    while len(out) < min(count, ITEMS) and left >= 0:
        out.append(show(at.item(len(out)), depth + 1))
    return out


def listed(shown, count, start, end):
    if count > len(shown):
        shown.append("... %d in all" % count)
    return start + ", ".join(shown) + end


def show_map(v, depth):
    cap = v.field("cap").number()
    n = v.field("len").number()
    if n < 0 or cap < 0 or cap > 1 << 40:
        return "<nothing yet>"
    if n == 0:
        return "{}"
    at = v.field("ptr")
    fields = at.item(0).fields()
    bare = "used" not in fields
    # the place of the key 0 comes after the last entry
    zero = at.item(cap).word() if bare else -1
    out = []
    for i in range(cap):
        entry = at.item(i)
        if (entry.word() == 0 and i != zero) if bare else entry.field("used").number() == 0:
            continue
        out.append(show(entry.field("key"), depth + 1) + ": " + show(entry.field("value"), depth + 1))
        if len(out) == min(n, ITEMS) or left < 0:
            break
    return listed(out, n, "{", "}")


def shortest(bits, size):
    if size == 4:
        x = struct.unpack("<f", bits)[0]
        for digits in range(1, 10):
            text = "%.*g" % (digits, x)
            if struct.pack("<f", float(text)) == bits:
                return repr(float(text))
        return repr(x)
    return repr(struct.unpack("<d", bits)[0])


def function_name(name):
    return name[5:] if name.startswith("nili.") else name


try:
    import gdb
except ImportError:
    gdb = None

if gdb is not None:

    class Gdb:
        def __init__(self, v):
            self.v = v
            self.t = v.type.strip_typedefs()

        def guard(self, work):
            try:
                return work()
            except (gdb.error, gdb.MemoryError, OverflowError) as e:
                raise Unreadable(str(e))

        def name(self):
            return self.v.type.name

        def kind(self):
            c = self.t.code
            if c == gdb.TYPE_CODE_STRUCT:
                return "struct"
            if c == gdb.TYPE_CODE_ARRAY:
                return "array"
            if c == gdb.TYPE_CODE_ENUM:
                return "enum"
            if c == gdb.TYPE_CODE_PTR:
                return "pointer"
            if c == gdb.TYPE_CODE_FLT:
                return "float"
            if c == gdb.TYPE_CODE_BOOL:
                return "bool"
            return "char" if self.t.name == "char" and self.t.sizeof == 4 else "int"

        def fields(self):
            return [f.name for f in self.t.fields()]

        def field(self, name):
            for f in self.t.fields():
                if f.name == name:
                    return Gdb(self.guard(lambda: self.v[f]))
            raise Unreadable(name)

        def number(self):
            return self.guard(lambda: int(self.v.cast(self.t)))

        def float(self):
            return shortest(self.guard(lambda: bytes(self.v.bytes)), self.t.sizeof)

        def variant(self):
            n = self.number() & ((1 << self.t.sizeof * 8) - 1)
            main = "?"
            for f in self.t.fields():
                value = f.enumval & ((1 << self.t.sizeof * 8) - 1)
                if value == n:
                    return f.name
                if value == NEVER.get(self.t.sizeof):
                    main = f.name
            return main

        def item(self, i):
            return Gdb(self.guard(lambda: self.v[i] if self.t.code == gdb.TYPE_CODE_ARRAY else (self.v.cast(self.t) + i).dereference()))

        def count(self):
            low, high = self.t.range()
            return high - low + 1

        def word(self):
            t = gdb.lookup_type("long long")
            return self.guard(lambda: int(self.v.address.cast(t.pointer()).dereference()))

        def memory(self, n):
            return self.guard(lambda: bytes(gdb.selected_inferior().read_memory(int(self.v), n)))

        def code_name(self, at):
            block = self.guard(lambda: gdb.block_for_pc(at))
            while block is not None and block.function is None:
                block = block.superblock
            return function_name(block.function.name) if block is not None else hex(at)

    class Printer:
        def __init__(self, v):
            self.v = v

        def to_string(self):
            return whole(Gdb(self.v))

    def pick(v):
        t = v.type
        name = t.name
        real = t.strip_typedefs()
        if is_ours(name) or (real.code == gdb.TYPE_CODE_INT and real.name == "char" and real.sizeof == 4) or \
           (real.code == gdb.TYPE_CODE_CHAR and real.sizeof == 4):
            return Printer(v)
        if real.code == gdb.TYPE_CODE_ARRAY or (real.code == gdb.TYPE_CODE_STRUCT and name is not None and not name.startswith("entry of ")):
            return Printer(v)
        return None

    # a program has c libraries in it too, their structs are left as gdb shows them
    def pick_ours(v):
        try:
            symtab = gdb.selected_frame().find_sal().symtab
            if symtab is None or not symtab.filename.endswith(".nili"):
                return None
        except gdb.error:
            pass
        return pick(v)

    if pick_ours.__name__ not in [getattr(p, "__name__", "") for p in gdb.pretty_printers]:
        gdb.pretty_printers.insert(0, pick_ours)

# what an enum without a tag of its own has as the number of the variant that is told by none, by the size of the tag
NEVER = {8: 1 << 63, 4: (1 << 32) - 2, 2: (1 << 16) - 2, 1: (1 << 8) - 2}

if gdb is None:
    import lldb

    class Lldb:
        def __init__(self, v):
            self.v = v.GetNonSyntheticValue()
            self.t = self.v.GetType().GetCanonicalType()

        def name(self):
            return self.v.GetType().GetName()

        def kind(self):
            c = self.t.GetTypeClass()
            if c == lldb.eTypeClassStruct:
                return "struct"
            if c == lldb.eTypeClassArray:
                return "array"
            if c == lldb.eTypeClassEnumeration:
                return "enum"
            if c == lldb.eTypeClassPointer:
                return "pointer"
            b = self.t.GetBasicType()
            if b in (lldb.eBasicTypeFloat, lldb.eBasicTypeDouble):
                return "float"
            if b == lldb.eBasicTypeBool:
                return "bool"
            return "char" if b == lldb.eBasicTypeChar32 else "int"

        def fields(self):
            return [self.t.GetFieldAtIndex(i).GetName() for i in range(self.t.GetNumberOfFields())]

        def field(self, name):
            for i in range(self.t.GetNumberOfFields()):
                if self.t.GetFieldAtIndex(i).GetName() == name:
                    return Lldb(self.v.GetChildAtIndex(i))
            raise Unreadable(name)

        def bits(self):
            error = lldb.SBError()
            data = self.v.GetData()
            out = data.ReadRawData(error, 0, self.t.GetByteSize())
            if error.Fail() or out is None:
                raise Unreadable(error.GetCString())
            return out

        def number(self):
            signed = self.kind() not in ("pointer", "char") and not self.is_unsigned()
            return int.from_bytes(self.bits(), "little", signed=signed)

        def is_unsigned(self):
            return bool(self.t.GetTypeFlags() & lldb.eTypeIsInteger) and not self.t.GetTypeFlags() & lldb.eTypeIsSigned

        def float(self):
            return shortest(self.bits(), self.t.GetByteSize())

        def variant(self):
            size = self.t.GetByteSize()
            n = int.from_bytes(self.bits(), "little")
            main = "?"
            members = self.t.GetEnumMembers()
            for i in range(members.GetSize()):
                m = members.GetTypeEnumMemberAtIndex(i)
                value = m.GetValueAsUnsigned() & ((1 << size * 8) - 1)
                if value == n:
                    return m.GetName()
                if value == NEVER.get(size):
                    main = m.GetName()
            return main

        def item(self, i):
            if self.t.IsPointerType():
                # what it points at keeps its name that way
                t = self.v.GetType()
                while t.GetTypeClass() == lldb.eTypeClassTypedef:
                    t = t.GetTypedefedType()
                t = t.GetPointeeType()
                made = self.v.CreateValueFromAddress("item", self.number() + i * t.GetByteSize(), t)
            else:
                made = self.v.GetChildAtIndex(i)
            if not made.IsValid() or made.GetError().Fail():
                raise Unreadable("")
            return Lldb(made)

        def count(self):
            return self.v.GetNumChildren()

        def word(self):
            return int.from_bytes(self.read(self.v.GetLoadAddress(), 8), "little", signed=True)

        def memory(self, n):
            return self.read(self.number(), n)

        def read(self, at, n):
            error = lldb.SBError()
            out = self.v.GetProcess().ReadMemory(at, n, error)
            if error.Fail() or out is None:
                raise Unreadable(error.GetCString())
            return out

        def code_name(self, at):
            found = self.v.GetTarget().ResolveLoadAddress(at)
            for named in (found.GetFunction(), found.GetSymbol()):
                if named.IsValid():
                    return function_name(named.GetName())
            return hex(at)

    def summary(v, unused):
        return whole(Lldb(v))

    # whether a type is one of the program's, by its name or as a struct, an array or a letter in a nili file
    def is_shown(t, unused):
        real = t.GetCanonicalType()
        return is_ours(t.GetName()) or real.GetTypeClass() == lldb.eTypeClassArray or real.GetBasicType() == lldb.eBasicTypeChar32 or \
            (real.GetTypeClass() == lldb.eTypeClassStruct and not t.GetName().startswith(("std::", "__")))

    def __lldb_init_module(debugger, unused):
        way = "-F %s.summary" % __name__
        done = lldb.SBCommandReturnObject()
        debugger.GetCommandInterpreter().HandleCommand("type summary add -w nili %s --recognizer-function %s.is_shown" % (way, __name__), done)
        if not done.Succeeded():
            # before lldb 17 there are only patterns, and there a struct has to begin with a capital letter
            for names in ("^(String|str|char32_t)$", r"^((Vec|Map|Box)\\[|\\[\\]|&|func|extern func|\\().*", "^[A-Z][A-Za-z0-9_]*(\\\\[.*)?$"):
                debugger.HandleCommand('type summary add -w nili %s -x "%s"' % (way, names))
        debugger.HandleCommand("type category enable nili")
