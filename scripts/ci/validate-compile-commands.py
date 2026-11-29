#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify SWARA's Clang Release compilation database and compiled header dependencies."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys

from common import juce_revision


PORT = "Source/Engine/ShruthiPort"
ENGINE = "Source/Engine/SwaraXtEngine.cpp"
VOICE = f"{PORT}/adapted/shruthi/voice.cc"
PART = f"{PORT}/adapted/shruthi/part.cc"

# Anchor each subsystem to its shipping translation unit. Some DSP is header-only.
WITNESSES = {
    "Source/Plugin/PluginProcessor.cpp": ["Source/Plugin/PluginProcessor.h"],
    "Source/Plugin/PluginEditor.cpp": ["Source/Plugin/PluginEditor.h"],
    "Source/Plugin/SwaraXtParameterLayout.cpp": [],
    "Source/Plugin/ShruthiFactoryPresets.cpp": [],
    "Source/Ui/SwaraXtLookAndFeel.cpp": [],
    ENGINE: ["Source/Engine/SwaraXtEngine.h", "Source/Engine/SequencerMidiRoute.h",
             "Source/Engine/MidiOutputCapacity.h", "Source/Engine/SampleRate/InternalSampleQueue.h",
             "Source/Engine/SampleRate/PolyphaseFirResampler.h", "Source/Engine/Filter/ShruthiSvf2p.h",
             "Source/Engine/Filter/Circuit/DualSvfAnalogBoard.h", "Source/Tuning/PublishedTuning.h"],
    "Source/Engine/Filter/SwaraXtFilter.cpp": ["Source/Engine/Filter/Circuit/Ir3109BoardCore.h"],
    "Source/Engine/DspBoard/BoardEffects.cpp": ["Source/Engine/DspBoard/BoardArithmetic.h"],
    "Source/Engine/DspBoard/BoardProcessor.cpp": [],
    "Source/Engine/SampleRate/HostResampler.cpp": [],
    "Source/Tuning/TuningTable.cpp": [],
    VOICE: [f"{PORT}/include_first/avrlib_hd/{name}.h" for name in ("voice", "oscillator", "mod_matrix", "envelope")],
    PART: [f"{PORT}/adapted/shruthi/lfo.h", f"{PORT}/include_first/avrlib/op.h", "Source/Engine/MidiInputTuning.h",
           "third_party/shruthi-1/shruthi/resources.h", "third_party/shruthi-1/avrlib/base.h"],
    f"{PORT}/adapted/shruthi/midi_dispatcher.cc": [],
    f"{PORT}/host/audio_out.cc": [],
}
GENERATED_HEADERS = {
    ENGINE: ("BuiltinTunings.h",),
    "Source/Plugin/PluginProcessor.cpp": ("JuceHeader.h",),
    "Source/Ui/SwaraXtLookAndFeel.cpp": ("BinaryData.h",),
}


def capture(argv, cwd):
    return subprocess.check_output(argv, cwd=cwd, text=True).strip()


def path_values(flags, option):
    """Extract attached and separate -I/-D/-o option operands."""
    values = []
    for index, arg in enumerate(flags):
        if arg == option:
            if index + 1 == len(flags):
                raise ValueError(f"missing operand for {arg}")
            values.append(flags[index + 1])
        elif arg.startswith(option):
            values.append(arg[len(option):])
    return values


def checkout_revisions(source, juce):
    def rev(repo, ref="HEAD"):
        return capture(["git", "rev-parse", "--verify", ref], repo)

    if rev(juce) != juce_revision("Linux"):
        raise ValueError("JUCE revision differs from the native Linux qualification pin")
    deps = {"JUCE": rev(juce), "source": rev(source)}
    parent = source
    for child in ("third_party/shruthi-1", "avrlib"):
        pinned = rev(parent, f"HEAD:{child}")
        parent = parent / child
        if rev(parent) != pinned or Path(capture(["git", "rev-parse", "--show-toplevel"], parent)).resolve() != parent:
            raise ValueError(f"dependency checkout differs from its gitlink: {child}")
        deps[parent.name] = pinned
    return deps


