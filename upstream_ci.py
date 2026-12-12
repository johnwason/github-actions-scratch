#!/usr/bin/env python3
"""conda-forge-upstream-ci core.

Generates a throwaway conda-forge feedstock (rattler-build v1 recipe) from action
inputs, runs ``conda-smithy regenerate`` so the build uses exactly the variant
configs conda-forge would use, then builds each selected ``.ci_support`` config
the same way conda-smithy's generated CI scripts do (``setup_conda_rc``,
``run_conda_forge_build_setup``, ``rattler-build build``).

Used by ``action.yml`` (inputs from ``INPUT_*`` environment variables) and by
``run-local.py`` (inputs read from a workflow file).
"""

from __future__ import annotations

import ast
import copy
import fnmatch
import os
import platform as _platform
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path, PurePosixPath

import yaml

# ---------------------------------------------------------------------------
# Inputs
# ---------------------------------------------------------------------------

# Single source of truth for defaults; action.yml leaves most defaults empty so
# that the local runner and CI apply identical values.
INPUT_DEFAULTS: dict[str, str] = {
    "recipe": "",
    "name": "",
    "version": "0.1.0",
    "build-number": "0",
    "source-dir": ".",
    "vcs-repos": "",
    "vcs-import-dir": "",
    "build-system": "cmake",
    "cmake-args": "",
    "cmake-source-subdir": ".",
    "cmake-projects": "",
    "colcon-build-args": "",
    "colcon-packages-select": "",
    "colcon-packages-up-to": "",
    "colcon-packages-ignore": "",
    "colcon-install-subdir": "",
    "run-tests": "true",
    "ctest-args": "",
    "pre-build-script": "",
    "pre-build-script-win": "",
    "pre-test-script": "",
    "pre-test-script-win": "",
    "build-env": "",
    "build-script": "",
    "build-script-win": "",
    "compilers": "c cxx",
    "stdlib": "c",
    "build-requirements": "",
    "host-requirements": "",
    "run-requirements": "",
    "activate-script": "",
    "activate-script-win": "",
    "deactivate-script": "",
    "deactivate-script-win": "",
    "recipe-extra": "",
    "about-homepage": "",
    "about-summary": "",
    "conda-forge-yml": "",
    "variant-config": "",
    "variant": "",
    "migrations": "",
    "rattler-build-args": "--test skip",
    "setup-conda": "true",
    "tool-versions": "",
    "work-dir": "",
}

BUILD_SYSTEMS = ("cmake", "colcon", "script")
MARKER = ".conda-forge-upstream-ci"


class ActionError(Exception):
    """A user-facing configuration or build error."""


def normalize_inputs(raw: dict[str, object]) -> dict[str, str]:
    """Apply defaults, reject unknown keys, stringify values."""
    unknown = sorted(set(raw) - set(INPUT_DEFAULTS))
    if unknown:
        raise ActionError(f"unknown input(s): {', '.join(unknown)}")
    out = dict(INPUT_DEFAULTS)
    for k, v in raw.items():
        if v is None:
            continue
        if isinstance(v, bool):
            v = "true" if v else "false"
        v = str(v)
        if v != "":
            out[k] = v
    if not out["name"] and not out["recipe"].strip():
        raise ActionError("input 'name' is required (or give a 'recipe' file that sets package.name)")
    if out["build-system"] not in BUILD_SYSTEMS:
        raise ActionError(
            f"build-system must be one of {', '.join(BUILD_SYSTEMS)}, got {out['build-system']!r}"
        )
    return out


def load_inputs_from_env(environ=os.environ) -> dict[str, str]:
    """Read ``INPUT_<NAME>`` variables (hyphens become underscores)."""
    raw = {}
    for key in INPUT_DEFAULTS:
        env_key = "INPUT_" + key.upper().replace("-", "_")
        if env_key in environ:
            raw[key] = environ[env_key]
    return normalize_inputs(raw)


def as_bool(value: str) -> bool:
    v = value.strip().lower()
    if v in ("true", "1", "yes", "on"):
        return True
    if v in ("false", "0", "no", "off", ""):
        return False
    raise ActionError(f"expected a boolean, got {value!r}")


# ---------------------------------------------------------------------------
# Platform / context
# ---------------------------------------------------------------------------

PLATFORMS = {
    # name: (subdir, selectors)
    "linux_64": ("linux-64", {"linux", "unix", "x86_64", "linux64"}),
    "linux_aarch64": ("linux-aarch64", {"linux", "unix", "aarch64", "arm64"}),
    "linux_ppc64le": ("linux-ppc64le", {"linux", "unix", "ppc64le"}),
    "osx_64": ("osx-64", {"osx", "unix", "x86_64", "osx64"}),
    "osx_arm64": ("osx-arm64", {"osx", "unix", "arm64", "aarch64"}),
    "win_64": ("win-64", {"win", "x86_64", "win64"}),
    "win_arm64": ("win-arm64", {"win", "arm64", "aarch64"}),
}
ALL_SELECTOR_NAMES = set().union(*(s for _, s in PLATFORMS.values()))


def detect_platform(os_name: str | None = None, arch: str | None = None) -> str:
    """Map runner OS/arch (GitHub style or Python style) to a conda-smithy platform name."""
    os_name = (os_name or _platform.system()).lower()
    arch = (arch or _platform.machine()).lower()
    if os_name in ("linux",):
        os_key = "linux"
    elif os_name in ("macos", "darwin", "osx"):
        os_key = "osx"
    elif os_name in ("windows", "win32", "win"):
        os_key = "win"
    else:
        raise ActionError(f"unsupported OS {os_name!r}")
    if arch in ("x64", "x86_64", "amd64"):
        arch_key = "64"
    elif arch in ("arm64", "aarch64"):
        arch_key = "aarch64" if os_key == "linux" else "arm64"
    elif arch in ("ppc64le",):
        arch_key = "ppc64le"
    else:
        raise ActionError(f"unsupported architecture {arch!r}")
    name = f"{os_key}_{arch_key}"
    if name not in PLATFORMS:
        raise ActionError(f"unsupported platform {name}")
    return name


