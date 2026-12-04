#!/usr/bin/env python3
"""Fail if a comment under the given directories refers to the project's history.

A comment says why the code is the way it is. Plan sections, phases, PR numbers and review
findings are history, and history goes in the commit message (see "Comments" in CLAUDE.md).

    python3 tools/check_comment_history.py src tests

Reads .h, .cpp and .ui files. Prints one line per comment that holds a reference, as
path:line: text, where the line is the comment's first. Exits 1 if it printed any, and 2 if a
directory is missing or holds no such file.

"RULES.md section 2" passes: the rules are not history. A comment that trips the check by
accident ("the phase I mean") is cheaper to reword than to teach the pattern about.

Needs nothing beyond the standard library.
"""
import pathlib
import re
import sys

SUFFIXES = (".h", ".cpp", ".ui")

HISTORY = re.compile(
    r"\b(?:[Pp]hases?|PHASES?) (?:[A-Z][0-9]?[a-z]?|[0-9]+)\b"
    r"|(?<!RULES\.md )\b(?:[Ss]ections?|SECTIONS?) [0-9]"
    r"|\bPRs? ?#?[0-9]"
    r"|\b(?:[Pp]ull [Rr]equests?|PULL REQUESTS?) #?[0-9]"
    r"|\b(?:[Ff]indings?|FINDINGS?) #?[0-9]"
    r"|REVIEW_FINDINGS"
)

# Strings, characters and numbers are matched so that a // or a quote inside one is not read as
# the start of a comment or of a string: "http://host", '"', 1'000. Identifiers are matched so
# that only a whole R is a raw string's prefix.
CPP_TOKEN = re.compile(
    r"""
      (?P<line>//[^\n]*)
    | (?P<block>/\*.*?(?:\*/|\Z))
    | (?:u8|[uUL])?R"(?P<delimiter>[^()\\\s]{0,16})\(.*?\)(?P=delimiter)"
    | "(?:\\.|[^"\\\n])*"
    | '(?:\\.|[^'\\\n])+'
    | [0-9](?:[0-9A-Za-z_.]|'(?=[0-9A-Za-z_]))*
    | [A-Za-z_][A-Za-z_0-9]*
    """,
    re.DOTALL | re.VERBOSE,
)

XML_COMMENT = re.compile(r"<!--(.*?)-->", re.DOTALL)


def text_of(match):
    """The words of one comment, without its markers."""
    if match.group("line") is not None:
        return match.group("line").lstrip("/!")
    body = match.group("block")[2:].removesuffix("*/")
    return " ".join(line.strip().lstrip("*") for line in body.split("\n"))


def comment_spans(text, comments):
    """Each comment as (first line, last line, text), from the (start, end, words) of every
    comment token. Tokens on consecutive lines with no code between them are one comment, but a
    token on its own line joins a trailing comment only in the column that one started in."""
    first, last, parts, end, column = 0, 0, [], 0, None
    for start, stop, words in comments:
        line_start = text.rfind("\n", 0, start) + 1
        between = text[end:start]
        if parts and (between.strip() or between.count("\n") > 1
                      or ("\n" in between and column is not None
                          and start - line_start != column)):
            yield first, last, " ".join(parts)
            parts = []
        if not parts:
            first = text.count("\n", 0, start) + 1
            column = start - line_start if text[line_start:start].strip() else None
        parts.append(words)
        last = text.count("\n", 0, stop - 1) + 1
        end = stop
    if parts:
        yield first, last, " ".join(parts)


def cpp_comment_spans(text):
    """The // and /* */ comments of C++ source as (first line, last line, text), so a reference
    split over two lines, or by an empty // line, is found whole."""
    tokens = (match for match in CPP_TOKEN.finditer(text)
              if match.group("line") is not None or match.group("block") is not None)
    return comment_spans(text, ((m.start(), m.end(), text_of(m)) for m in tokens))


def xml_comment_spans(text):
    """The <!-- --> comments of a .ui file as (first line, last line, text)."""
    matches = XML_COMMENT.finditer(text)
    return comment_spans(text, ((m.start(), m.end(), m.group(1)) for m in matches))


def cpp_comments(text):
    """Each comment as (first line, text), for the checks that read what a comment says and
    not how long it is."""
    for first, _, comment in cpp_comment_spans(text):
        yield first, comment


def xml_comments(text):
    for first, _, comment in xml_comment_spans(text):
        yield first, comment


def references(path):
    text = path.read_text(encoding="utf-8")
    comments = xml_comments(text) if path.suffix == ".ui" else cpp_comments(text)
    for line, comment in comments:
        comment = " ".join(comment.split())
        found = HISTORY.search(comment)
        if found:
            start = max(0, found.start() - 30)
            yield line, comment[start:found.end() + 30]


def main(roots):
    count = 0
    for root in roots:
        if not pathlib.Path(root).is_dir():
            print(f"{root}: not a directory", file=sys.stderr)
            return 2
        paths = sorted(p for p in pathlib.Path(root).rglob("*") if p.suffix in SUFFIXES)
        if not paths:
            print(f"{root}: no {', '.join(SUFFIXES)} file to check", file=sys.stderr)
            return 2
        for path in paths:
            for line, excerpt in references(path):
                print(f"{path}:{line}: ...{excerpt}...")
                count += 1
    if count:
        print(f"\n{count} comment(s) refer to project history. See 'Comments' in CLAUDE.md.",
              file=sys.stderr)
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["src", "tests"]))
