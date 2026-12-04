"""Apply whitespace-only delimiter layout after clang-format.

Clang supplies the raw tokens without parsing or preprocessing the file.
Unsupported or ambiguous C++ constructs keep clang-format's layout.
"""
from dataclasses import dataclass
import re
import subprocess

RAW_TOKEN = re.compile(rb"^(\w+)\s+'(.*?)'\s+Loc=<<stdin>:(\d+):(\d+)>[^\n]*$",
                       re.MULTILINE | re.DOTALL)
OPEN = {b"(": b")", b"[": b"]", b"{": b"}"}
LINE_LIMIT = 120
INDENT = b"    "
CONTROL = {b"if", b"for", b"while", b"switch", b"catch"}
INTRINSIC = {b"alignof", b"decltype", b"noexcept", b"sizeof", b"operator"}
EXPRESSION = INTRINSIC | {b"requires", b"static_assert", b"contract_assert", b"pre", b"post"}
ACCESS = {b".", b"->", b"::"}
COMPOUND_DELIMITERS = {(b"^", b"^"), (b"[", b":"), (b":", b"]"), (b"[", b"["), (b"]", b"]")}


@dataclass(frozen=True)
class Token:
    kind: bytes
    spelling: bytes
    line: int
    start: int
    end: int


class Source:
    def __init__(self, data, clang):
        self.data = data
        self.lines = [0, *(match.end() for match in re.finditer(b"\n", data))]
        self.tokens = self.lex(clang)
        self.spellings = [token.spelling for token in self.tokens]
        self.pairs = self.match_pairs()
        self.edits = {}
        self.protected_lines = self.directive_lines()

    def lex(self, clang):
        result = subprocess.run([clang, "-cc1", "-x", "c++", "-std=c++2c", "-dump-raw-tokens", "-"],
                                input=self.data, capture_output=True, check=True)
        records = []
        for match in RAW_TOKEN.finditer(result.stderr):
            kind, _, line, column = match.groups()
            line = int(line) - 1
            start = self.lines[line] + int(column) - 1
            records.append((kind, line, start))
        if self.data.strip() and not records:
            raise ValueError("Clang did not return raw tokens")
        ends = [record[2] for record in records[1:]] + [len(self.data)]
        tokens = []
        for (kind, line, start), end in zip(records, ends, strict=True):
            spelling = self.data[start:end]
            if not spelling.isspace():
                tokens.append(Token(kind, spelling, line, start, end))
        return tokens

    def directive_lines(self):
        protected = set()
        continuing = False
        format_off = False
        for line, data in enumerate(self.data.splitlines()):
            stripped = data.strip()
            if stripped == b"// clang-format off":
                format_off = True
            if format_off or continuing or stripped.startswith(b"#"):
                protected.add(line)
            if stripped == b"// clang-format on":
                format_off = False
            continuing = line in protected and data.rstrip().endswith(b"\\")
        return protected

    def preprocessing_signature(self):
        """Keep directive boundaries and function-like macro adjacency."""
        directives = []
        lines = self.data.splitlines()
        for index, token in enumerate(self.tokens):
            if token.kind != b"hash" or self.line_prefix(index).strip():
                continue
            last = token.line
            while last + 1 < len(lines) and lines[last].endswith(b"\\"):
                last += 1
            end = index + 1
            while end < len(self.tokens) and self.tokens[end].line <= last:
                end += 1
            spellings = self.spellings[index:end]
            function_like = (spellings[1:2] == [b"define"] and spellings[3:4] == [b"("]
                             and self.tokens[index + 2].end == self.tokens[index + 3].start)
            directives.append((spellings, function_like))
        return directives

    def lexical_signature(self, *, native_angles=False):
        spellings = self.spellings
        if native_angles:
            # clang-format may split nested template closers. It keeps shift operators intact.
            spellings = [part for token in spellings
                         for part in ((b">", b">") if token == b">>" else (token,))]
        adjacency = [(left.spelling, right.spelling, left.end == right.start)
                     for left, right in zip(self.tokens, self.tokens[1:])
                     if (left.spelling, right.spelling) in COMPOUND_DELIMITERS]
        return spellings, adjacency, self.preprocessing_signature()

    def match_pairs(self):
        stack = []
        pairs = {}
        for index, spelling in enumerate(self.spellings):
            if spelling in OPEN:
                stack.append(index)
            elif spelling in OPEN.values() and stack:
                opener = stack.pop()
                if OPEN[self.spellings[opener]] == spelling:
                    pairs[opener] = index
                # Conditionals in preprocessed source can contain unmatched
                # blocks. Leave those groups to the regular formatter.
        return pairs

    def indent(self, index):
        text = self.line_prefix(index)
        return text[:len(text) - len(text.lstrip(b" "))]

    def line_prefix(self, index):
        token = self.tokens[index]
        return self.data[self.lines[token.line]:token.start]

    def gap_edit(self, index, replacement):
        if index == 0:
            return None
        first, second = self.tokens[index - 1:index + 1]
        gap = self.data[first.end:second.start]
        if any(line in self.protected_lines for line in range(first.line, second.line + 1)):
            return None
        if gap.strip() or gap.count(b"\n") > 1:
            return None
        if first.spelling.startswith(b"//") and b"\n" not in replacement:
            return None
        return first.end, second.start, replacement

    def replace_gap(self, index, replacement):
        edit = self.gap_edit(index, replacement)
        if edit is not None:
            self.edits.setdefault(index, edit)

    def newline(self, index, indentation):
        self.replace_gap(index, b"\n" + indentation)

    def arguments(self, opener, closer, separators=(b",",)):
        """Find immediate separators outside balanced expressions and template arguments."""
        index = opener + 1
        found = []
        while index < closer:
            spelling = self.spellings[index]
            paired = self.pairs.get(index, index)
            if paired > index:
                index = paired + 1
                continue
            if spelling == b"<":
                angle = self.template_closer(index, closer)
                # A closing comparison followed by an operand is not a template-id.
                if angle is not None and (separators == (b",",)
                                          or self.tokens[angle + 1].kind not in (b"raw_identifier", b"numeric_constant")):
                    index = angle + 1
                    continue
            if spelling in separators:
                found.append(index)
            index += 1
        return found

    def template_closer(self, opener, limit=None):
        depth = 1
        index = opener + 1
        while index < (len(self.tokens) if limit is None else limit):
            spelling = self.spellings[index]
            paired = self.pairs.get(index, index)
            if paired > index:
                if spelling == b"{":
                    return None
                index = paired + 1
                continue
            if spelling == b"<":
                depth += 1
            elif spelling in (b">", b">>"):
                depth -= len(spelling)
                if depth <= 0:
                    return index if depth == 0 else None
            elif spelling in (b";", b"}"):
                return None
            index += 1
        return None

    def vertical(self, opener, closer, separators, indentation=None):
        if opener + 1 >= closer:
            return
        if indentation is None:
            indentation = self.indent(opener)
        self.newline(opener, indentation)
        self.newline(opener + 1, indentation + INDENT)
        self.newline(closer, indentation)
        for separator in separators:
            self.newline(separator + 1, indentation + INDENT)

    def text(self, start, end):
        return self.data[self.tokens[start].start:self.tokens[end - 1].end]

    def compact(self, opener, closer, separators, *, leading=b"", inside=b" "):
        """Join only small lists whose items already occupy a single line."""
        if self.tokens[opener - 1].line == self.tokens[closer].line:
            return False
        if any(line in self.protected_lines
               for line in range(self.tokens[opener - 1].line, self.tokens[closer].line + 1)):
            return False
        if any(token.kind == b"comment" for token in self.tokens[opener - 1:closer + 1]):
            return False

        starts = (opener + 1, *(separator + 1 for separator in separators))
        ends = (*separators, closer)
        items = [self.text(start, end) for start, end in zip(starts, ends, strict=True) if start < end]
        if len(items) != len(starts) or any(b"\n" in item for item in items):
            return False

        suffix = self.data[self.tokens[closer].end:].split(b"\n", 1)[0]
        head = self.line_prefix(opener - 1) + self.spellings[opener - 1]
        candidate = head + leading + self.spellings[opener] + inside
        candidate += b", ".join(items) + inside + self.spellings[closer] + suffix
        if self.width(candidate) > LINE_LIMIT:
            return False

        gaps = {opener: leading, opener + 1: inside, closer: inside}
        for separator in separators:
            gaps.update({separator: b"", separator + 1: b" "})
        edits = {index: self.gap_edit(index, gap) for index, gap in gaps.items()}
        if any(edit is None or self.edits.get(index, edit) != edit for index, edit in edits.items()):
            return False
        self.edits.update(edits)
        return True

    @staticmethod
    def width(text):
        return len(text.decode("utf-8"))

    def template_declaration(self, opener):
        closer = self.template_closer(opener)
        if closer is None or self.spellings[closer] != b">":
            return
        separators = self.arguments(opener, closer)
        if len(separators) < 2 and self.compact(opener, closer, separators):
            return
        if len(separators) >= 2 or self.tokens[opener].line != self.tokens[closer].line:
            self.vertical(opener, closer, separators)

    def alias_template(self, opener):
        # A qualified name on the right of a using declaration is an
        # unambiguous place to lay out a wrapped template-id.
        name = opener - 1
        if name < 3 or self.tokens[name].kind != b"raw_identifier":
            return
        while name >= 2 and self.spellings[name - 1] == b"::":
            name -= 2
        if name < 3 or self.spellings[name - 3] != b"using" or self.spellings[name - 1] != b"=":
            return
        closer = self.template_closer(opener)
        if (closer is not None and self.spellings[closer] == b">"
                and self.spellings[closer + 1:closer + 2] == [b";"]
                and self.tokens[opener].line != self.tokens[closer].line):
            self.vertical(opener, closer, self.arguments(opener, closer))

    def annotation(self, opener):
        if self.spellings[opener:opener + 3] != [b"[", b"[", b"="]:
            return
        closer = self.pairs.get(opener + 1)
        if closer is None or self.spellings[closer:closer + 2] != [b"]", b"]"]:
            return
        markers = [index for index in self.arguments(opener + 1, closer)
                   if self.spellings[index + 1] == b"="]
        indentation = self.indent(opener)
        if markers:
            self.newline(opener + 2, indentation + INDENT)
            self.newline(closer, indentation)
            for marker in markers:
                self.newline(marker + 1, indentation + INDENT)
        if closer + 2 < len(self.tokens) and self.tokens[closer + 2].kind == b"raw_identifier":
            self.newline(closer + 2, indentation)

    def standalone_call(self, opener, closer):
        if self.spellings[closer + 1:closer + 2] != [b";"]:
            return False
        name = opener - 1
        if name < 0 or self.tokens[name].kind != b"raw_identifier":
            return False
        if self.spellings[name].isupper() or self.spellings[name] in CONTROL | EXPRESSION:
            return False
        while name > 1 and self.spellings[name - 1] in (b".", b"->", b"::"):
            if self.tokens[name - 2].kind != b"raw_identifier":
                return False
            name -= 2
        if name > 0 and self.spellings[name - 1] == b"return":
            name -= 1
        line_start = self.lines[self.tokens[name].line]
        return not self.data[line_start:self.tokens[name].start].strip()

    def parameter_fields(self, opener, closer, separators):
        """Return declarator positions for straightforward named parameters."""
        fields = []
        starts = (opener + 1, *(index + 1 for index in separators))
        for start, end in zip(starts, (*separators, closer), strict=True):
            if end < start + 2 or self.tokens[end - 1].kind != b"raw_identifier":
                return []
            declarator = end - 1
            while declarator > start and self.spellings[declarator - 1] in (b"&", b"&&", b"*"):
                declarator -= 1
            if declarator == start:
                return []
            type_tokens = self.tokens[start:declarator]
            type_punctuation = {b"::", b"<", b">", b">>", b",", b"...", b"*", b"&", b"&&"}
            if any(token.kind not in (b"raw_identifier", b"numeric_constant") and token.spelling not in type_punctuation
                   for token in type_tokens):
                return []
            field_type = self.text(start, declarator)
            if b"\n" in field_type:
                return []
            fields.append((declarator, self.width(field_type)))
        return fields

    def signature(self, opener, closer, fields):
        head = self.spellings[opener - 1]
        if head in CONTROL | EXPRESSION or head == b"constexpr":
            return False
        if self.tokens[opener - 1].kind != b"raw_identifier" and head != b"]":
            return False
        cursor = closer + 1
        qualifiers = {b"const", b"volatile", b"noexcept", b"override", b"final", b"mutable", b"&", b"&&"}
        while cursor < len(self.tokens):
            spelling = self.spellings[cursor]
            if spelling in qualifiers:
                cursor += 1
            elif spelling in (b"pre", b"post") and cursor + 1 in self.pairs:
                cursor = self.pairs[cursor + 1] + 1
            else:
                if spelling == b"{":
                    return True
                # Require a return type or a declarator qualifier for declarations.
                # This keeps variable initializers and stand-alone calls compact.
                return spelling == b";" and bool(fields) and (
                    cursor > closer + 1 or self.signature_type(opener - 1)
                )
        return False

    def signature_type(self, name):
        if name == 0:
            return False
        previous = self.tokens[name - 1]
        excluded = {b"return", b"co_return", b"else", b"new", b"delete"}
        return (previous.kind == b"raw_identifier" and previous.spelling not in excluded
                or previous.spelling in (b">", b">>", b"*", b"&", b"&&"))

    def signature_indent(self, name):
        # clang-format may wrap the function name after a reflected annotation.
        if self.signature_type(name) and self.tokens[name - 1].line < self.tokens[name].line:
            previous = self.line_prefix(name - 1) + self.spellings[name - 1]
            if (not self.line_prefix(name).strip() and previous.strip() != b">"
                    and not previous.lstrip().startswith(b"template")
                    and self.width(previous + b" " + self.spellings[name]) <= LINE_LIMIT):
                edit = self.gap_edit(name, b" ")
                if edit is not None:
                    self.edits.setdefault(name, edit)
                    return self.indent(name - 1)
        return self.indent(name)

    def align_parameters(self, fields):
        if len(fields) < 2:
            return
        column = max(width for _, width in fields)
        for declarator, width in fields:
            self.replace_gap(declarator, b" " * (column - width + 1))

    def lambda_capture(self, opener, closer):
        if opener == 0 or opener + 1 == closer or closer + 1 >= len(self.tokens):
            return
        if self.spellings[opener - 1] not in (b"=", b"(", b",", b"return", b"{"):
            return
        if self.spellings[closer + 1] not in (b"(", b"{", b"mutable", b"noexcept"):
            return
        arguments = self.arguments(opener, closer)
        multiline = self.tokens[opener].line < self.tokens[closer].line
        if len(arguments) <= 1 and multiline and self.compact(opener, closer, arguments, leading=b" ", inside=b""):
            return
        if len(arguments) > 1 or multiline:
            self.vertical(opener, closer, arguments)

    def condition_operands(self, opener, closer):
        head = self.spellings[opener - 1]
        if head == b"constexpr" and opener > 1:
            head = self.spellings[opener - 2]
        if head not in (b"if", b"while"):
            return []
        return self.arguments(opener, closer, (b"&&", b"||"))

    def vertical_condition(self, opener, closer, operators):
        indentation = self.indent(opener)
        self.vertical(opener, closer, [])
        column = 0
        widths = []
        start = opener + 1
        for operator in operators:
            operand = self.text(start, operator)
            width = self.width(operand) if b"\n" not in operand else 0
            widths.append(width)
            column = max(column, width)
            start = operator + 1
        align = column + len(indentation + INDENT) + 3 <= LINE_LIMIT
        for operator, width in zip(operators, widths, strict=True):
            padding = column - width + 1 if align and width else 1
            self.replace_gap(operator, b" " * padding)
            self.newline(operator + 1, indentation + INDENT)

    def parentheses(self, opener, closer):
        if opener == 0 or opener + 1 == closer:
            return
        head = self.spellings[opener - 1]
        if head in INTRINSIC or head.isupper():
            return
        open_token = self.tokens[opener]
        next_token = self.tokens[opener + 1]
        close_token = self.tokens[closer]
        multiline = open_token.line != close_token.line
        separators = self.arguments(opener, closer)
        operators = self.condition_operands(opener, closer)
        fields = self.parameter_fields(opener, closer, separators)
        signature = self.signature(opener, closer, fields)
        substantial = (signature and bool(separators)
                       or len(separators) >= 2 and self.standalone_call(opener, closer))
        if not substantial and len(operators) < 2 and (not multiline or self.compact(opener, closer, separators)):
            if signature:
                self.signature_indent(opener - 1)
            return
        if operators:
            self.vertical_condition(opener, closer, operators)
        elif substantial or open_token.line < next_token.line:
            indentation = self.signature_indent(opener - 1) if signature else self.indent(opener)
            self.vertical(opener, closer, separators, indentation)
            if signature:
                self.align_parameters(fields)

    def designated(self, opener, closer):
        """Lay out unambiguous .name = value lists without modifying comments or raw tokens."""
        if self.spellings[opener + 1:opener + 2] != [b"."]:
            return
        separators = self.arguments(opener, closer)
        bounds = [opener, *separators, closer]
        fields = []
        for left, end in zip(bounds, bounds[1:]):
            start = left + 1
            if start == end and end == closer:
                continue  # preserve a trailing comma
            if (start + 3 >= end or self.spellings[start] != b"."
                    or self.tokens[start + 1].kind != b"raw_identifier"
                    or self.spellings[start + 2] != b"="):
                return
            fields.append((start, end))
        if not fields or any(t.kind == b"comment" for t in self.tokens[opener:closer]):
            return
        if any(line in self.protected_lines for line in range(self.tokens[opener].line, self.tokens[closer].line + 1)):
            return
        if len(fields) < 3 and all(end == start + 4 for start, end in fields):
            return
        indent = self.indent(opener)
        self.newline(opener, indent)
        self.newline(closer, indent)
        max_name = max(self.width(self.spellings[start + 1]) for start, _ in fields)
        # Keep small adjacent groups readable. Do not pad dozens of entries or overflow long expressions.
        align = len(fields) <= 8 and all(
            b"\n" not in self.text(start + 3, end) and
            len(indent + INDENT) + max_name + self.width(self.text(start + 3, end)) + 5 <= LINE_LIMIT
            for start, end in fields)
        for start, _ in fields:
            self.newline(start, indent + INDENT)
            gap = max_name - self.width(self.spellings[start + 1]) + 1 if align else 1
            self.replace_gap(start + 2, b" " * gap)

    def render(self):
        for index, spelling in enumerate(self.spellings):
            if spelling == b"[":
                self.annotation(index)
                if index in self.pairs:
                    self.lambda_capture(index, self.pairs[index])
            elif spelling == b"<":
                if index > 0 and self.spellings[index - 1] == b"template":
                    self.template_declaration(index)
                else:
                    self.alias_template(index)
            elif spelling == b"{" and index in self.pairs:
                self.designated(index, self.pairs[index])
            elif spelling == b"(" and index in self.pairs:
                self.parentheses(index, self.pairs[index])

        result = self.data
        for start, end, change in sorted(self.edits.values(), reverse=True):
            result = result[:start] + change + result[end:]
        return result


def format_cpp(path, formatter, clang):
    original = path.read_bytes()
    native = subprocess.run([formatter, str(path)], capture_output=True, check=True).stdout
    parsed = Source(native, clang)
    if (native != original
            and Source(original, clang).lexical_signature(native_angles=True)
            != parsed.lexical_signature(native_angles=True)):
        raise ValueError(f"clang-format changed tokens or preprocessing in {path}")
    revised = parsed.render()
    if revised != native and Source(revised, clang).lexical_signature() != parsed.lexical_signature():
        raise ValueError(f"Supplementary layout changed tokens or preprocessing in {path}")
    return revised