def production_commands(entries, source, build, compilers):
    if not isinstance(entries, list) or not entries:
        raise ValueError("empty or invalid compilation database")
    units = {}
    target = build / "CMakeFiles/SwaraXT.dir"
    for n, entry in enumerate(entries):
        directory = Path(entry["directory"])
        if not directory.is_absolute() or not directory.is_dir():
            raise ValueError(f"entry {n}: invalid working directory {directory}")
        file = (directory / entry["file"]).resolve()
        if not file.is_file():
            raise ValueError(f"missing source {file}")
        flags = entry["arguments"] if "arguments" in entry else shlex.split(entry["command"])
        if not isinstance(flags, list) or not flags or not all(isinstance(arg, str) for arg in flags):
            raise ValueError(f"entry {n}: invalid compiler invocation")
        compiler = shutil.which(flags[0])
        if compiler is None or Path(compiler).resolve() not in compilers:
            raise ValueError(f"{file}: expected pinned Clang compiler, got {flags[0]}")
        if "-c" not in flags or (directory / flags[flags.index("-c") + 1]).resolve() != file:
            raise ValueError(f"compile argument does not name {file}")
        outputs = path_values(flags, "-o")
        if len(outputs) != 1:
            raise ValueError(f"{file}: expected one compiler output")
        obj = (directory / outputs[0]).resolve()
        if "output" in entry and obj != (directory / entry["output"]).resolve():
            raise ValueError(f"{file}: compiler output differs from database metadata")
        if not (file.is_relative_to(source / "Source") and obj.is_relative_to(target)):
            continue
        unit = file.relative_to(source).as_posix()
        standards = [flag for flag in flags if flag.startswith("-std=")]
        if not standards or standards[-1] not in ("-std=c++17", "-std=gnu++17"):
            raise ValueError(f"{unit}: expected effective C++17 mode")
        defines = set(path_values(flags, "-D"))
        if not {"SWARAXT_USE_AVRLIB_HD_VOICE=1", "NDEBUG"} <= defines:
            raise ValueError(f"{unit}: missing shipping HD voice or Release definition")
        includes = {(directory / item).resolve() for opt in ("-I", "-isystem") for item in path_values(flags, opt)}
        if not {source / "Source", source / PORT / "include_first", source / PORT / "adapted"} <= includes:
            raise ValueError(f"{unit}: missing shipping source/include directories")
        if not obj.is_file() or obj.stat().st_size == 0 or unit in units:
            raise ValueError(f"missing built object or duplicate shipping TU for {unit}")
        units[unit] = obj.relative_to(build).as_posix()
    missing = set(WITNESSES) - units.keys()
    if missing:
        raise ValueError(f"missing shipping translation units: {sorted(missing)}")
    compiled = {obj.relative_to(build).as_posix() for obj in (target / "Source").rglob("*.o")}
    if compiled != set(units.values()):
        raise ValueError("compiled shipping objects differ from the compilation database")
    return units


def header_evidence(units, source, build, juce, output):
    # Ninja recorded these compiler-generated dependencies when it built the objects.
    deps = {}
    current = None
    for line in output.splitlines():
        if line.startswith("    ") and current is not None:
            deps[current].add((build / line.strip()).resolve())
        elif line:
            match = re.fullmatch(r"(.+): #deps \d+, deps mtime \d+ \(VALID\)", line)
            if not match:
                raise ValueError(f"invalid or stale Ninja dependency entry: {line}")
            current = match[1]
            deps[current] = set()
    generated = {}
    files = set()
    for unit, obj in units.items():
        seen = deps.get(obj, set())
        required = [source / unit, *(source / h for h in WITNESSES.get(unit, []))]
        if unit == "Source/Plugin/PluginProcessor.cpp":
            required.append(juce / "modules/juce_core/juce_core.h")
        missing = [f for f in required if f not in seen or not f.is_file()]
        if missing:
            raise ValueError(f"missing compiled source/header dependency in {unit}: {missing}")
        files.update(p.relative_to(source).as_posix() for p in seen if p.is_relative_to(source / "Source"))
        for header in GENERATED_HEADERS.get(unit, ()):
            matches = [p for p in seen if p.name == header and p.is_relative_to(build) and p.is_file() and p.stat().st_size]
            if len(matches) != 1:
                raise ValueError(f"{unit}: missing or ambiguous built dependency {header}")
            generated[header] = matches[0].relative_to(build).as_posix()
    return sorted(files), generated


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database", type=Path)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--juce", type=Path, required=True)
    args = parser.parse_args()
    source, juce, db = args.source.resolve(), args.juce.resolve(), args.database.resolve()
    build = db.parent
    cache = {}
    for line in (build / "CMakeCache.txt").read_text().splitlines():
        match = re.match(r"^(\w+):\w+=(.*)$", line)
        if match:
            cache[match[1]] = match[2]
    for key, value in {"CMAKE_GENERATOR": "Ninja", "CMAKE_BUILD_TYPE": "Release",
                       "CMAKE_HOME_DIRECTORY": str(source), "SWARAXT_JUCE_DIR": str(juce)}.items():
        if cache.get(key) != value:
            raise ValueError(f"{key} must be {value}, got {cache.get(key)}")
    compilers = set()
    for name in ("clang-21", "clang++-21"):
        executable = shutil.which(name)
        if not executable:
            raise ValueError(f"missing qualification compiler {name}")
        compilers.add(Path(executable).resolve())
    version = capture(["clang++-21", "--version"], build).splitlines()[0]
    if not re.search(r"\bclang version 21\.", version):
        raise ValueError(f"unexpected compiler version: {version}")
    entries = json.loads(db.read_text())
    units = production_commands(entries, source, build, compilers)
    deps = capture(["ninja", "-t", "deps", *units.values()], build)
    observed, generated = header_evidence(units, source, build, juce, deps)
    print(json.dumps({"revisions": checkout_revisions(source, juce), "compiler": version,
                      "database_sha256": hashlib.sha256(db.read_bytes()).hexdigest(), "database_entries": len(entries),
                      "built_production_translation_units": sorted(units), "production_tu_count": len(units),
                      "compiled_project_sources_and_headers": observed, "generated_headers": generated}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, IndexError, TypeError, subprocess.CalledProcessError) as error:
        sys.exit(f"Compilation database validation failed: {error}")