def selectors_for(platform_name: str) -> dict[str, object]:
    subdir, names = PLATFORMS[platform_name]
    sel: dict[str, object] = {n: (n in names) for n in ALL_SELECTOR_NAMES}
    sel["target_platform"] = subdir
    sel["build_platform"] = subdir
    return sel


@dataclass
class Context:
    workspace: Path  # github.workspace
    temp: Path  # runner.temp
    platform: str  # e.g. linux_64
    ci: bool = False
    repo_url: str = ""
    run_id: str = ""
    sha: str = ""
    extra_env: dict[str, str] = field(default_factory=dict)

    @property
    def is_win(self) -> bool:
        return self.platform.startswith("win")

    @property
    def is_osx(self) -> bool:
        return self.platform.startswith("osx")


def context_from_env(environ=os.environ) -> Context:
    ws = environ.get("GITHUB_WORKSPACE") or os.getcwd()
    temp = environ.get("RUNNER_TEMP") or os.path.join(ws, ".runner_temp")
    server = environ.get("GITHUB_SERVER_URL", "https://github.com")
    repo = environ.get("GITHUB_REPOSITORY", "")
    return Context(
        workspace=Path(ws),
        temp=Path(temp),
        platform=detect_platform(environ.get("RUNNER_OS"), environ.get("RUNNER_ARCH")),
        ci=bool(environ.get("GITHUB_ACTIONS")),
        repo_url=f"{server}/{repo}" if repo else "",
        run_id=environ.get("GITHUB_RUN_ID", ""),
        sha=environ.get("GITHUB_SHA", ""),
    )


# ---------------------------------------------------------------------------
# Conditional evaluation (rattler-build style ``if:/then:/else:``)
# ---------------------------------------------------------------------------

_ALLOWED_NODES = (
    ast.Expression,
    ast.BoolOp,
    ast.And,
    ast.Or,
    ast.UnaryOp,
    ast.Not,
    ast.Compare,
    ast.Eq,
    ast.NotEq,
    ast.Name,
    ast.Load,
    ast.Constant,
)


def eval_selector(expr: object, selectors: dict[str, object]) -> bool:
    """Evaluate a selector expression such as ``unix and not osx`` or
    ``target_platform == "linux-64"``. Only names, and/or/not, ==/!= and
    string constants are allowed."""
    if isinstance(expr, bool):
        return expr
    if not isinstance(expr, str):
        raise ActionError(f"invalid if: expression {expr!r}")
    try:
        tree = ast.parse(expr.strip(), mode="eval")
    except SyntaxError as e:
        raise ActionError(f"invalid if: expression {expr!r}: {e}") from None
    for node in ast.walk(tree):
        if not isinstance(node, _ALLOWED_NODES):
            raise ActionError(
                f"unsupported construct {type(node).__name__} in if: expression {expr!r}"
            )
        if isinstance(node, ast.Name) and node.id not in selectors:
            raise ActionError(
                f"unknown selector {node.id!r} in if: expression {expr!r}; "
                f"known: {', '.join(sorted(selectors))}"
            )
    return bool(eval(compile(tree, "<selector>", "eval"), {"__builtins__": {}}, dict(selectors)))  # noqa: S307


def resolve_conditionals(items: list, selectors: dict[str, object]) -> list:
    """Flatten ``- if: x / then: / else:`` entries for the current platform."""
    out: list = []
    for item in items or []:
        if isinstance(item, dict) and "if" in item:
            extra = set(item) - {"if", "then", "else"}
            if extra:
                raise ActionError(f"unexpected keys {sorted(extra)} in conditional {item!r}")
            branch = item.get("then") if eval_selector(item["if"], selectors) else item.get("else")
            if branch is None:
                continue
            if not isinstance(branch, list):
                branch = [branch]
            out.extend(resolve_conditionals(branch, selectors))
        else:
            out.append(item)
    return out


def parse_list_input(text: str, what: str) -> list:
    """Parse a YAML list input. A scalar string is split on whitespace
    (shell-like), so ``cmake-args: -DA=1 -DB=2`` also works."""
    if not text.strip():
        return []
    try:
        data = yaml.safe_load(text)
    except yaml.YAMLError as e:
        raise ActionError(f"input {what!r} is not valid YAML: {e}") from None
    if data is None:
        return []
    if isinstance(data, str):
        import shlex

        return shlex.split(data)
    if not isinstance(data, list):
        raise ActionError(f"input {what!r} must be a YAML list")
    return data


def parse_requirements_input(text: str, what: str) -> list:
    """Requirements: a YAML list (rattler conditionals kept verbatim); plain
    one-per-line text is also accepted."""
    if not text.strip():
        return []
    try:
        data = yaml.safe_load(text)
    except yaml.YAMLError as e:
        raise ActionError(f"input {what!r} is not valid YAML: {e}") from None
    if isinstance(data, list):
        return data
    return [ln.strip() for ln in text.splitlines() if ln.strip() and not ln.strip().startswith("#")]


