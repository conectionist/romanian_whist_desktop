#!/usr/bin/env python3
"""Fail if a comment under the given directories refers to the project's history.

A comment says why the code is the way it is. Plan sections, phases, PR numbers and review
findings are history, and history goes in the commit message (see "Comments" in CLAUDE.md).

    python3 tools/check_comment_history.py src

Reads .h, .cpp and .ui files. Prints one line per comment that holds a reference, as
path:line: text, where the line is the comment's first. Exits 1 if it printed any.

Needs nothing beyond the standard library.
"""
import pathlib
import re
import sys

HISTORY = re.compile(
    r"\b(?:[Pp]hases?|PHASES?) (?:[A-Z][0-9]?[a-z]?|[0-9]+)\b"
    r"|\b(?:[Ss]ections?|SECTIONS?) [0-9]"
    r"|\bPR ?#?[0-9]+"
    r"|\b(?:[Ff]indings?|FINDINGS?) #?[0-9]"
    r"|REVIEW_FINDINGS"
)

XML_COMMENT = re.compile(r"<!--(.*?)-->", re.DOTALL)


def cpp_comments(text):
    """Each run of // lines as (first line, text). A reference can be split over two lines of a
    run, so a run is searched as one string."""
    first, parts = 0, []
    for number, line in enumerate(text.split("\n"), start=1):
        code, mark, comment = line.partition("//")
        if mark and not code.strip():
            if not parts:
                first = number
            parts.append(comment.strip())
            continue
        if parts:
            yield first, " ".join(parts)
            parts = []
        if mark:
            yield number, comment.strip()
    if parts:
        yield first, " ".join(parts)


def xml_comments(text):
    for match in XML_COMMENT.finditer(text):
        yield text.count("\n", 0, match.start()) + 1, " ".join(match.group(1).split())


def references(path):
    text = path.read_text(encoding="utf-8")
    comments = xml_comments(text) if path.suffix == ".ui" else cpp_comments(text)
    for line, comment in comments:
        found = HISTORY.search(comment)
        if found:
            start = max(0, found.start() - 30)
            yield line, comment[start:found.end() + 30]


def main(roots):
    count = 0
    for root in roots:
        for path in sorted(pathlib.Path(root).rglob("*")):
            if path.suffix not in (".h", ".cpp", ".ui"):
                continue
            for line, excerpt in references(path):
                print(f"{path}:{line}: ...{excerpt}...")
                count += 1
    if count:
        print(f"\n{count} comment(s) refer to project history. See 'Comments' in CLAUDE.md.",
              file=sys.stderr)
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["src"]))
