#!/usr/bin/env python3
"""Writes native/guest/raven-xaml/xaml_types.h: what XAML markup needs to know of Windows.UI.Xaml's types, from the same pinned Microsoft
Windows metadata that scripts/generate-xaml-tables.py reads (windows-rs, metadata/winrt/*.rdl, MIT OR Apache-2.0, used under MIT).

For each class named in native/guest/raven-xaml/types.txt, and each class it derives from, the header gives:
- its full name, its base class and its content property (Windows.UI.Xaml.Markup.ContentPropertyAttribute);
- whether markup may create it: it is activatable, or composable with a public factory;
- its members: each dependency property, found as the XxxProperty getter of one of its statics interfaces, with the place of that getter,
  whether it is attached (the statics also have SetXxx), and the type of its value; and each property of its own interfaces that has no
  dependency property, with the places of its getter and setter in that interface, as markup fills a read-only collection through its
  getter.
- for a class that is a collection, and for each member whose value is one, the identifier of the IVector<T> or IMap<K, V> instance it
  holds its items through and the type of the items, so markup can add the items a collection's element or property element holds;
- for a class, its default interface.
The type of a value is written as the metadata names it: a primitive by its name in Windows.UI.Xaml.Interop.TypeName (Double, Int32,
Boolean, String, Object...), anything else by its full name, and an IReference<T> as Windows.Foundation.IReference`1<T>.

Every enumeration a member's value may be gets its names and values, with whether it is a set of flags, for the converters of markup.

With --check, the committed header is compared with what the pinned sources give instead of being written."""
import argparse
import importlib.util
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("xaml_tables", ROOT / "scripts/generate-xaml-tables.py")
tables = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tables)

COMPONENT = ROOT / "native/guest/raven-xaml"
LIST = COMPONENT / "types.txt"
TARGET = COMPONENT / "xaml_types.h"
# The namespaces of the table generator, and those only markup reaches.
NAMESPACES = tables.NAMESPACES + (("Windows.UI.Xaml.Shapes", "ff0c3f690a9122a51ce9b40c640ee2b04a5e0d450b2ab326f79cce67208be049"),)
PRIMITIVES = {"f64": "Double", "f32": "Single", "i32": "Int32", "u32": "UInt32", "i64": "Int64", "u64": "UInt64", "i16": "Int16",
              "u16": "UInt16", "u8": "UInt8", "bool": "Boolean", "char": "Char16", "String": "String", "Object": "Object", "GUID": "Guid"}


def resolve(kind, namespace, instance=False):
    """A type as the metadata writes it in a member, relative to the namespace it is written in, as its full name: a generic instance as
    TypeName names it (IReference`1<Double>), or with instance as the table generator names it (IVector<Windows.UI.Xaml.UIElement>)."""
    kind = kind.strip()
    if match := re.match(r"(.+?)<(.+)>$", kind):
        arguments = ", ".join(resolve(argument, namespace, instance) for argument in tables.split(match[2]))
        if instance:
            return f"{resolve(match[1], namespace)}<{arguments}>"
        return f"{resolve(match[1], namespace)}`{len(tables.split(match[2]))}<{arguments}>"
    if kind in PRIMITIVES:
        return kind if instance else PRIMITIVES[kind]
    parts = kind.split("::")
    path = namespace.split(".")
    while parts and parts[0] == "super":
        parts.pop(0)
        path.pop()
    return ".".join(path + parts)