def parse_map_input(text: str, what: str) -> dict:
    if not text.strip():
        return {}
    try:
        data = yaml.safe_load(text)
    except yaml.YAMLError as e:
        raise ActionError(f"input {what!r} is not valid YAML: {e}") from None
    if data is None:
        return {}
    if not isinstance(data, dict):
        raise ActionError(f"input {what!r} must be a YAML mapping")
    return data


_JINJA_ESCAPE = re.compile(r"\$\[\[(.*?)\]\]", re.S)


def unescape_jinja(obj):
    """Rewrite ``$[[ expr ]]`` to ``${{ expr }}`` recursively (GitHub would
    otherwise evaluate ``${{ }}`` in workflow inputs)."""
    if isinstance(obj, str):
        return _JINJA_ESCAPE.sub(lambda m: "${{" + m.group(1) + "}}", obj)
    if isinstance(obj, list):
        return [unescape_jinja(x) for x in obj]
    if isinstance(obj, dict):
        return {unescape_jinja(k): unescape_jinja(v) for k, v in obj.items()}
    return obj


def deep_merge(base: dict, extra: dict) -> dict:
    out = copy.deepcopy(base)
    for k, v in extra.items():
        if isinstance(v, dict) and isinstance(out.get(k), dict):
            out[k] = deep_merge(out[k], v)
        else:
            out[k] = copy.deepcopy(v)
    return out


# ---------------------------------------------------------------------------
# Recipe generation
# ---------------------------------------------------------------------------


def resolve_path(p: str, ctx: Context) -> Path:
    path = Path(p)
    if not path.is_absolute():
        path = ctx.workspace / path
    return path.resolve()


def build_tool_requirements(inputs: dict[str, str]) -> list:
    tools = ["cmake", "ninja"] if inputs["build-system"] in ("cmake", "colcon") else []
    if inputs["build-system"] == "colcon":
        tools.append("colcon-common-extensions")
    return tools


class _RecipeLoader(yaml.SafeLoader):
    """SafeLoader that keeps YAML-1.1 surprises as strings: ``1.10`` stays
    "1.10" (not 1.1) and ``yes``/``on`` stay strings. Only true/false are bools."""


_RecipeLoader.yaml_implicit_resolvers = {
    k: [(tag, rx) for tag, rx in v if tag not in ("tag:yaml.org,2002:float", "tag:yaml.org,2002:bool")]
    for k, v in yaml.SafeLoader.yaml_implicit_resolvers.items()
}
_RecipeLoader.add_implicit_resolver(
    "tag:yaml.org,2002:bool", re.compile(r"^(?:true|True|TRUE|false|False|FALSE)$"), list("tTfF")
)


def load_recipe_file(inputs: dict[str, str], ctx: Context) -> dict | None:
    """Load the ``recipe`` input file (a rattler-build v1 recipe), or None."""
    if not inputs["recipe"].strip():
        return None
    path = resolve_path(inputs["recipe"], ctx)
    if not path.is_file():
        raise ActionError(f"recipe file {path} does not exist")
    try:
        data = yaml.load(path.read_text(), Loader=_RecipeLoader)
    except yaml.YAMLError as e:
        raise ActionError(f"recipe file {path} is not valid YAML: {e}") from None
    if not isinstance(data, dict):
        raise ActionError(f"recipe file {path} must be a YAML mapping")
    if "outputs" in data:
        raise ActionError(f"recipe file {path}: multi-output recipes (outputs:) are not supported")
    if data.get("schema_version", 1) != 1:
        raise ActionError(f"recipe file {path}: only rattler-build schema_version 1 is supported")
    return data


def recipe_has_own_script(recipe: dict | None) -> bool:
    """True if the recipe file brings its own build script (build.script with a
    file/content or a plain string/list); the presets are then not generated."""
    script = ((recipe or {}).get("build") or {}).get("script")
    if script is None:
        return False
    if isinstance(script, dict):
        return "file" in script or "content" in script
    return True


def _req_name(item) -> str | None:
    return str(item).split()[0] if isinstance(item, str) and item.strip() else None


