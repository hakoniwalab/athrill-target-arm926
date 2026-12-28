#!/usr/bin/env python3
"""Tests of tools/hako.py (no build, no network)."""
from __future__ import annotations

import importlib.util
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True
SPEC = importlib.util.spec_from_file_location("athrill_arm926_hako", Path(__file__).with_name("hako.py"))
assert SPEC is not None and SPEC.loader is not None
hako = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = hako
SPEC.loader.exec_module(hako)


class HakoTest(unittest.TestCase):
    def setUp(self) -> None:
        environment = mock.patch.dict(os.environ, clear=True)
        environment.start()
        self.addCleanup(environment.stop)
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve() / "athrill-target-arm926"
        self.root.mkdir()

    def context(self, platform_name: str, text: str = "version: 1\n") -> "hako.BuildContext":
        manifest = self.root / "hakoniwa-build.yaml"
        manifest.write_text(text, encoding="utf-8")
        with mock.patch.object(hako, "_host_platform", return_value=(platform_name, "x64")):
            return hako.create_context(manifest, self.root)

    def test_manifest_of_the_repository_is_the_default(self) -> None:
        manifest = Path(__file__).resolve().parents[1] / "hakoniwa-build.yaml"
        self.assertEqual(hako.resolve_config(hako.load_simple_yaml(manifest)), hako.DEFAULT_CONFIG)

    def test_unknown_key_is_an_error(self) -> None:
        with self.assertRaises(hako.ConfigError):
            self.context("linux", "version: 1\nfeatures:\n  jit: true\n")

    def test_windows_is_unsupported_and_other_hosts_use_their_compiler(self) -> None:
        with self.assertRaisesRegex(hako.ConfigError, "Windows is not supported yet"):
            hako.configure_command(self.context("windows"))
        for name in ("macos", "linux"):
            command = hako.configure_command(self.context(name))
            self.assertNotIn("CMAKE_TOOLCHAIN_FILE", "\n".join(command))
            self.assertIn(f"-DATHRILL_DEVICE_YAML_SOURCE_DIR={self.root.parent / 'libyaml'}", command)
            self.assertIn("-DATHRILL_ENABLE_MULTI_INSTANCE=OFF", command)
            self.assertIn("-DATHRILL_BUILD_CPU_MODULE=OFF", command)

    def test_cpu_module_requires_multi_instance(self) -> None:
        with self.assertRaises(hako.ConfigError):
            self.context("linux", "features:\n  cpu_module: true\n")
        ctx = self.context("linux", "features:\n  multi_instance: true\n  cpu_module: true\n")
        command = hako.configure_command(ctx)
        self.assertIn("-DATHRILL_ENABLE_MULTI_INSTANCE=ON", command)
        self.assertIn("-DATHRILL_BUILD_CPU_MODULE=ON", command)

    def test_robot_runtime_builds_and_installs_the_plugin(self) -> None:
        self.assertNotIn("ROBOT_RUNTIME", "\n".join(hako.configure_command(self.context("linux"))))
        ctx = self.context("linux", "features:\n  robot_runtime: true\n")
        prefix = self.root / "prefix"
        command = hako.configure_command(ctx, prefix)
        self.assertIn("-DATHRILL_DEVICE_WITH_ROBOT_RUNTIME=ON", command)
        self.assertIn(f"-DCMAKE_PREFIX_PATH={prefix}", command)
        self.assertIn('  - path: "lib/athrill_ev3.so"', hako.write_receipt(ctx, prefix).read_text(encoding="utf-8"))

    def test_recipe_overrides_the_sibling_roots(self) -> None:
        with mock.patch.dict(os.environ, ATHRILL_DEVICE_ROOT=str(self.root / "device")):
            ctx = self.context("linux")
        self.assertEqual(ctx.siblings["athrill_device"], self.root / "device")

    def test_smoke_asks_for_the_output_and_the_clock_limit(self) -> None:
        expected = hako.HELLO
        output = f"{expected}\nEXIT for timeout({hako.SMOKE_CLOCKS}).\n"
        self.assertIsNone(hako.smoke_problem(output, expected, 1))
        self.assertIsNotNone(hako.smoke_problem(output, expected, 0))
        self.assertIsNotNone(hako.smoke_problem(output.replace("ARM926", "ARM925"), expected, 1))
        self.assertIsNotNone(hako.smoke_problem(f"{expected}\n{output}", expected, 1))
        self.assertIsNotNone(hako.smoke_problem(output.replace("EXIT", ""), expected, 1))

    def test_install_replaces_the_file_instead_of_overwriting_it(self) -> None:
        source, destination = self.root / "new", self.root / "bin" / "program"
        source.write_text("new", encoding="utf-8")
        destination.parent.mkdir()
        destination.write_text("old", encoding="utf-8")
        with destination.open(encoding="utf-8") as old:
            hako.install_binary(source, destination)
            self.assertEqual(old.read(), "old")
        self.assertEqual(destination.read_text(encoding="utf-8"), "new")

    def test_receipt_names_the_sources_and_the_toolchain(self) -> None:
        text = hako.write_receipt(self.context("linux"), self.root / "prefix").read_text(encoding="utf-8")
        for line in ("  id: athrill-target-arm926", "  toolchain: host-default", "  target_arm926: true",
                     "  libyaml_commit: ", '  - path: "bin/athrill3-arm926"', '  - path: "bin/athrill3-arm926-boot"'):
            self.assertIn(line, text)


if __name__ == "__main__":
    unittest.main()
