"""Unit tests: python -m unittest discover -s tests"""

import importlib.util
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

import conda_smithy_action as core  # noqa: E402

_spec = importlib.util.spec_from_file_location("run_local", ROOT / "run-local.py")
run_local = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(run_local)


def ctx(platform="linux_64"):
    return core.Context(workspace=Path("/ws"), temp=Path("/tmp/x"), platform=platform)


class SelectorTests(unittest.TestCase):
    def test_platform_selectors(self):
        lin = core.selectors_for("linux_64")
        self.assertTrue(core.eval_selector("unix and linux", lin))
        self.assertFalse(core.eval_selector("osx or win", lin))
        self.assertTrue(core.eval_selector("not win", lin))
        self.assertTrue(core.eval_selector('target_platform == "linux-64"', lin))
        self.assertTrue(core.eval_selector("arm64", core.selectors_for("osx_arm64")))
        self.assertTrue(core.eval_selector("aarch64 and linux", core.selectors_for("linux_aarch64")))

    def test_rejects_unknown_and_code(self):
        sel = core.selectors_for("linux_64")
        with self.assertRaises(core.ActionError):
            core.eval_selector("linxu", sel)
        with self.assertRaises(core.ActionError):
            core.eval_selector("__import__('os')", sel)
        with self.assertRaises(core.ActionError):
            core.eval_selector("linux.real", sel)

    def test_resolve_conditionals(self):
        items = core.parse_list_input(
            "- a\n- if: linux\n  then: [b, c]\n  else: d\n- if: win\n  then: e\n- if: unix\n  then:\n    - if: osx\n      then: f\n      else: g\n",
            "x",
        )
        self.assertEqual(core.resolve_conditionals(items, core.selectors_for("linux_64")), ["a", "b", "c", "g"])
        self.assertEqual(core.resolve_conditionals(items, core.selectors_for("win_64")), ["a", "d", "e"])
        self.assertEqual(core.resolve_conditionals(items, core.selectors_for("osx_64")), ["a", "d", "f"])

    def test_scalar_list_input_split(self):
        self.assertEqual(core.parse_list_input('-DA=1 "-DB=x y"', "x"), ["-DA=1", "-DB=x y"])


class RecipeTests(unittest.TestCase):
    def test_jinja_escape_and_compilers(self):
        inputs = core.normalize_inputs(
            {
                "name": "pkg",
                "host-requirements": "- $[[ pin_compatible('numpy') ]]\n- if: unix\n  then: zlib\n",
                "build-env": "FOO: bar",
            }
        )
        r = core.build_recipe(inputs, ctx())
        self.assertEqual(r["requirements"]["build"][:3], ["${{ compiler('c') }}", "${{ compiler('cxx') }}", "${{ stdlib('c') }}"])
        self.assertIn("cmake", r["requirements"]["build"])
        self.assertEqual(r["requirements"]["host"][0], "${{ pin_compatible('numpy') }}")
        self.assertEqual(r["requirements"]["host"][1], {"if": "unix", "then": "zlib"})
        self.assertEqual(r["build"]["script"]["env"], {"FOO": "bar"})

    def test_no_compilers(self):
        inputs = core.normalize_inputs({"name": "pkg", "compilers": " ", "build-system": "script", "build-script": "true"})
        # a whitespace-only value counts as set -> no compilers
        self.assertEqual(core.build_recipe(inputs, ctx())["requirements"]["build"], [])

    def test_recipe_extra_merge(self):
        inputs = core.normalize_inputs({"name": "pkg", "recipe-extra": "build:\n  skip: [win]\nabout:\n  license: MIT\n"})
        r = core.build_recipe(inputs, ctx())
        self.assertEqual(r["build"], {"number": 0, "skip": ["win"]})
        self.assertEqual(r["about"]["license"], "MIT")

    def test_unknown_input(self):
        with self.assertRaises(core.ActionError):
            core.normalize_inputs({"name": "x", "cmake_args": "a"})