def build_recipe(inputs: dict[str, str], ctx: Context, recipe_file: dict | None = None) -> dict:
    """The recipe to build. Without a recipe file it is generated from inputs.
    With one, the file is the base and the action only fills in what is
    missing (package, source, build number, build script, compilers, preset
    tools, homepage); inline requirement inputs are appended and
    ``recipe-extra`` is deep-merged last."""
    recipe: dict = copy.deepcopy(recipe_file) if recipe_file else {}
    own_script = recipe_has_own_script(recipe_file)

    recipe.setdefault("schema_version", 1)
    package = recipe.setdefault("package", {})
    if not package.get("name"):
        if not inputs["name"]:
            raise ActionError("package name missing: set the 'name' input or package.name in the recipe")
        package["name"] = inputs["name"]
    package.setdefault("version", inputs["version"])
    if "source" not in recipe:
        source = resolve_path(inputs["source-dir"], ctx)
        recipe["source"] = {"path": PurePosixPath(source.as_posix()).as_posix()}
    build = recipe.setdefault("build", {})
    build.setdefault("number", int(inputs["build-number"]))

    reqs = recipe.setdefault("requirements", {})
    file_build = list(reqs.get("build") or [])
    generated: list = []
    compilers = inputs["compilers"].split()
    # A recipe file that already lists compilers keeps its own choice.
    if compilers and "compiler(" not in str(file_build):
        generated += [f"${{{{ compiler('{c}') }}}}" for c in compilers]
        generated += [f"${{{{ stdlib('{s}') }}}}" for s in inputs["stdlib"].split()]
    user_build = parse_requirements_input(inputs["build-requirements"], "build-requirements")
    present = {_req_name(x) for x in file_build + user_build}
    if not own_script:
        generated += [t for t in build_tool_requirements(inputs) if t not in present]
    reqs["build"] = generated + file_build + user_build
    for kind in ("host", "run"):
        extra = parse_requirements_input(inputs[f"{kind}-requirements"], f"{kind}-requirements")
        if extra:
            reqs[kind] = list(reqs.get(kind) or []) + extra

    env = parse_map_input(inputs["build-env"], "build-env")
    if env and own_script:
        raise ActionError("build-env cannot be combined with a recipe file that sets build.script; use build.script.env there")
    if not own_script:
        script = build.get("script")
        if env or isinstance(script, dict):  # need an explicit script entry
            script = script if isinstance(script, dict) else {}
            script["file"] = "${{ 'build.bat' if win else 'build.sh' }}"
            if env:
                script["env"] = {**(script.get("env") or {}), **{str(k): "" if v is None else str(v) for k, v in env.items()}}
            build["script"] = script

    about = recipe.setdefault("about", {})
    homepage = inputs["about-homepage"] or ctx.repo_url
    if homepage and "homepage" not in about:
        about["homepage"] = homepage
    if inputs["about-summary"]:
        about["summary"] = inputs["about-summary"]
    if not about:
        del recipe["about"]

    extra = parse_map_input(inputs["recipe-extra"], "recipe-extra")
    recipe = deep_merge(recipe, extra)
    order = ("schema_version", "context", "package", "source", "build", "requirements", "tests", "about", "extra")
    recipe = {**{k: recipe[k] for k in order if k in recipe}, **{k: v for k, v in recipe.items() if k not in order}}
    # $[[ ]] escapes only matter for workflow inputs; a recipe file uses ${{ }}.
    return unescape_jinja(recipe)


class _LiteralDumper(yaml.SafeDumper):
    pass


def _str_representer(dumper, data):
    style = "|" if "\n" in data else None
    return dumper.represent_scalar("tag:yaml.org,2002:str", data, style=style)


_LiteralDumper.add_representer(str, _str_representer)


def dump_yaml(data) -> str:
    return yaml.dump(data, Dumper=_LiteralDumper, sort_keys=False, default_flow_style=False, width=1000)


# ---------------------------------------------------------------------------
# Build script generation
# ---------------------------------------------------------------------------


def sh_quote(arg: str) -> str:
    """Double-quote for bash, leaving ``$VAR`` expansion intact."""
    arg = str(arg)
    if re.fullmatch(r"[A-Za-z0-9_@%+=:,./\-]+", arg):
        return arg
    return '"' + arg.replace('"', '\\"').replace("`", "\\`") + '"'


def bat_quote(arg: str) -> str:
    arg = str(arg)
    if re.fullmatch(r"[A-Za-z0-9_@+=:,./\\\-]+", arg):
        return arg
    return '"' + arg.replace('"', '\\"') + '"'


def _cont(args: list, win: bool, indent: str = "    ") -> str:
    """One argument per continuation line; a tuple keeps an option and its
    value on the same line."""
    q = bat_quote if win else sh_quote
    sep = " ^\n" if win else " \\\n"
    parts = []
    for a in args:
        parts.append(indent + (" ".join(q(x) for x in a) if isinstance(a, tuple) else q(a)))
    return sep.join(parts)


@dataclass
class CMakeProject:
    path: str
    cmake_args: list[str]
    test: bool
    build_dir: str


def cmake_projects(inputs: dict[str, str], sel: dict[str, object]) -> list[CMakeProject]:
    projects_raw = parse_list_input(inputs["cmake-projects"], "cmake-projects")
    if not projects_raw:
        projects_raw = [{"path": inputs["cmake-source-subdir"]}]
    projects_raw = resolve_conditionals(projects_raw, sel)
    out = []
    default_test = as_bool(inputs["run-tests"])
    for i, p in enumerate(projects_raw):
        if isinstance(p, str):
            p = {"path": p}
        if not isinstance(p, dict) or "path" not in p:
            raise ActionError(f"cmake-projects entry {p!r} needs a 'path'")
        unknown = set(p) - {"path", "cmake-args", "test", "build-dir"}
        if unknown:
            raise ActionError(f"unknown keys {sorted(unknown)} in cmake-projects entry {p!r}")
        args = p.get("cmake-args") or []
        if isinstance(args, str):
            import shlex

            args = shlex.split(args)
        args = [str(a) for a in resolve_conditionals(args, sel)]
        test = p.get("test", True)
        if isinstance(test, str):
            test = as_bool(test)
        name = re.sub(r"[^A-Za-z0-9_-]", "_", str(p["path"]).strip("/.")) or "root"
        out.append(
            CMakeProject(
                path=str(p["path"]),
                cmake_args=args,
                test=bool(test) and default_test,
                build_dir=str(p.get("build-dir") or f"_upstream_ci_build/{i}_{name}"),
            )
        )
    return out


def _activation_install(inputs: dict[str, str], win: bool) -> list[str]:
    lines = []
    for kind in ("activate", "deactivate"):
        key = f"{kind}-script" + ("-win" if win else "")
        if not inputs[key].strip():
            continue
        if win:
            lines += [
                f'if not exist "%PREFIX%\\etc\\conda\\{kind}.d" mkdir "%PREFIX%\\etc\\conda\\{kind}.d"',
                f'copy "%RECIPE_DIR%\\{kind}.bat" "%PREFIX%\\etc\\conda\\{kind}.d\\%PKG_NAME%_{kind}.bat"',
                "if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%",
            ]
        else:
            lines += [
                f'mkdir -p "${{PREFIX}}/etc/conda/{kind}.d"',
                f'cp "${{RECIPE_DIR}}/{kind}.sh" "${{PREFIX}}/etc/conda/{kind}.d/${{PKG_NAME}}_{kind}.sh"',
            ]
    return lines


