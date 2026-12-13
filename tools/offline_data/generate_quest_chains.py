#!/usr/bin/env python3
"""Compile the approved 36 recruitment-chain drafts into static quest text.

The Markdown is kept beside the supplied vault ZIP. This generator deliberately
retains every objective as written; assigning gameplay triggers is a separate
step and must not silently turn a rescue or defense into a generic kill.
"""

from pathlib import Path
import argparse
import json
import re
import zipfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "docs/design-vault/VitaWoW_Complete_Vault_with_Quest_Chains.zip"
OUTPUT = ROOT / "net/offline/offline_quest_chains.hpp"


def field(section: str, heading: str) -> str:
    match = re.search(r"(?ms)^### " + re.escape(heading) + r"\s*\n(.*?)(?=^### |\Z)", section)
    if not match:
        raise ValueError(f"missing {heading}")
    return match.group(1).strip()


def read_chains():
    with zipfile.ZipFile(SOURCE) as archive:
        files = sorted(name for name in archive.namelist()
                       if re.search(r"/Companions/Quest Chains/\d\d - [^/]+\.md$", name))
        texts = [(name, archive.read(name).decode("utf-8")) for name in files]
    if len(texts) != 36:
        raise ValueError(f"expected 36 character files, found {len(texts)}")
    stages = []
    for expected_id, (path, body) in enumerate(texts, 1):
        filename = path.rsplit("/", 1)[-1]
        if int(filename[:2]) != expected_id:
            raise ValueError(f"nonsequential companion number: {filename}")
        name = re.search(r"(?m)^# (.+)$", body).group(1)
        faction = re.search(r"(?m)^\*\*Faction:\*\* (.+)$", body).group(1).strip()
        region = re.search(r"(?m)^\*\*Region:\*\* (.+)$", body).group(1).strip()
        level = int(re.search(r"(?m)^\*\*Proposed companion starting level:\*\* (\d+)", body).group(1))
        parts = list(re.finditer(r"(?m)^## ([123])\. ([^\r\n]+)$", body))
        if len(parts) != 3:
            raise ValueError(f"expected three quests in {filename}, found {len(parts)}")
        for index, match in enumerate(parts):
            section = body[match.end():parts[index + 1].start() if index < 2 else len(body)]
            quest_level = int(re.search(r"\*\*Quest level:\*\* (\d+)", section).group(1))
            giver = re.search(r"\*\*Giver / return point:\*\* ([^\r\n]+)", section).group(1).strip()
            objectives = [line[2:].strip() for line in field(section, "Objectives").splitlines() if line.startswith("- ")]
            if not 2 <= len(objectives) <= 5:
                raise ValueError(f"unexpected objective count in {filename} quest {index + 1}")
            reward = field(section, "Reward")
            if index == 2 and "permanently recruit" not in reward:
                raise ValueError(f"final quest lacks recruitment reward: {filename}")
            stages.append({
                "companion_id": expected_id, "stage": index + 1, "name": name,
                "faction": faction, "region": region, "companion_level": level,
                "quest_level": quest_level, "title": match.group(2).strip(),
                "giver": giver, "description": field(section, "Quest description"),
                "objectives": objectives, "progress": field(section, "Quest in progress"),
                "completion": field(section, "Quest completion"), "reward": reward,
            })
    if len(stages) != 108:
        raise ValueError(f"expected 108 quests, found {len(stages)}")
    return stages


