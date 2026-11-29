# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic controls for the production compilation database admission checks."""
import importlib.util
import json
from pathlib import Path
import shlex
import sys
import tempfile
import unittest
from unittest.mock import patch


spec = importlib.util.spec_from_file_location("sonar_db", Path(__file__).with_name("validate-compile-commands.py"))
db = importlib.util.module_from_spec(spec)
spec.loader.exec_module(db)


class CompileCommands(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="swara sonar ")
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name)
        self.source, self.build, self.juce = root / "source", root / "build", root / "JUCE"
        self.compiler = self.write(root / "clang++-21")
        self.compiler.chmod(0o755)
        self.units = {}
        self.entries = []
        self.deps = ""
        for unit, headers in db.WITNESSES.items():
            path = self.write(self.source / unit)
            obj = f"CMakeFiles/SwaraXT.dir/{unit}.o"
            self.write(self.build / obj)
            self.units[unit] = obj
            command = [str(self.compiler), "-DNDEBUG", "-DSWARAXT_USE_AVRLIB_HD_VOICE=1", "-std=c++17",
                       "-I" + str(self.source / "Source"), "-I" + str(self.source / db.PORT / "include_first"),
                       "-I" + str(self.source / db.PORT / "adapted"), "-o", obj, "-c", str(path)]
            self.entries.append({"directory": str(self.build), "file": str(path), "output": obj,
                                 "arguments": command})
            deps = [path, *(self.write(self.source / h) for h in headers)]
            deps.extend(self.write(self.build / "generated" / h) for h in db.GENERATED_HEADERS.get(unit, ()))
            if unit == "Source/Plugin/PluginProcessor.cpp":
                deps.append(self.write(self.juce / "modules/juce_core/juce_core.h"))
            self.deps += f"{obj}: #deps {len(deps)}, deps mtime 123 (VALID)\n"
            self.deps += "".join(f"    {p}\n" for p in deps) + "\n"

    @staticmethod
    def write(path):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("fixture\n")
        return path

    def commands(self):
        return db.production_commands(self.entries, self.source, self.build, {self.compiler})

    def headers(self):
        return db.header_evidence(self.units, self.source, self.build, self.juce, self.deps)

    def test_accepts_shipping_database_and_ninja_dependencies(self):
        entry = self.entries[0]
        entry["command"] = shlex.join(entry.pop("arguments"))
        self.assertEqual(self.commands(), self.units)
        sources, generated = self.headers()
        self.assertIn(f"{db.PORT}/include_first/avrlib_hd/oscillator.h", sources)
        self.assertEqual(set(generated), {"JuceHeader.h", "BuiltinTunings.h", "BinaryData.h"})

    def test_empty_or_invalid_database(self):
        for invalid in ([], {}, None, "not entries"):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                db.production_commands(invalid, self.source, self.build, {self.compiler})

    def test_rejects_untrusted_compiler_even_with_clang_in_arguments(self):
        self.entries[0]["arguments"][0] = sys.executable
        self.entries[0]["arguments"].append("-DTOOL=clang++-21")
        with self.assertRaisesRegex(ValueError, "expected pinned Clang"):
            self.commands()

    def test_rejects_overridden_standard(self):
        self.entries[0]["arguments"].append("-std=c++20")
        with self.assertRaisesRegex(ValueError, "effective C\\+\\+17"):
            self.commands()

    def test_rejects_test_profile(self):
        self.entries[0]["arguments"].remove("-DSWARAXT_USE_AVRLIB_HD_VOICE=1")
        with self.assertRaisesRegex(ValueError, "HD voice"):
            self.commands()

    def test_rejects_missing_includes(self):
        self.entries[0]["arguments"].remove("-I" + str(self.source / db.PORT / "adapted"))
        with self.assertRaisesRegex(ValueError, "include directories"):
            self.commands()

    def test_rejects_wrong_source(self):
        self.entries[0]["arguments"][-1] = self.entries[1]["file"]
        with self.assertRaisesRegex(ValueError, "compile argument"):
            self.commands()

    def test_rejects_duplicate_entry(self):
        self.entries.append(self.entries[0])
        with self.assertRaisesRegex(ValueError, "duplicate shipping TU"):
            self.commands()

    def test_rejects_omitted_engine(self):
        self.entries = [e for e in self.entries if e["file"] != str(self.source / db.ENGINE)]
        with self.assertRaisesRegex(ValueError, "missing shipping translation units"):
            self.commands()

    def test_rejects_unbuilt_object(self):
        (self.build / self.entries[0]["output"]).unlink()
        with self.assertRaisesRegex(ValueError, "missing built object"):
            self.commands()

    def test_checks_compiled_translation_units_beyond_named_witnesses(self):
        self.write(self.build / "CMakeFiles/SwaraXT.dir/Source/Other.cpp.o")
        with self.assertRaisesRegex(ValueError, "compiled shipping objects"):
            self.commands()

    def test_rejects_unreached_header_even_if_in_tree(self):
        hdr = f"{db.PORT}/include_first/avrlib_hd/mod_matrix.h"
        self.deps = self.deps.replace("    " + str(self.source / hdr) + "\n", "")
        with self.assertRaisesRegex(ValueError, "mod_matrix"):
            self.headers()

    def test_rejects_juce_header_from_another_checkout(self):
        self.deps = self.deps.replace(str(self.juce / "modules/juce_core"), "/other/modules/juce_core")
        with self.assertRaisesRegex(ValueError, "juce_core"):
            self.headers()

    def test_rejects_missing_generated_header(self):
        (self.build / "generated/BuiltinTunings.h").unlink()
        with self.assertRaisesRegex(ValueError, "BuiltinTunings"):
            self.headers()

    def test_rejects_stale_dependencies(self):
        self.deps = self.deps.replace("(VALID)", "(STALE)", 1)
        with self.assertRaisesRegex(ValueError, "stale"):
            self.headers()

    def test_checkout_revisions_rejects_dependency_drift(self):
        def head(argv, cwd):
            if argv[1:3] == ["rev-parse", "--show-toplevel"]:
                return str(cwd)
            if cwd == self.juce:
                return db.juce_revision("Linux")
            return "incorrect" if cwd.name == "avrlib" else "base"
        with patch.object(db, "capture", head), self.assertRaisesRegex(ValueError, "avrlib"):
            db.checkout_revisions(self.source, self.juce)

    def test_main_reports_exact_compiler_and_build_provenance(self):
        db_path = self.build / "compile_commands.json"
        db_path.write_text(json.dumps(self.entries))
        (self.build / "CMakeCache.txt").write_text(
            "CMAKE_GENERATOR:INTERNAL=Ninja\nCMAKE_BUILD_TYPE:STRING=Release\n"
            f"CMAKE_HOME_DIRECTORY:INTERNAL={self.source}\nSWARAXT_JUCE_DIR:PATH={self.juce}\n")
        cmd = [str(db.__file__), str(db_path), "--source", str(self.source), "--juce", str(self.juce)]
        def command(args, cwd):
            if args[0] == "ninja":
                return self.deps
            if args[0] == "clang++-21":
                return "Ubuntu clang version 21.1.0"
            return str(cwd) if "--show-toplevel" in args else db.juce_revision("Linux")
        with patch.object(sys, "argv", cmd), patch.object(db, "capture", command), \
                patch.object(db.shutil, "which", return_value=str(self.compiler)), patch("builtins.print") as emit:
            db.main()
        manifest = json.loads(emit.call_args.args[0])
        self.assertEqual(manifest["production_tu_count"], len(self.entries))
        self.assertEqual(set(manifest["revisions"]), {"source", "JUCE", "shruthi-1", "avrlib"})


if __name__ == "__main__":
    unittest.main()