CHECK = "if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%"


def _snippet(text: str, win: bool, label: str) -> list[str]:
    text = text.strip("\n")
    if not text.strip():
        return []
    if win:
        return [f":: --- {label} ---", text, CHECK, f":: --- end {label} ---"]
    return [f"# --- {label} ---", text, f"# --- end {label} ---"]


def render_build_script(inputs: dict[str, str], ctx: Context, win: bool) -> str:
    """Render build.sh (win=False) or build.bat (win=True) for ctx.platform."""
    sel = selectors_for(ctx.platform)
    mode = inputs["build-system"]
    suffix = "-win" if win else ""
    run_tests = as_bool(inputs["run-tests"])
    cmake_args = [str(a) for a in resolve_conditionals(parse_list_input(inputs["cmake-args"], "cmake-args"), sel)]
    ctest_args = [str(a) for a in resolve_conditionals(parse_list_input(inputs["ctest-args"], "ctest-args"), sel)]

    if win:
        lines = ["@echo on", ":: Generated by conda-forge-upstream-ci. Do not edit."]
    else:
        lines = ["#!/bin/bash", "# Generated by conda-forge-upstream-ci. Do not edit.", "set -exo pipefail"]
    lines += _snippet(inputs["pre-build-script" + suffix], win, "pre-build-script")

    if mode == "script":
        body = inputs["build-script" + suffix]
        if not body.strip():
            raise ActionError(f"build-system 'script' requires input 'build-script{suffix}'")
        lines += _snippet(body, win, "build-script")
    elif mode == "cmake":
        prefix = "%LIBRARY_PREFIX%" if win else "$PREFIX"
        src_root = "%SRC_DIR%" if win else "$SRC_DIR"
        for proj in cmake_projects(inputs, sel):
            sep = "\\" if win else "/"
            src = src_root if proj.path in (".", "") else src_root + sep + proj.path.replace("/", sep)
            bdir = src_root + sep + proj.build_dir.replace("/", sep)
            lines.append(("::" if win else "#") + f" ===== cmake project: {proj.path} =====")
            configure = [
                ("-S", src),
                ("-B", bdir),
                ("-G", "Ninja"),
                "-DCMAKE_BUILD_TYPE=Release",
                f"-DCMAKE_INSTALL_PREFIX={prefix}",
                f"-DCMAKE_PREFIX_PATH={prefix}",
            ]
            user = cmake_args + proj.cmake_args
            if win:
                lines.append("cmake ^\n" + _cont(configure, True) + " ^\n    %CMAKE_ARGS%" + (" ^\n" + _cont(user, True) if user else ""))
                lines.append(CHECK)
                lines.append(f'cmake --build "{bdir}" --config Release --parallel %CPU_COUNT%')
                lines.append(CHECK)
                lines.append(f'cmake --install "{bdir}" --config Release')
                lines.append(CHECK)
            else:
                lines.append("cmake \\\n" + _cont(configure, False) + " \\\n    ${CMAKE_ARGS}" + (" \\\n" + _cont(user, False) if user else ""))
                lines.append(f'cmake --build "{bdir}" --config Release --parallel "${{CPU_COUNT:-2}}"')
                lines.append(f'cmake --install "{bdir}" --config Release')
            if proj.test and run_tests:
                lines += _snippet(inputs["pre-test-script" + suffix], win, "pre-test-script")
                ctest = ["--test-dir", bdir, "-C", "Release", "--output-on-failure"] + ctest_args
                lines.append("ctest " + " ".join((bat_quote if win else sh_quote)(a) for a in ctest))
                if win:
                    lines.append(CHECK)
    elif mode == "colcon":
        sub = inputs["colcon-install-subdir"].strip().strip("/\\")
        if win:
            base = ("%PREFIX%\\" + sub.replace("/", "\\")) if sub else "%LIBRARY_PREFIX%"
            prefix = "%LIBRARY_PREFIX%"
        else:
            base = ("$PREFIX/" + sub) if sub else "$PREFIX"
            prefix = "$PREFIX"
        select = [str(a) for a in resolve_conditionals(parse_list_input(inputs["colcon-packages-select"], "colcon-packages-select"), sel)]
        up_to = [str(a) for a in resolve_conditionals(parse_list_input(inputs["colcon-packages-up-to"], "colcon-packages-up-to"), sel)]
        ignore = [str(a) for a in resolve_conditionals(parse_list_input(inputs["colcon-packages-ignore"], "colcon-packages-ignore"), sel)]
        bargs = [str(a) for a in resolve_conditionals(parse_list_input(inputs["colcon-build-args"], "colcon-build-args"), sel)]
        common = ["--merge-install", f"--install-base={base}", "--build-base=_upstream_ci_build"]
        ign = [
            tuple([flag] + pkgs)
            for flag, pkgs in (("--packages-select", select), ("--packages-up-to", up_to), ("--packages-ignore", ignore))
            if pkgs
        ]
        build = (
            ["build"] + common + [("--event-handlers", "console_cohesion+")] + bargs + ign
            + ["--cmake-args", "-GNinja", "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_PREFIX_PATH={prefix}"] + cmake_args
        )
        nl = " ^\n" if win else " \\\n"
        lines.append("colcon" + nl + _cont(build, win))
        if win:
            lines.append(CHECK)
        if run_tests:
            if win:
                lines.append(f'call "{base}\\setup.bat"')
            else:
                lines += ["set +x", f'source "{base}/setup.sh"', "set -x"]
            lines += _snippet(inputs["pre-test-script" + suffix], win, "pre-test-script")
            test = (
                ["test"] + common + [("--event-handlers", "console_direct+"), "--return-code-on-test-failure"] + ign
            )
            if ctest_args:
                test += [tuple(["--ctest-args"] + ctest_args)]
            lines.append("colcon" + nl + _cont(test, win))
            if win:
                lines.append(CHECK)

    act = _activation_install(inputs, win)
    if act:
        lines.append(("::" if win else "#") + " ===== install activation scripts =====")
        lines += act
    if win:
        lines.append("exit /b 0")
    text = "\n".join(lines) + "\n"
    return text.replace("\n", "\r\n") if win else text


