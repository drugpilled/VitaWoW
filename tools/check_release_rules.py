#!/usr/bin/env python3
"""The release rules every change must follow, whoever makes it (CLAUDE.md, docs/DEVELOPMENT.md "Release rules"):

1. Changelog: a change to what players get (game/source, net outside the tests, common, converter/src, data) updates
   game/source/changelog.hpp in the same push or pull request. A change players never see (a refactor, a tool or test
   fix) says so with a "Changelog: none (<why>)" line in each such commit's message.
2. Reconversion: a change to the converter's output (converter/src, common/w3d_format.h) raises W3D_DATA_REVISION and
   W3D_MIN_DATA_REVISION in common/w3d_format.h, so the client tells the player "Your converted game data is outdated.
   Please reconvert". A converter change that leaves the output as it was says so with a "Reconvert: not needed (<why>)"
   line in each such commit's message.
3. A pull request's description has a line "Reconvert needed: yes" or "Reconvert needed: no" (exactly one), and it
   says yes when W3D_MIN_DATA_REVISION goes up. A "yes" also carries exactly one scope line: a small reconvert
   (one data category or a subset of the packs) ships an update script in the same PR and says
   "Reconvert scope: small (script: tools/windows/update-<thing>-vita.cmd)"; a reconvert that changes
   everything says "Reconvert scope: full (<why>)" and needs no script.
4. AGENTS.md and CLAUDE.md hold the same rules (agents read one or the other).

Pull-request labels opt out like the commit lines: "no-player-impact" for rule 1, "no-reconvert" for rule 2.

    python3 tools/check_release_rules.py <base> <head>      (git revisions; CI passes the push's or the PR's range)

CI also sets PR_LABELS (comma-separated) and PR_BODY for pull requests.
"""
import os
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
    if set(base) == {"0"} or subprocess.run(["git", "cat-file", "-e", f"{base}^{{commit}}"], capture_output=True).returncode:
        base = f"{head}~1"   # (a new branch, or a force push whose old tip is gone: check the last commit)
    is_pr = "PR_BODY" in os.environ
    labels = {l.strip() for l in os.environ.get("PR_LABELS", "").split(",") if l.strip()}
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
    if touches(changed, PLAYER_FACING, NOT_PLAYER_FACING) and CHANGELOG not in changed and "no-player-impact" not in labels:
        unexplained = [c for c, msg in commits_touching(PLAYER_FACING, NOT_PLAYER_FACING) if not re.search(r"^Changelog: none", msg, re.M)]
        if unexplained:
            problems.append(f"player-facing files changed but {CHANGELOG} did not; add an entry, or put a 'Changelog: none (<why>)' line in "
                            "these commits' messages: " + ", ".join(c[:7] for c in unexplained))
    # 2. the converted data's revision
    rev0, rev1 = revision(base, "W3D_DATA_REVISION"), revision(head, "W3D_DATA_REVISION")
    min0, min1 = revision(base, "W3D_MIN_DATA_REVISION"), revision(head, "W3D_MIN_DATA_REVISION")
    if touches(changed, CONVERTER_OUTPUT) and (rev0 == rev1 or min0 == min1) and "no-reconvert" not in labels:
        unexplained = [c for c, msg in commits_touching(CONVERTER_OUTPUT) if not re.search(r"^Reconvert: not needed", msg, re.M)]
        if unexplained:
            problems.append(f"converter output files changed but W3D_DATA_REVISION ({rev0}->{rev1}) and W3D_MIN_DATA_REVISION ({min0}->{min1}) did not both go up; raise W3D_DATA_REVISION and "
                            "W3D_MIN_DATA_REVISION in common/w3d_format.h (the client then asks the player to reconvert), or put a "
                            "'Reconvert: not needed (<why>)' line in these commits' messages: " + ", ".join(c[:7] for c in unexplained))
    # 3. the pull request says whether a reconvert is needed
    if is_pr:
        answers = re.findall(r"^\s*Reconvert needed:\s*(yes|no)\b", os.environ["PR_BODY"], re.M | re.I)
        if len(answers) != 1:
            problems.append("the pull request description needs exactly one line 'Reconvert needed: yes' or 'Reconvert needed: no' "
                            "(see .github/pull_request_template.md)")
        elif min0 is not None and min1 is not None and min1 > min0 and answers[0].lower() != "yes":
            problems.append(f"W3D_MIN_DATA_REVISION went from {min0} to {min1}: the description must say 'Reconvert needed: yes'")
        if len(answers) == 1 and answers[0].lower() == "yes":
            scopes = re.findall(r"^\s*Reconvert scope:\s*(small|full)\b\s*(?:\(([^)]*)\))?", os.environ["PR_BODY"], re.M | re.I)
            if len(scopes) != 1:
                problems.append("the pull request needs a reconvert but does not say its scope: add exactly one line "
                                "'Reconvert scope: small (script: tools/windows/update-<thing>-vita.cmd)' (one data category "
                                "or a subset of the packs, update script shipped in this PR) or "
                                "'Reconvert scope: full (<why everything changes>)'")
            elif scopes[0][0].lower() == "small":
                m = re.search(r"script:\s*([\w./-]+)", scopes[0][1] or "")
                if not m:
                    problems.append("'Reconvert scope: small' must name the update script: "
                                    "'Reconvert scope: small (script: tools/windows/update-<thing>-vita.cmd)'")
                elif subprocess.run(["git", "cat-file", "-e", f"{head}:{m.group(1)}"], capture_output=True).returncode:
                    problems.append(f"the named update script {m.group(1)} is not in this pull request; ship it in the same PR")
            elif not (scopes[0][1] or "").strip():
                problems.append("'Reconvert scope: full' must say why everything changes: 'Reconvert scope: full (<why>)'")
    # 5. one set of rules for every agent
    try:
        if git("show", f"{head}:CLAUDE.md") != git("show", f"{head}:AGENTS.md"):
            problems.append("CLAUDE.md and AGENTS.md differ; keep them identical")
    except subprocess.CalledProcessError:
        problems.append("CLAUDE.md or AGENTS.md is missing")
    if problems:
        print("Release rules (CLAUDE.md, CONTRIBUTING.md):")
        for p in problems:
            print(" - " + p)
        return 1
    print(f"release rules ok ({len(commits)} commits, {len(changed)} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
