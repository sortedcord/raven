#!/usr/bin/env python3
"""Writes native/guest/raven-xaml/xaml_tables.h: the interfaces of Windows.UI.Xaml that raven-xaml implements, from Microsoft's Windows
metadata in the text form the windows-rs project keeps of it (metadata/winrt/*.rdl, MIT OR Apache-2.0, used under MIT).

For each interface named in native/guest/raven-xaml/interfaces.txt, or instance of a generic one such as
Windows.Foundation.Collections.IVector<Windows.UI.Xaml.UIElement>, the header gives its identifier, an enumeration of its methods' places
in its table (after IInspectable's six), a stub for each method that names itself in Raven's trace and answers E_NOTIMPL, and the table of
those stubs that a class starts from, so a method nobody wrote yet shows up by name. Properties give their get_ and put_ methods (get_
alone for a read-only one), events their add_ and remove_ methods, and an overloaded method the name its Overload attribute gives it,
which is its name in the C declarations of the Windows SDK. The identifier of a generic instance is derived from its signature as the
Windows Runtime type system specifies, with a class standing for its default interface, and the instance is named after its interface
and its arguments' short names (IVector_UIElement).

A stub takes the arguments its method takes, counted in the 32-bit words a 32-bit caller pushes: stdcall leaves the callee to take them
off the stack. A structure passed by value takes the words of its size, from its declaration in the metadata; an array takes its length and
its pointer; anything returned or written to is a pointer.

With --check, the committed header is compared with what the pinned sources give instead of being written."""
import argparse
import hashlib
import uuid
import math
import re
import sys
import urllib.request
from pathlib import Path

REVISION = "58217a690d6256ee229044a174de67d72d28bc35"
SOURCE = f"https://raw.githubusercontent.com/microsoft/windows-rs/{REVISION}/metadata/winrt"
# The namespaces read: those of the interfaces, and those that declare the structures their methods pass.
NAMESPACES = (("Windows.Foundation", "47e652101a0ee6cfbe549c304dd2e0fb73cfd5e2669a8241d943510ac688ab0f"),
              ("Windows.Foundation.Collections", "af8752abb5dff7f3c765beac0fa59bab006fb19a2a7c9e3428eb52fde2a537d9"),
              ("Windows.UI", "d033ec4daf324246ad2a1e7c01572a4b767afcb9402e896931f215205ded1aad"),
              ("Windows.UI.Text", "45bb7fa1968b1446c9e8af7b025634eb71e371fb8baa1f9164da7b59076c5097"),
              ("Windows.UI.Xaml", "a29ae8153d10b48a928d1e9d0ce45b505ac29b1a24e095809e21d9c750ef52f6"),
              ("Windows.UI.Xaml.Controls", "61ab8cacb810b770788a2b00690c275b2a821548f487d4fe316623662b3a76fb"),
              ("Windows.UI.Xaml.Controls.Primitives", "d00dd48e05047c66647e08f229d26cba45921c21bd394cc79cc8a98c267cf853"),
              ("Windows.UI.Xaml.Media", "1111f74c1d8d24615f532fa2b8c7beac15b34beb0ad067409b22e86d430b5193"),
              ("Windows.UI.Xaml.Media.Animation", "03b9e2f185a70af67221dd4ca2ef43ff66749d6969a8479e68ff2b75b3ddbf59"),
              ("Windows.UI.Xaml.Media.Media3D", "0b74478921b4f81a681cdcd15de2335bc91a35e3e2a00eefc61fb13b5603d015"),
              ("Windows.UI.Xaml.Input", "c00b8e988a5a67bfc7eb0894b122adff0edce41046e8f14afb5ad785d8d287d9"),
              ("Windows.UI.Xaml.Data", "305ebfdce756e97701bc2dffa44ddf781144e3db58839b6050bef325d6efaa54"),
              ("Windows.UI.Xaml.Markup", "1f7d7bf6062133550d397c235e8c0bf9e8e137a305da6e71262bc95d181ed2e4"),
              ("Windows.UI.Xaml.Navigation", "d709c7675dd0d725c6128de7b783fddbe670dd24a2ebb1210c40d58e38e093fe"),
              ("Windows.UI.Xaml.Interop", "dffa4e66c51143cb89ef06c4093e08e7f3849254bf895c3eac5e53f43e661830"),
              ("Windows.UI.Xaml.Documents", "ead5061379cfcf81e735dc7d0804ff015e07a888a89f93d3eba99a2c4a5a4f90"))