class Classes:
    """The classes and enumerations of the .rdl files, with what the table generator's model leaves out."""

    def __init__(self):
        self.classes = {}  # full name -> dict(base, interfaces, statics, content, creatable)
        self.enums = {}  # full name -> (flags, [(name, value)])
        self.namespace_of = {}  # interface full name -> its namespace

    def read(self, text):
        path, attributes = [], []
        lines = text.splitlines()
        index = 0
        while index < len(lines):
            line = lines[index].strip()
            index += 1
            if line.startswith("#["):
                attributes.append(line)
                continue
            if match := re.match(r"mod (\w+) \{$", line):
                path.append(match[1])
                attributes = []
                continue
            if line == "}":
                if path:
                    path.pop()
                continue
            if match := re.match(r"(interface|struct|enum|class|delegate|attribute)\s+(?:fn\s+)?(\w+)(?::\s*([\w:]+))?", line):
                kind, name, base = match[1], match[2], match[3]
                body = []
                if line.endswith("{"):
                    depth = 1
                    while depth:
                        inner = lines[index].strip()
                        index += 1
                        depth += inner.count("{") - inner.count("}")
                        if depth:
                            body.append(inner)
                namespace = ".".join(path)
                full_name = f"{namespace}.{name}"
                if kind == "class":
                    statics = [re.search(r"Static\((\w+)", a)[1] for a in attributes if "::Static(" in a]
                    content = next((re.search(r'ContentProperty\(Name = "(\w+)"\)', a)[1] for a in attributes
                                    if "ContentProperty(" in a), None)
                    creatable = any("::Activatable(" in a and "Activatable(I" not in a for a in attributes) or \
                        any(re.search(r"::Composable\(\w+, Public", a) for a in attributes)
                    own = [re.match(r"(\w+),$", entry)[1] for entry in body if re.match(r"(\w+),$", entry)]
                    collection = None
                    for entry in body:
                        if found := re.match(r"([\w:]*(IVector|IMap))<(.+)>,$", entry):
                            collection = (found[2] == "IMap", resolve(f"{found[1]}<{found[3]}>", namespace, True))
                            break
                    self.classes[full_name] = dict(base=resolve(base, namespace) if base else None, collection=collection,
                                                   interfaces=[f"{namespace}.{i}" for i in own],
                                                   statics=[f"{namespace}.{s}" for s in statics], content=content, creatable=creatable)
                elif kind == "enum":
                    values = [(m[1], int(m[2], 0)) for m in (re.match(r"(\w+) = (-?\w+),$", entry) for entry in body) if m]
                    self.enums[full_name] = ("#[flags]" in attributes, values)
                elif kind == "interface":
                    self.namespace_of[full_name] = namespace
                attributes = []
                continue
            attributes = []


def members(model, classes, name):
    """The members of one class, without those of its bases: (name, type, statics, identifier place, attached, face, getter, setter)."""
    info = classes.classes[name]
    found, seen = [], {}
    instance = {}  # property name -> (type, interface, getter place, setter place)
    for interface in info["interfaces"]:
        if interface not in model.interfaces:
            continue
        namespace = classes.namespace_of[interface]
        _, methods = model.methods(interface)
        places = {method: place for place, (method, _) in enumerate(methods, 6)}
        for line in model.interfaces[interface][1]:
            if match := re.match(r"(\w+): (.+);$", line):
                instance.setdefault(match[1], (resolve(match[2], namespace), interface, places["get_" + match[1]],
                                               places.get("put_" + match[1], 0)))
    for statics in info["statics"]:
        if statics not in model.interfaces:
            continue
        namespace = classes.namespace_of[statics]
        _, methods = model.methods(statics)
        places = {method: place for place, (method, _) in enumerate(methods, 6)}
        body = model.interfaces[statics][1]
        getters = {m[1]: resolve(m[2], namespace) for m in (re.match(r"fn Get(\w+)\(&self, [^)]*\) -> (.+);$", line) for line in body) if m}
        for line in body:
            match = re.match(r"(\w+)Property: [\w:]*DependencyProperty;$", line)
            if not match or match[1] in seen:
                continue
            property_name = match[1]
            attached = "Set" + property_name in places
            kind = getters.get(property_name) if attached else instance.get(property_name, (None,))[0]
            if kind is None:
                continue
            seen[property_name] = True
            found.append((property_name, kind, statics, places["get_" + property_name + "Property"], attached, None, 0, 0))
    for property_name, (kind, interface, getter, setter) in instance.items():
        if property_name not in seen:
            found.append((property_name, kind, None, 0, False, interface, getter, setter))
    return found


def items(model, classes, kind):
    """The identifier of the IVector<T> or IMap<K, V> instance a class of that name holds its items through, whether it is a map, and the
    type of its items (T, or V of a map), or None for an Object."""
    if match := re.match(r"Windows\.Foundation\.Collections\.(IVector|IMap)`\d<(.+)>$", kind):
        back = {name: short for short, name in PRIMITIVES.items()}
        arguments = ", ".join(back.get(a.strip(), a.strip()) for a in tables.split(match[2]))
        _, guid, _, _ = tables.instance(model, f"Windows.Foundation.Collections.{match[1]}<{arguments}>")
        return tables.iid(guid), match[1] == "IMap", item_type(tables.split(match[2])[-1].strip())
    info = classes.classes.get(kind)
    while info and not info["collection"] and info["base"] in classes.classes:
        info = classes.classes[info["base"]]
    if not info or not info["collection"]:
        return None, False, None
    is_map, name = info["collection"]
    _, guid, _, _ = tables.instance(model, name)
    return tables.iid(guid), is_map, item_type(tables.generic_parts(name)[1][-1])


def item_type(name):
    name = name.strip()
    return None if name in ("Object", "String") or name in PRIMITIVES else name


def c_string(text):
    return f'L"{text}"' if text is not None else "NULL"