class RecipeFileTests(unittest.TestCase):
    def setUp(self):
        import tempfile

        self.tmp = tempfile.TemporaryDirectory()
        self.ws = Path(self.tmp.name)
        (self.ws / "src").mkdir()
        (self.ws / "conda").mkdir()
        self.ctx = core.Context(workspace=self.ws, temp=self.ws / "tmp", platform="linux_64")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, text, name="conda/recipe.yaml"):
        (self.ws / name).write_text(text)

    def test_loader_keeps_strings(self):
        self.write("package:\n  name: x\n  version: 1.10\nbuild:\n  number: 3\n  noarch: no\n")
        r = core.load_recipe_file(core.normalize_inputs({"recipe": "conda/recipe.yaml"}), self.ctx)
        self.assertEqual(r["package"]["version"], "1.10")
        self.assertEqual(r["build"]["number"], 3)
        self.assertEqual(r["build"]["noarch"], "no")

    def test_fill_in_missing(self):
        self.write(
            "context:\n  v: '2.0'\npackage:\n  name: mypkg\n  version: ${{ v }}\n"
            "requirements:\n  build: [pkg-config]\n  host:\n    - zlib\n    - if: linux\n      then: libusb\n"
        )
        inputs = core.normalize_inputs(
            {"recipe": "conda/recipe.yaml", "source-dir": "src", "host-requirements": "[eigen]", "build-env": "{A: b}"}
        )
        r = core.build_recipe(inputs, self.ctx, core.load_recipe_file(inputs, self.ctx))
        self.assertEqual(r["package"], {"name": "mypkg", "version": "${{ v }}"})
        self.assertEqual(r["source"]["path"], (self.ws / "src").resolve().as_posix())
        self.assertEqual(r["build"]["number"], 0)
        self.assertEqual(r["build"]["script"]["env"], {"A": "b"})
        b = r["requirements"]["build"]
        self.assertEqual(b[:2], ["${{ compiler('c') }}", "${{ compiler('cxx') }}"])
        self.assertIn("cmake", b)
        self.assertIn("pkg-config", b)
        self.assertEqual(r["requirements"]["host"], ["zlib", {"if": "linux", "then": "libusb"}, "eigen"])
        self.assertEqual(list(r), ["schema_version", "context", "package", "source", "build", "requirements"])

    def test_own_compilers_and_script_kept(self):
        self.write(
            "package: {name: p, version: '1'}\nsource: {path: ../src}\n"
            "build:\n  script: [make install]\nrequirements:\n  build: [\"${{ compiler('c') }}\", make]\n"
        )
        inputs = core.normalize_inputs({"recipe": "conda/recipe.yaml"})
        r = core.build_recipe(inputs, self.ctx, core.load_recipe_file(inputs, self.ctx))
        self.assertEqual(r["requirements"]["build"], ["${{ compiler('c') }}", "make"])  # no cmake/ninja/cxx added
        self.assertEqual(r["source"], {"path": "../src"})
        self.assertTrue(core.recipe_has_own_script(r))
        with self.assertRaises(core.ActionError):
            core.build_recipe(core.normalize_inputs({"recipe": "conda/recipe.yaml", "build-env": "{A: b}"}), self.ctx,
                              core.load_recipe_file(inputs, self.ctx))

    def test_name_optional_with_recipe_and_multi_output_rejected(self):
        core.normalize_inputs({"recipe": "r.yaml"})
        with self.assertRaises(core.ActionError):
            core.normalize_inputs({})
        self.write("recipe: {name: x}\noutputs: []\n")
        with self.assertRaises(core.ActionError):
            core.load_recipe_file(core.normalize_inputs({"recipe": "conda/recipe.yaml"}), self.ctx)

    def test_generate_copies_recipe_dir(self):
        self.write("package: {name: p, version: '1'}\n", "conda/my-recipe.yaml")
        (self.ws / "conda" / "variants.yaml").write_text("x: [1]\n")
        (self.ws / "conda" / "fix.patch").write_text("patch\n")
        inputs = core.normalize_inputs({"recipe": "conda/my-recipe.yaml", "source-dir": "src"})
        wd = self.ws / "feedstock"
        core.generate_feedstock(inputs, self.ctx, wd)
        names = sorted(p.name for p in (wd / "recipe").iterdir())
        self.assertEqual(names, ["build.sh", "fix.patch", "recipe.yaml", "variants.yaml"])

    def test_recipe_next_to_source_copies_only_variants(self):
        self.write("package: {name: p, version: '1'}\n", "src/recipe.yaml")
        (self.ws / "src" / "CMakeLists.txt").write_text("")
        inputs = core.normalize_inputs({"recipe": "src/recipe.yaml", "source-dir": "src"})
        wd = self.ws / "feedstock"
        core.generate_feedstock(inputs, self.ctx, wd)
        self.assertEqual(sorted(p.name for p in (wd / "recipe").iterdir()), ["build.sh", "recipe.yaml"])


class ToolVersionTests(unittest.TestCase):
    def test_default_unpinned_and_overrides(self):
        import tool_versions as tv

        self.assertEqual(tv.conda_specs(), list(tv.DEFAULT_TOOL_VERSIONS))
        specs = tv.conda_specs("rattler-build: 0.81.0\nconda-smithy=\">=2026.12\"  # hold\nvcstool: latest\n")
        self.assertIn("rattler-build=0.81.0", specs)
        self.assertIn("conda-smithy>=2026.12", specs)
        self.assertIn("vcstool", specs)
        with self.assertRaises(tv.ToolVersionError):
            tv.parse_overrides("nope: 1")
        self.assertTrue(tv.version_matches("0.81.0", "0.81"))
        self.assertFalse(tv.version_matches("0.82.0", "0.81"))
        self.assertTrue(tv.version_matches("0.82.0", "latest"))