ROOT = Path(__file__).resolve().parent.parent
COMPONENT = ROOT / "native/guest/raven-xaml"
LIST = COMPONENT / "interfaces.txt"
TARGET = COMPONENT / "xaml_tables.h"

# The size and alignment of the primitive types of the metadata; String, Object and every reference type are a pointer.
PRIMITIVES = {"bool": 1, "u8": 1, "i8": 1, "i16": 2, "u16": 2, "char": 2, "i32": 4, "u32": 4, "f32": 4, "i64": 8, "u64": 8, "f64": 8}
POINTER = 4
GUID_SIZE = 16
# The namespace of the identifiers of parameterized interfaces, and the signatures of the primitive types in them.
PINTERFACE = uuid.UUID("11f47ad5-7b73-42c0-abae-878b1e16adee")
SIGNATURES = {"String": "string", "Object": "cinterface(IInspectable)", "bool": "b1", "char": "c2", "u8": "u1", "i16": "i2", "u16": "u2",
              "i32": "i4", "u32": "u4", "i64": "i8", "u64": "u8", "f32": "f4", "f64": "f8"}


def load(namespace, digest, cache):
    name = namespace + ".rdl"
    cached = cache / name if cache else None
    if cached and cached.exists():
        data = cached.read_bytes()
    else:
        data = urllib.request.urlopen(f"{SOURCE}/{name}").read()
        if cached:
            cached.parent.mkdir(parents=True, exist_ok=True)
            cached.write_bytes(data)
    if hashlib.sha256(data).hexdigest() != digest:
        raise RuntimeError(f"windows-rs metadata checksum differs: {name}")
    return data.decode()


class Model:
    def __init__(self):
        self.interfaces = {}  # full name -> (guid, [(method, words)])
        self.structs = {}  # short name -> [field types]
        self.enums = {}  # short name -> (full name, signature of its representation)
        self.struct_names = {}  # short name -> full name
        self.classes = {}  # full name -> the full name of its default interface

    def read(self, text):
        """Reads one .rdl file: its mod blocks give the namespace of what they hold."""
        path, depth_of_mod, attributes = [], [], []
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
            if match := re.match(r"(interface|struct|enum|class|delegate|attribute)\s+(?:fn\s+)?(\w+)", line):
                kind, name = match[1], match[2]
                body = []
                if line.endswith("{"):
                    depth = 1
                    while depth:
                        inner = lines[index].strip()
                        index += 1
                        depth += inner.count("{") - inner.count("}")
                        if depth:
                            body.append(inner)
                full_name = ".".join(path + [name])
                if kind == "interface":
                    guid = next((re.search(r"#\[guid\((0x\w+)\)\]", a)[1] for a in attributes if a.startswith("#[guid(")), None)
                    self.interfaces[full_name] = (guid, body)
                elif kind == "class":
                    members = [re.match(r"(\w+),$", line)[1] for line in body if re.match(r"(\w+),$", line)]
                    if members:
                        self.classes[full_name] = ".".join(path + [members[0]])
                elif kind == "struct":
                    self.structs[name] = [re.match(r"\w+: (.+),$", field)[1] for field in body if re.match(r"\w+: (.+),$", field)]
                    self.struct_names[name] = full_name
                elif kind == "enum":
                    self.enums[name] = (full_name, "u4" if "#[repr(u32)]" in attributes else "i4")
                attributes = []
                continue
            attributes = []

    def size(self, kind):
        """The size and alignment of a type passed by value."""
        kind = kind.strip()
        short = kind.split("::")[-1]
        if short in PRIMITIVES:
            return PRIMITIVES[short], PRIMITIVES[short]
        if short == "GUID" or short == "Guid":
            return GUID_SIZE, 4
        if short in self.enums:
            return 4, 4
        if short in self.structs:
            offset, alignment = 0, 1
            for field in self.structs[short]:
                size, align = self.size(field)
                offset = math.ceil(offset / align) * align + size
                alignment = max(alignment, align)
            return math.ceil(offset / alignment) * alignment, alignment
        return POINTER, POINTER

    def words(self, kind):
        return math.ceil(self.size(kind)[0] / 4)

    def parameter_words(self, parameter):
        parameter = re.sub(r"#\[Windows::[^\]]*\]\s*", "", parameter.strip())
        match = re.match(r"#\[(in|out)\]\s+\w+:\s+(.+)$", parameter)
        if not match:
            raise RuntimeError(f"unread parameter: {parameter}")
        direction, kind = match[1], match[2].strip()
        if kind.startswith(("&mut [", "&[", "[")):
            return 2
        if direction == "out":
            return 1
        return self.words(kind)

    def methods(self, full_name):
        """The interface's methods after IInspectable's, each with the 32-bit words of its arguments after the object."""
        guid, body = self.interfaces[full_name]
        found, attributes = [], []
        for line in body:
            if line.startswith("#["):
                attributes.append(line)
                continue
            overload = next((re.search(r'Overload\("(\w+)"\)', a)[1] for a in attributes if "::Overload(" in a), None)
            getter_only = "#[get]" in attributes
            attributes = []
            if match := re.match(r"fn (\w+)\(&self(?:, (.*))?\)(?: -> (.+))?;$", line):
                parameters = split(match[2]) if match[2] else []
                words = sum(self.parameter_words(p) for p in parameters)
                if match[3]:
                    words += 2 if match[3].strip().startswith("[") else 1
                found.append((overload or match[1], words))
            elif match := re.match(r"event (\w+): (.+);$", line):
                found += [("add_" + match[1], 2), ("remove_" + match[1], 2)]
            elif match := re.match(r"(\w+): (.+);$", line):
                found.append(("get_" + match[1], 1))
                if not getter_only:
                    found.append(("put_" + match[1], self.words(match[2])))
            else:
                raise RuntimeError(f"unread member of {full_name}: {line}")
        return guid, found