# ---------------------------------------------------------------------------
# Feedstock
# ---------------------------------------------------------------------------


def prepare_work_dir(work_dir: Path) -> None:
    if work_dir.exists():
        if any(work_dir.iterdir()) and not (work_dir / MARKER).exists():
            raise ActionError(
                f"work-dir {work_dir} exists, is not empty and was not created by conda-forge-upstream-ci; refusing to delete it"
            )
        shutil.rmtree(work_dir)
    work_dir.mkdir(parents=True)
    (work_dir / MARKER).write_text("generated by conda-forge-upstream-ci; safe to delete\n")


def copy_recipe_dir(inputs: dict[str, str], ctx: Context, recipe_dir: Path) -> None:
    """Copy the recipe file's directory (build scripts, patches, variants.yaml)
    into the feedstock. If that directory is the source tree itself, or contains
    it, only the recipe file and a sibling variants.yaml are taken."""
    path = resolve_path(inputs["recipe"], ctx)
    src_dir = path.parent
    source = resolve_path(inputs["source-dir"], ctx)
    if source == src_dir or src_dir in source.parents:
        for name in ("variants.yaml",):
            if (src_dir / name).is_file():
                shutil.copy2(src_dir / name, recipe_dir / name)
        return
    shutil.copytree(src_dir, recipe_dir, dirs_exist_ok=True, ignore=shutil.ignore_patterns(".git"))


def generate_feedstock(inputs: dict[str, str], ctx: Context, work_dir: Path) -> None:
    prepare_work_dir(work_dir)
    recipe_dir = work_dir / "recipe"
    recipe_dir.mkdir()
    recipe_file = load_recipe_file(inputs, ctx)
    if recipe_file is not None:
        copy_recipe_dir(inputs, ctx, recipe_dir)
        copied = recipe_dir / resolve_path(inputs["recipe"], ctx).name
        if copied.exists():
            copied.unlink()  # the merged recipe is written as recipe.yaml below

    cf = parse_map_input(inputs["conda-forge-yml"], "conda-forge-yml")
    cf["conda_build_tool"] = "rattler-build"
    (work_dir / "conda-forge.yml").write_text(dump_yaml(cf))

    (recipe_dir / "recipe.yaml").write_text(dump_yaml(build_recipe(inputs, ctx, recipe_file)))
    # Only the script for the current platform is written: conditionals in
    # cmake-args etc. are resolved for ctx.platform.
    if recipe_has_own_script(recipe_file):
        pass
    elif ctx.is_win:
        with open(recipe_dir / "build.bat", "w", newline="") as f:
            f.write(render_build_script(inputs, ctx, win=True))
    else:
        (recipe_dir / "build.sh").write_text(render_build_script(inputs, ctx, win=False))
        (recipe_dir / "build.sh").chmod(0o755)

    for kind in ("activate", "deactivate"):
        if inputs[f"{kind}-script"].strip():
            (recipe_dir / f"{kind}.sh").write_text(inputs[f"{kind}-script"].rstrip("\n") + "\n")
        if inputs[f"{kind}-script-win"].strip():
            with open(recipe_dir / f"{kind}.bat", "w", newline="") as f:
                f.write(inputs[f"{kind}-script-win"].rstrip("\n").replace("\n", "\r\n") + "\r\n")

    if inputs["variant-config"].strip():
        (recipe_dir / "variants.yaml").write_text(unescape_jinja(inputs["variant-config"]).rstrip("\n") + "\n")


# ---------------------------------------------------------------------------
# Tools / running
# ---------------------------------------------------------------------------


def which(tool: str) -> str:
    path = shutil.which(tool)
    if not path:
        raise ActionError(
            f"'{tool}' not found on PATH. Activate an environment with: "
            "conda create -n conda-forge-upstream-ci -c conda-forge conda-smithy conda-forge-ci-setup rattler-build vcstool"
        )
    return path


def run(cmd: list[str], cwd: Path | None = None, env: dict | None = None) -> None:
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    rc = subprocess.call([str(c) for c in cmd], cwd=str(cwd) if cwd else None, env=env)
    if rc != 0:
        raise ActionError(f"command failed with exit code {rc}: {' '.join(str(c) for c in cmd)}")


class Group:
    """``::group::`` folding in GitHub logs; plain banners locally."""

    def __init__(self, ctx: Context, title: str):
        self.ctx, self.title = ctx, title

    def __enter__(self):
        print(f"::group::{self.title}" if self.ctx.ci else f"\n===== {self.title} =====", flush=True)

    def __exit__(self, *exc):
        if self.ctx.ci:
            print("::endgroup::", flush=True)