def render(model, classes, names):
    order = []

    def include(name):
        if name in order:
            return
        if name not in classes.classes:
            raise RuntimeError(f"{name} is not a class of the metadata read")
        base = classes.classes[name]["base"]
        if base and base in classes.classes:
            include(base)
        order.append(name)

    for name in names:
        include(name)
    faces, rows, enums = [], [], []
    class_rows = []
    for name in order:
        info = classes.classes[name]
        own = members(model, classes, name)
        first = len(rows)
        for property_name, kind, statics, identifier, attached, face, getter, setter in own:
            for interface in (statics, face):
                if interface and interface not in faces:
                    faces.append(interface)
            rows.append((property_name, kind, statics, identifier, attached, face, getter, setter))
            bare = re.sub(r"^Windows\.Foundation\.IReference`1<(.+)>$", r"\1", kind)
            if bare in classes.enums and bare not in enums:
                enums.append(bare)
        base = info["base"]
        class_rows.append((name, order.index(base) if base in order else -1, info["content"], info["creatable"], first, len(rows) - first))
    out = ["/* SPDX-License-Identifier: MIT\n * See LICENSES/MIT.txt.\n */\n",
           f"/* Generated by scripts/generate-xaml-types.py from windows-rs {tables.REVISION} (Microsoft's Windows metadata, MIT): do not edit."
           " */\n/* The types markup knows, their members and the enumerations their values may be (see the script). */\n",
           "#ifndef RAVEN_XAML_TYPES_H\n#define RAVEN_XAML_TYPES_H\n\n"]
    out.append("/* The interfaces through which the members are reached. */\n")
    for index, face in enumerate(faces):
        out.append(f"static const IID xaml_face_{index} = {tables.iid(model.interfaces[face][0])}; /* {face} */\n")
    out.append("\nstatic const struct xaml_member xaml_members[] = {\n")
    for property_name, kind, statics, identifier, attached, face, getter, setter in rows:
        held, is_map, item = items(model, classes, kind)
        out.append(f"\t{{{c_string(property_name)}, {c_string(kind)}, "
                   f"{'&xaml_face_%d' % faces.index(statics) if statics else 'NULL'}, {identifier}, {1 if attached else 0}, "
                   f"{'&xaml_face_%d' % faces.index(face) if face else 'NULL'}, {getter}, {setter}, "
                   f"{'&(const IID)' + held if held else 'NULL'}, {1 if is_map else 0}, {c_string(item)}}},\n")
    out.append("};\n\nstatic const struct xaml_class xaml_classes[] = {\n")
    for name, base, content, creatable, first, count in class_rows:
        held, is_map, item = items(model, classes, name)
        default = model.classes.get(name)
        default = tables.iid(model.interfaces[default][0]) if default in model.interfaces else None
        out.append(f"\t{{{c_string(name)}, {base}, {c_string(content)}, {1 if creatable else 0}, {first}, {count}, "
                   f"{'&(const IID)' + held if held else 'NULL'}, {1 if is_map else 0}, {c_string(item)}, "
                   f"{'&(const IID)' + default if default else 'NULL'}}},\n")
    out.append("};\n\nstatic const struct xaml_enum_value xaml_enum_values[] = {\n")
    enum_rows, total = [], 0
    for name in enums:
        flags, values = classes.enums[name]
        enum_rows.append((name, flags, total, len(values)))
        for value_name, value in values:
            out.append(f"\t{{{c_string(value_name)}, {value if -2**31 <= value < 2**31 else f'(INT32){value:#x}u'}}},\n")
        total += len(values)
    out.append("};\n\nstatic const struct xaml_enum xaml_enums[] = {\n")
    for name, flags, first, count in enum_rows:
        out.append(f"\t{{{c_string(name)}, {1 if flags else 0}, {first}, {count}}},\n")
    out.append("};\n\n#endif\n")
    return "".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cache", type=Path, help="directory holding (or to keep) the pinned windows-rs files")
    parser.add_argument("--check", action="store_true", help="compare with the committed header instead of writing it")
    args = parser.parse_args()
    model, classes = tables.Model(), Classes()
    for namespace, digest in NAMESPACES:
        text = tables.load(namespace, digest, args.cache)
        model.read(text)
        classes.read(text)
    names = [line.split("#")[0].strip() for line in LIST.read_text().splitlines()]
    header = render(model, classes, [name for name in names if name])
    if args.check:
        if TARGET.read_text() != header:
            sys.exit(f"{TARGET} differs from what windows-rs {tables.REVISION} gives")
    else:
        TARGET.write_text(header)


if __name__ == "__main__":
    main()