def split(text):
    """Parameters split at the commas outside angle brackets."""
    parts, depth, start = [], 0, 0
    for index, character in enumerate(text):
        if character == "<":
            depth += 1
        elif character == ">":
            depth -= 1
        elif character == "," and depth == 0:
            parts.append(text[start:index])
            start = index + 1
    parts.append(text[start:])
    return [part for part in parts if part.strip()]


def iid(guid):
    value = int(guid, 16).to_bytes(16, "big")
    a, b, c = value[:4].hex(), value[4:6].hex(), value[6:8].hex()
    rest = ", ".join(f"0x{byte:02x}" for byte in value[8:])
    return f"{{0x{a}, 0x{b}, 0x{c}, {{{rest}}}}}"


def signature(model, name):
    """The signature of a type argument: a class by its default interface, an interface by its identifier, a structure by its fields and
    an enumeration by its representation."""
    if "<" in name:
        return instance_signature(model, name)
    name = name.split("::")[-1] if "::" in name else name
    if name in SIGNATURES:
        return SIGNATURES[name]
    short = name.split(".")[-1]
    if short in model.struct_names and model.struct_names[short] in (name, short) or name in model.struct_names.values():
        short = name.split(".")[-1]
        fields = ";".join(signature(model, field.split("::")[-1]) for field in model.structs[short])
        return f"struct({model.struct_names[short]};{fields})"
    if short in model.enums and (model.enums[short][0] == name or name == short):
        return f"enum({model.enums[short][0]};{model.enums[short][1]})"
    if name in model.classes:
        default = model.classes[name]
        return f"rc({name};{{{uuid.UUID(int=int(model.interfaces[default][0], 16))}}})"
    if name in model.interfaces:
        return f"{{{uuid.UUID(int=int(model.interfaces[name][0], 16))}}}"
    raise RuntimeError(f"no signature for {name}")


def generic_parts(full_name):
    """A generic instance's generic interface and its type arguments, which may be instances themselves."""
    match = re.match(r"([\w.]+)<(.+)>$", full_name.strip())
    return match[1], [argument.strip() for argument in split(match[2])]