def cpp_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def objective_mode(text: str):
    verb = text.split()[0].lower()
    lower = text.lower()
    if verb == "strike" and "names from the register" in lower:
        kind = 0  # alter a register, rather than attack a creature
    elif verb == "move" and "supply bundles" in lower:
        kind = 0  # carry supplies to a marked cache
    elif verb == "repel" and "waves" in lower:
        kind = 3  # survive an attack wave encounter
    elif verb == "clear" and "predators" in lower:
        kind = 1  # defeat the shelter predators
    elif verb in {"defeat", "subdue", "repel", "strike"}:
        kind = 1  # combat
    elif verb in {"recover", "collect", "retrieve", "gather"}:
        kind = 4  # quest-owned item acquisition
    elif verb in {"destroy", "disable", "disarm", "remove", "clear", "break", "seal"}:
        kind = 5  # destructive interaction
    elif verb in {"deliver", "return", "report", "signal", "speak", "confirm"}:
        kind = 6  # dialogue/contact objective
    elif verb in {"escort", "lead", "guide", "move", "rescue"}:
        kind = 2  # escorted movement
    elif verb in {"defend", "protect", "hold", "ensure"}:
        kind = 3  # defended encounter
    else:
        kind = 0  # world interaction or evidence collection
    number = re.search(r"\b(\d+)\b", text)
    count = min(20, int(number.group(1))) if number else 1
    # A named leader followed by N adds describes N+1 targets, unlike
    # "N enemies including the leader", which already counts the leader.
    if kind == 1 and verb == "defeat" and not re.match(r"^Defeat \d+ ", text):
        adds = re.search(r"\band (\d+) (?:pursuing |lesser )?(?:guards|hunters|predators|pursuers)\b", lower)
        if adds:
            count = min(20, int(adds.group(1)) + 1)
    return kind, count


def objective_label(text: str) -> str:
    if not text:
        return ""
    verb = text.split()[0].lower()
    if verb in {"deliver", "return", "report"} and " to " in text:
        label = text.rsplit(" to ", 1)[-1].strip().rstrip(".")
        return label[:1].upper() + label[1:]
    label = re.sub(r"^[A-Za-z]+\s+(?:\d+\s+)?", "", text).strip().rstrip(".")
    label = re.sub(r"^(?:the|a|an)\s+", "", label, flags=re.IGNORECASE)
    label = re.split(r"\s+(?:from|near|through|before|after|while|including|leading|toward)\s+", label, 1,
                     flags=re.IGNORECASE)[0]
    return label[:1].upper() + label[1:] if label else text


def generate(stages):
    lines = [
        "// Generated by tools/offline_data/generate_quest_chains.py; do not edit.",
        "#pragma once", "#include <cstdint>",
        "// 0 interaction, 1 combat, 2 escort, 3 defense, 4 quest item, 5 destructive prop, 6 NPC contact.",
        "struct QuestChainObjective { const char *text, *label; uint8_t kind, count; };",
        "struct QuestChainStage {",
        "    uint8_t companionId, stage; uint16_t questLevel, companionLevel;",
        "    const char *name, *faction, *region, *title, *giver, *description;",
        "    const char *progress, *completion, *reward;",
        "    uint8_t objectiveCount; QuestChainObjective objectives[5];",
        "};",
        "inline const QuestChainStage kQuestChainStages[108] = {",
    ]
    for stage in stages:
        strings = [stage[key] for key in ("name", "faction", "region", "title", "giver", "description", "progress", "completion", "reward")]
        objs = stage["objectives"] + [""] * (5 - len(stage["objectives"]))
        lines.append("    {" + ", ".join(map(str, (stage["companion_id"], stage["stage"], stage["quest_level"], stage["companion_level"]))) + ",")
        lines.append("     " + ", ".join(map(cpp_string, strings)) + ",")
        encoded = []
        for obj in objs:
            kind, count = objective_mode(obj) if obj else (0, 0)
            encoded.append("{" + cpp_string(obj) + ", " + cpp_string(objective_label(obj)) +
                           f", {kind}, {count}" + "}")
        lines.append("     " + str(len(stage["objectives"])) + ", {" + ", ".join(encoded) + "}},")
    lines += ["};", ""]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="verify that the checked-in header matches the Markdown")
    args = parser.parse_args()
    text = generate(read_chains())
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding="utf-8") != text:
            raise SystemExit("quest-chain header is stale; run generate_quest_chains.py")
    else:
        OUTPUT.write_text(text, encoding="utf-8")
    print("36 companions, 108 authored quest stages verified")


if __name__ == "__main__":
    main()