class ScriptTests(unittest.TestCase):
    def test_cmake_multi_project(self):
        inputs = core.normalize_inputs(
            {
                "name": "pkg",
                "cmake-args": "- -DALL=1\n- if: win\n  then: -DWIN=1\n",
                "cmake-projects": "- path: a\n  test: false\n  cmake-args: [-DA=1]\n- b\n",
                "ctest-args": "[-E, foo]",
            }
        )
        sh = core.render_build_script(inputs, ctx("linux_64"), win=False)
        self.assertLess(sh.index('-S "$SRC_DIR/a"'), sh.index('-S "$SRC_DIR/b"'))
        self.assertEqual(sh.count("ctest "), 1)
        self.assertIn("-DA=1", sh)
        self.assertNotIn("-DWIN=1", sh)
        bat = core.render_build_script(inputs, ctx("win_64"), win=True)
        self.assertIn("-DWIN=1", bat)
        self.assertIn("%LIBRARY_PREFIX%", bat)
        self.assertIn("\r\n", bat)

    def test_colcon(self):
        inputs = core.normalize_inputs(
            {"name": "pkg", "build-system": "colcon", "colcon-install-subdir": "opt/x", "colcon-packages-ignore": "[a, b]",
             "activate-script": "echo hi"}
        )
        sh = core.render_build_script(inputs, ctx(), win=False)
        self.assertIn('"--install-base=$PREFIX/opt/x"', sh)
        self.assertIn("--packages-ignore a b", sh)
        self.assertNotIn("--packages-select", sh)
        self.assertIn('source "$PREFIX/opt/x/setup.sh"', sh)
        self.assertIn("activate.d", sh)

    def test_colcon_packages_select(self):
        inputs = core.normalize_inputs(
            {"name": "pkg", "build-system": "colcon",
             "colcon-packages-select": "[a, {if: win, then: b, else: c}]"}
        )
        sh = core.render_build_script(inputs, ctx(), win=False)
        self.assertEqual(sh.count("--packages-select a c"), 2)  # build and test
        bat = core.render_build_script(inputs, ctx("win_64"), win=True)
        self.assertIn("--packages-select a b", bat)

    def test_colcon_packages_up_to(self):
        inputs = core.normalize_inputs(
            {"name": "pkg", "build-system": "colcon", "colcon-packages-up-to": "[x]", "colcon-packages-ignore": "[y]"}
        )
        sh = core.render_build_script(inputs, ctx(), win=False)
        self.assertEqual(sh.count("--packages-up-to x"), 2)
        self.assertEqual(sh.count("--packages-ignore y"), 2)

    def test_script_mode_requires_script(self):
        inputs = core.normalize_inputs({"name": "pkg", "build-system": "script"})
        with self.assertRaises(core.ActionError):
            core.render_build_script(inputs, ctx(), win=False)


class ExpressionTests(unittest.TestCase):
    def ev(self):
        return run_local.ExprEvaluator(
            {"runner": {"os": "Linux"}, "matrix": {"os": "ubuntu-latest", "config": {"container": ""}},
             "github": {"workspace": "/w"}, "env": {"SEMVER": "1.2.3"}},
            {"steps.x.outputs.y": "7"},
        )

    def test_substitute(self):
        e = self.ev()
        self.assertEqual(e.substitute("${{ github.workspace }}/a"), "/w/a")
        self.assertEqual(e.substitute("-DV=${{ env.SEMVER }}"), "-DV=1.2.3")
        self.assertEqual(e.substitute("${{ runner.os == 'Windows' && 'python' || 'python3' }}"), "python3")
        self.assertEqual(e.substitute("${{ steps.x.outputs.y }}"), "7")

    def test_conditions(self):
        e = self.ev()
        self.assertTrue(e.condition("runner.os == 'linux'"))  # case-insensitive
        self.assertTrue(e.condition("${{ matrix.config.container == '' }}"))
        self.assertFalse(e.condition("!startsWith(matrix.os, 'ubuntu')"))
        self.assertTrue(e.condition("contains(matrix.os, 'ubuntu') && success()"))
        with self.assertRaises(core.ActionError):
            e.condition("steps.missing.outputs.z == 'a'")

    def test_matrix_expand(self):
        combos = run_local.expand_matrix({"os": ["a", "b"], "py": [1], "include": [{"os": "a", "extra": 1}, {"os": "c"}],
                                          "exclude": [{"os": "b"}]})
        self.assertEqual(combos, [{"os": "a", "py": 1, "extra": 1}, {"os": "c"}])

    def test_github_env_file(self):
        import tempfile

        with tempfile.NamedTemporaryFile("w", delete=False) as f:
            f.write("A=1\nB<<EOF\nx\ny\nEOF\nC=a=b\n")
        self.assertEqual(run_local.parse_github_env_file(Path(f.name)), {"A": "1", "B": "x\ny", "C": "a=b"})


if __name__ == "__main__":
    unittest.main()