def instance_signature(model, full_name):
    generic, arguments = generic_parts(full_name)
    guid, _ = model.interfaces[generic]
    return f"pinterface({{{uuid.UUID(int=int(guid, 16))}}};" + ";".join(signature(model, a) for a in arguments) + ")"


def short_name(name):
    """A type's name in C: its last part, and an instance's arguments after its generic's, as IIterable_IKeyValuePair_Object_Object."""
    if "<" not in name:
        return name.split(".")[-1]
    generic, arguments = generic_parts(name)
    return generic.split(".")[-1] + "_" + "_".join(short_name(a) for a in arguments)


def instance(model, full_name):
    """A generic instance: its short name, its identifier as a hexadecimal number, its signature and its methods."""
    generic, arguments = generic_parts(full_name)
    text = instance_signature(model, full_name)
    digest = bytearray(hashlib.sha1(PINTERFACE.bytes + text.encode()).digest()[:16])
    digest[6] = (digest[6] & 0x0F) | 0x50
    digest[8] = (digest[8] & 0x3F) | 0x80
    short = short_name(full_name)
    _, methods = model.methods(generic)
    return short, "0x" + bytes(digest).hex(), text, methods


def render(model, names):
    out = ["/* SPDX-License-Identifier: MIT\n * See LICENSES/MIT.txt.\n */\n",
           f"/* Generated by scripts/generate-xaml-tables.py from windows-rs {REVISION} (Microsoft's Windows metadata, MIT): do not edit. */\n",
           "/* Each interface's identifier, the places of its methods after IInspectable's, and stubs that name the method called and answer\n"
           " * E_NOTIMPL, each taking its method's arguments as the 32-bit words a 32-bit caller pushes. */\n",
           "#ifndef RAVEN_XAML_TABLES_H\n#define RAVEN_XAML_TABLES_H\n\n#define STUB_WORD UINT32 __attribute__((unused))\n"
           "/* A component uses some of each interface's declarations only. */\n#define UNUSED __attribute__((unused))\n"]
    shorts = {}
    for full_name in names:
        note = ""
        if "<" in full_name:
            short, guid, text, methods = instance(model, full_name)
            note = f"\n * {text}"
        else:
            short = full_name.split(".")[-1]
            if full_name not in model.interfaces:
                raise RuntimeError(f"{full_name} is not in the metadata read")
            guid, methods = model.methods(full_name)
        if short in shorts:
            raise RuntimeError(f"{full_name} and {shorts[short]} share a name")
        shorts[short] = full_name
        out.append(f"\n/* {full_name}{note} */\nstatic const IID iid_{short} UNUSED = {iid(guid)};\nenum {{\n")
        for place, (method, _) in enumerate(methods, 6):
            out.append(f"\t{short}_{method} = {place},\n")
        out.append(f"\t{short}_methods = {6 + len(methods)}\n}};\n")
        for place, (method, words) in enumerate(methods, 6):
            arguments = "".join(f", STUB_WORD a{word}" for word in range(words))
            out.append(f'UNUSED static HRESULT WINAPI {short}_stub_{place}(void *self{arguments}) {{ return missing("{short}.{method}"); }}\n')
        out.append(f"UNUSED static const void *const {short}_stubs[{short}_methods] = {{NULL, NULL, NULL, NULL, NULL, NULL,\n")
        out.append(",\n".join(f"\t(const void *){short}_stub_{place}" for place in range(6, 6 + len(methods))))
        out.append("};\n")
    out.append("\n#endif\n")
    return "".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cache", type=Path, help="directory holding (or to keep) the pinned windows-rs files")
    parser.add_argument("--check", action="store_true", help="compare with the committed header instead of writing it")
    args = parser.parse_args()
    model = Model()
    for namespace, digest in NAMESPACES:
        model.read(load(namespace, digest, args.cache))
    names = [line.split("#")[0].strip() for line in LIST.read_text().splitlines()]
    header = render(model, [name for name in names if name])
    if args.check:
        if TARGET.read_text() != header:
            sys.exit(f"{TARGET} differs from what windows-rs {REVISION} gives")
    else:
        TARGET.write_text(header)


if __name__ == "__main__":
    main()