def vcs_import(inputs: dict[str, str], ctx: Context) -> None:
    repos = inputs["vcs-repos"].strip()
    if not repos:
        return
    target = inputs["vcs-import-dir"].strip()
    if not target:
        src = inputs["source-dir"]
        target = src + "/src" if inputs["build-system"] == "colcon" else src
    target_path = resolve_path(target, ctx)
    target_path.mkdir(parents=True, exist_ok=True)
    run([which("vcs"), "import", "--input", str(resolve_path(repos, ctx)), str(target_path)])


def pinning_migrations_dir(work_dir: Path) -> Path:
    """Migrations directory of the conda-forge-pinning that conda-smithy
    regenerate uses (same cache/lookup as conda-smithy itself)."""
    try:
        from conda_smithy.configure_feedstock import get_cached_cfp_file_path
    except ImportError:
        raise ActionError(
            "the 'migrations' input needs conda-smithy importable from this Python; "
            "run with the python of the environment that has conda-smithy"
        ) from None
    tmp = work_dir / ".pinning"
    tmp.mkdir(exist_ok=True)
    cbc, version = get_cached_cfp_file_path(str(tmp))
    print(f"conda-forge-pinning {version}: {cbc}")
    return Path(cbc).parent / "share" / "conda-forge" / "migrations"


def add_migrations(inputs: dict[str, str], work_dir: Path) -> None:
    """Copy selected in-progress conda-forge migrations into
    .ci_support/migrations, as the conda-forge bot does in a feedstock."""
    names = [str(n) for n in parse_list_input(inputs["migrations"], "migrations")]
    if not names:
        return
    src = pinning_migrations_dir(work_dir)
    available = sorted(p.stem for p in src.glob("*.yaml"))
    dest = work_dir / ".ci_support" / "migrations"
    dest.mkdir(parents=True, exist_ok=True)
    for name in names:
        name = name[:-5] if name.endswith(".yaml") else name
        matches = [a for a in available if fnmatch.fnmatch(a, name)]
        if not matches:
            raise ActionError(
                f"migration {name!r} not found in conda-forge-pinning; available: {', '.join(available)}"
            )
        for m in matches:
            shutil.copy2(src / f"{m}.yaml", dest / f"{m}.yaml")
            print(f"Applying migration {m}")


def regenerate(work_dir: Path) -> None:
    run([which("conda-smithy"), "regenerate", "--feedstock_directory", str(work_dir)], cwd=work_dir)


def select_variant_files(work_dir: Path, platform_name: str, variant: str) -> list[str]:
    ci = work_dir / ".ci_support"
    names = sorted(p.stem for p in ci.glob(f"{platform_name}_*.yaml"))
    available = sorted(p.stem for p in ci.glob("*.yaml") if p.stem != "README")
    if variant.strip():
        pats = variant.split()
        names = [n for n in names if any(fnmatch.fnmatch(n, p) or fnmatch.fnmatch(n + ".yaml", p) for p in pats)]
    if not names:
        raise ActionError(
            f"no .ci_support config for platform {platform_name!r}"
            + (f" matching variant {variant!r}" if variant.strip() else "")
            + f"; available: {', '.join(available) or 'none'}"
        )
    return names


def host_platform_of(config_file: Path, default: str) -> str:
    data = yaml.safe_load(config_file.read_text()) or {}
    tp = data.get("target_platform")
    if isinstance(tp, list) and tp:
        return str(tp[0])
    return default


def render_driver(ctx: Context, work_dir: Path, config: str, build_args: str) -> tuple[str, str]:
    """Driver mirroring conda-smithy's build_steps.sh / run_osx_build.sh /
    run_win_build.bat for rattler-build. Returns (filename, content)."""
    subdir = PLATFORMS[ctx.platform][0]
    host = host_platform_of(work_dir / ".ci_support" / f"{config}.yaml", subdir)
    extra_meta = []
    if ctx.ci:
        extra_meta = [
            f"--extra-meta flow_run_id=github_{ctx.run_id}",
            f"--extra-meta remote_url={ctx.repo_url}",
            f"--extra-meta sha={ctx.sha}",
        ]
    if ctx.is_win:
        w = str(work_dir)
        lines = [
            "@echo on",
            "setlocal enableextensions enabledelayedexpansion",
            f'set "FEEDSTOCK_ROOT={w}"',
            f'set "RECIPE_ROOT={w}\\recipe"',
            f'set "CI_SUPPORT={w}\\.ci_support"',
            f'set "CONFIG={config}"',
            'set "CONFIG_FILE=%CI_SUPPORT%\\%CONFIG%.yaml"',
            'set "PYTHONUNBUFFERED=1"',
            f'set "BUILD_PLATFORM={subdir}"',
            f'set "HOST_PLATFORM={host}"',
            ('set "CI=github_actions"' if ctx.ci else 'set "CI="'),
            "echo Setting up configuration",
            'setup_conda_rc "%FEEDSTOCK_ROOT%" "%RECIPE_ROOT%" "%CONFIG_FILE%"',
            "if !errorlevel! neq 0 exit /b !errorlevel!",
            "echo Running build setup",
            "CALL run_conda_forge_build_setup",
            "if !errorlevel! neq 0 exit /b !errorlevel!",
            "echo Building recipe",
            "cd /d \"%FEEDSTOCK_ROOT%\"",
            'rattler-build.exe build --recipe "%RECIPE_ROOT%" -m "%CONFIG_FILE%" '
            + build_args
            + " "
            + " ".join(extra_meta)
            + " --target-platform %HOST_PLATFORM%",
            "if !errorlevel! neq 0 exit /b !errorlevel!",
        ]
        return "run_build.bat", "\r\n".join(lines) + "\r\n"

    w = work_dir.as_posix()
    lines = [
        "#!/usr/bin/env bash",
        "set -xeuo pipefail",
        f'export FEEDSTOCK_ROOT="{w}"',
        'export RECIPE_ROOT="${FEEDSTOCK_ROOT}/recipe"',
        'export CI_SUPPORT="${FEEDSTOCK_ROOT}/.ci_support"',
        f'export CONFIG="{config}"',
        'export CONFIG_FILE="${CI_SUPPORT}/${CONFIG}.yaml"',
        "export PYTHONUNBUFFERED=1",
        f'export BUILD_PLATFORM="{subdir}"',
        f'export HOST_PLATFORM="{host}"',
        ("export CI=github_actions" if ctx.ci else "unset CI"),
        "echo Setting up configuration",
        'setup_conda_rc "${FEEDSTOCK_ROOT}" "${RECIPE_ROOT}" "${CONFIG_FILE}"',
    ]
    if ctx.is_osx:
        lines += [
            'if [[ "${CI:-}" != "" ]]; then',
            '    mangle_compiler "${FEEDSTOCK_ROOT}" "${RECIPE_ROOT}" "${CONFIG_FILE}"',
            '    echo "Mangling homebrew in the CI to avoid conflicts."',
            "    /usr/bin/sudo mangle_homebrew",
            "    /usr/bin/sudo -k",
            "fi",
            'if [[ "${OSX_SDK_DIR:-}" == "" ]]; then',
            '    if [[ "${CI:-}" == "" ]]; then',
            '        export OSX_SDK_DIR="${FEEDSTOCK_ROOT}/osx-sdks"',
            '        mkdir -p "${OSX_SDK_DIR}"',
            "    else",
            "        export OSX_SDK_DIR=/opt/conda-sdks",
            '        /usr/bin/sudo mkdir -p "${OSX_SDK_DIR}"',
            '        /usr/bin/sudo chown "${USER}" "${OSX_SDK_DIR}"',
            "    fi",
            "fi",
        ]
    lines += [
        "echo Running build setup",
        "source run_conda_forge_build_setup",
        "echo Building recipe",
        'cd "${FEEDSTOCK_ROOT}"',
        'rattler-build build --recipe "${RECIPE_ROOT}" -m "${CONFIG_FILE}" '
        + build_args
        + " "
        + " ".join(extra_meta)
        + ' --build-platform "${BUILD_PLATFORM}" --target-platform "${HOST_PLATFORM}"',
    ]
    return "run_build.sh", "\n".join(lines) + "\n"


