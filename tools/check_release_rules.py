#!/usr/bin/env python3
"""The release rules every change must follow, whoever makes it (CLAUDE.md, docs/DEVELOPMENT.md "Release rules"):

1. Changelog: a change to what players get (game/source, net outside the tests, common, converter/src, data) updates
   game/source/changelog.hpp in the same push or pull request. A change players never see (a refactor, a tool or test
   fix) says so with a "Changelog: none (<why>)" line in each such commit's message.
2. Reconversion: a change to the converter's output (converter/src, common/w3d_format.h) raises W3D_DATA_REVISION and
   W3D_MIN_DATA_REVISION in common/w3d_format.h, so the client tells the player "Your converted game data is outdated.
   Please reconvert". A converter change that leaves the output as it was says so with a "Reconvert: not needed (<why>)"
   line in each such commit's message.
3. When W3D_MIN_DATA_REVISION goes up, the newest changelog entry says the data must be reconverted ("reconvert").

    python3 tools/check_release_rules.py <base> <head>      (git revisions; CI passes the push's or the PR's range)
"""
import re
import subprocess
import sys

PLAYER_FACING = ("game/source/", "net/", "common/", "converter/src/", "data/")
NOT_PLAYER_FACING = ("net/tests/",)
CONVERTER_OUTPUT = ("converter/src/", "common/w3d_format.h")
CHANGELOG = "game/source/changelog.hpp"
FORMAT = "common/w3d_format.h"


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def touches(paths, prefixes, excluded=()):
    return [p for p in paths if p.startswith(prefixes) and not p.startswith(excluded)]


def revision(rev, name):
    try:
        text = git("show", f"{rev}:{FORMAT}")
    except subprocess.CalledProcessError:
        return None
    m = re.search(rf"#define {name} (\d+)u", text)
    return int(m.group(1)) if m else None


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    base, head = sys.argv[1], sys.argv[2]
    if set(base) == {"0"}:   # (a new branch: its last commit)
        base = f"{head}~1"
    changed = [p for p in git("diff", "--name-only", f"{base}..{head}").splitlines() if p]
    commits = [c for c in git("rev-list", "--no-merges", f"{base}..{head}").splitlines() if c]
    problems = []

    def commits_touching(prefixes, excluded=()):
        out = []
        for c in commits:
            files = git("show", "--name-only", "--format=", c).splitlines()
            if touches(files, prefixes, excluded):
                out.append((c, git("log", "-1", "--format=%B", c)))
        return out

    # 1. the changelog
    if touches(changed, PLAYER_FACING, NOT_PLAYER_FACING) and CHANGELOG not in changed:
        unexplained = [c for c, msg in commits_touching(PLAYER_FACING, NOT_PLAYER_FACING) if not re.search(r"^Changelog: none", msg, re.M)]
        if unexplained:
            problems.append(f"player-facing files changed but {CHANGELOG} did not; add an entry, or put a 'Changelog: none (<why>)' line in "
                            "these commits' messages: " + ", ".join(c[:7] for c in unexplained))
    # 2. the converted data's revision
    rev0, rev1 = revision(base, "W3D_DATA_REVISION"), revision(head, "W3D_DATA_REVISION")
    min0, min1 = revision(base, "W3D_MIN_DATA_REVISION"), revision(head, "W3D_MIN_DATA_REVISION")
    if touches(changed, CONVERTER_OUTPUT) and rev0 == rev1:
        unexplained = [c for c, msg in commits_touching(CONVERTER_OUTPUT) if not re.search(r"^Reconvert: not needed", msg, re.M)]
        if unexplained:
            problems.append(f"converter output files changed but W3D_DATA_REVISION stayed {rev1}; raise W3D_DATA_REVISION and "
                            "W3D_MIN_DATA_REVISION in common/w3d_format.h (the client then asks the player to reconvert), or put a "
                            "'Reconvert: not needed (<why>)' line in these commits' messages: " + ", ".join(c[:7] for c in unexplained))
    # 3. a reconversion is announced in the changelog
    if min0 is not None and min1 is not None and min1 > min0:
        newest = re.search(r'kChangelog\[\] = \{\s*\{"([^"]*)", "([^"]*)"', git("show", f"{head}:{CHANGELOG}"))
        if not newest or "reconvert" not in (newest.group(1) + newest.group(2)).lower():
            problems.append(f"W3D_MIN_DATA_REVISION went from {min0} to {min1}: the newest changelog entry must tell players to reconvert")
    if problems:
        print("Release rules (CLAUDE.md, docs/DEVELOPMENT.md):")
        for p in problems:
            print(" - " + p)
        return 1
    print(f"release rules ok ({len(commits)} commits, {len(changed)} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