def build_config(ctx: Context, work_dir: Path, config: str, build_args: str) -> None:
    name, content = render_driver(ctx, work_dir, config, build_args)
    driver = work_dir / name
    with open(driver, "w", newline="") as f:
        f.write(content)
    if ctx.is_win:
        cmd = [os.environ.get("COMSPEC", "cmd.exe"), "/d", "/c", str(driver)]
    else:
        driver.chmod(0o755)
        cmd = [which("bash"), str(driver)]
    env = dict(os.environ)
    env.update(ctx.extra_env)
    run(cmd, cwd=work_dir, env=env)


def main_with(inputs: dict[str, str], ctx: Context, dry_run: bool = False) -> int:
    work_dir = Path(inputs["work-dir"]) if inputs["work-dir"].strip() else ctx.temp / "upstream-ci-feedstock"
    if not work_dir.is_absolute():
        work_dir = ctx.workspace / work_dir
    work_dir = work_dir.resolve()
    print(f"conda-forge-upstream-ci: platform={ctx.platform} build-system={inputs['build-system']} work-dir={work_dir}")
    if os.environ.get("GITHUB_OUTPUT") and ctx.ci:
        with open(os.environ["GITHUB_OUTPUT"], "a") as f:
            f.write(f"work-dir={work_dir}\n")

    if inputs["vcs-repos"].strip():
        with Group(ctx, "vcs import"):
            vcs_import(inputs, ctx)

    src = resolve_path(inputs["source-dir"], ctx)
    if not src.is_dir():
        raise ActionError(f"source-dir {src} does not exist")

    with Group(ctx, "Generate feedstock"):
        generate_feedstock(inputs, ctx, work_dir)
        for rel in ("conda-forge.yml", "recipe/recipe.yaml", "recipe/build.bat" if ctx.is_win else "recipe/build.sh"):
            if not (work_dir / rel).is_file():
                continue
            print(f"----- {rel} -----")
            print((work_dir / rel).read_text())

    with Group(ctx, "conda-smithy regenerate"):
        add_migrations(inputs, work_dir)
        regenerate(work_dir)

    configs = select_variant_files(work_dir, ctx.platform, inputs["variant"])
    print("Selected configs: " + ", ".join(configs))
    if dry_run:
        for c in configs:
            name, content = render_driver(ctx, work_dir, c, inputs["rattler-build-args"])
            with open(work_dir / f"{c}.{name}", "w", newline="") as f:
                f.write(content)
        print(f"Dry run: feedstock generated in {work_dir}")
        return 0

    for c in configs:
        with Group(ctx, f"rattler-build {c}"):
            build_config(ctx, work_dir, c, inputs["rattler-build-args"])
    return 0


def main(argv: list[str] | None = None) -> int:
    import argparse

    parser = argparse.ArgumentParser(description="conda-forge-upstream-ci (reads INPUT_* environment variables)")
    parser.add_argument("--dry-run", action="store_true", help="generate and regenerate only")
    args = parser.parse_args(argv)
    try:
        inputs = load_inputs_from_env()
        ctx = context_from_env()
        return main_with(inputs, ctx, dry_run=args.dry_run)
    except ActionError as e:
        print(f"::error::{e}" if os.environ.get("GITHUB_ACTIONS") else f"error: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
