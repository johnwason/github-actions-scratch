#!/usr/bin/env python3
"""Run a workflow's conda-forge-upstream-ci step locally.

Reads the workflow file, finds the job/step that uses conda-forge-upstream-ci,
recreates the CI workspace layout in a staging directory (replaying the job's
actions/checkout steps), optionally runs the job's earlier ``run:`` steps, then
calls the same core code the action runs in CI.

Example:
    conda activate conda-forge-upstream-ci
    python run-local.py ~/src/tesseract/.github/workflows/conda.yml
    python run-local.py main.yml --job build-conda --pre-steps \\
        --repo robotraconteur/robotraconteur=~/src/robotraconteur
"""

from __future__ import annotations

import argparse
import itertools
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
import upstream_ci as core  # noqa: E402
import tool_versions  # noqa: E402

# also accepts the action's former name
ACTION_RE = re.compile(r"conda-forge-upstream-ci|conda-smithy-action")
EXPR_RE = re.compile(r"\$\{\{(.*?)\}\}", re.S)


class LocalError(core.ActionError):
    pass


# ---------------------------------------------------------------------------
# GitHub expression subset
# ---------------------------------------------------------------------------

_TOKEN_RE = re.compile(
    r"""\s*(?:
        (?P<str>'(?:[^']|'')*')
      | (?P<num>-?\d+(?:\.\d+)?)
      | (?P<op>==|!=|&&|\|\||!|\(|\)|,|<=|>=|<|>)
      | (?P<ident>[A-Za-z_][A-Za-z0-9_\-]*(?:\.[A-Za-z_*][A-Za-z0-9_\-]*)*)
    )""",
    re.X,
)


def _tokenize(expr: str) -> list[tuple[str, str]]:
    toks, pos = [], 0
    expr = expr.strip()
    while pos < len(expr):
        m = _TOKEN_RE.match(expr, pos)
        if not m or m.end() == pos:
            raise LocalError(f"cannot parse expression {expr!r} at {expr[pos:]!r}")
        kind = m.lastgroup
        toks.append((kind, m.group(kind)))
        pos = m.end()
        while pos < len(expr) and expr[pos].isspace():
            pos += 1
    return toks


class _Missing:
    """An unresolvable context value (e.g. steps.x.outputs.y)."""

    def __init__(self, name):
        self.name = name


def _truthy(v) -> bool:
    if isinstance(v, _Missing):
        raise LocalError(f"cannot evaluate {v.name!r} locally; pass --var {v.name}=VALUE")
    return v not in (None, False, 0, "", )


def _to_str(v) -> str:
    if isinstance(v, _Missing):
        raise LocalError(f"cannot evaluate {v.name!r} locally; pass --var {v.name}=VALUE")
    if v is None:
        return ""
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, float) and v.is_integer():
        return str(int(v))
    return str(v)


def _eq(a, b) -> bool:
    if isinstance(a, _Missing) or isinstance(b, _Missing):
        _to_str(a), _to_str(b)
    if isinstance(a, str) and isinstance(b, str):
        return a.lower() == b.lower()
    if isinstance(a, bool) or isinstance(b, bool):
        return _truthy(a) == _truthy(b) if isinstance(a, bool) and isinstance(b, bool) else _to_str(a).lower() == _to_str(b).lower()
    return a == b


class ExprEvaluator:
    """Evaluates the subset of GitHub expressions used in workflow ``with:``
    values and ``if:`` conditions."""

    FUNCS = {
        "contains": lambda a, b: (b in a) if isinstance(a, list) else _to_str(b).lower() in _to_str(a).lower(),
        "startswith": lambda a, b: _to_str(a).lower().startswith(_to_str(b).lower()),
        "endswith": lambda a, b: _to_str(a).lower().endswith(_to_str(b).lower()),
        "format": lambda f, *a: re.sub(r"\{(\d+)\}", lambda m: _to_str(a[int(m.group(1))]), _to_str(f)),
        "success": lambda: True,
        "always": lambda: True,
        "failure": lambda: False,
        "cancelled": lambda: False,
    }

    def __init__(self, contexts: dict, overrides: dict[str, str]):
        self.contexts = contexts
        self.overrides = overrides

    def lookup(self, name: str):
        if name in self.overrides:
            return self.overrides[name]
        parts = name.split(".")
        cur = self.contexts
        for p in parts:
            if isinstance(cur, dict) and p in cur:
                cur = cur[p]
            else:
                return _Missing(name)
        return cur

    def evaluate(self, expr: str):
        self.toks = _tokenize(expr)
        self.i = 0
        v = self._or()
        if self.i != len(self.toks):
            raise LocalError(f"unexpected {self.toks[self.i][1]!r} in expression {expr!r}")
        return v

    def _peek(self):
        return self.toks[self.i] if self.i < len(self.toks) else (None, None)

    def _take(self, val=None):
        t = self._peek()
        if val is not None and t[1] != val:
            raise LocalError(f"expected {val!r}, got {t[1]!r}")
        self.i += 1
        return t

    def _or(self):
        v = self._and()
        while self._peek()[1] == "||":
            self._take()
            r = self._and()
            v = v if _truthy(v) else r
        return v

    def _and(self):
        v = self._cmp()
        while self._peek()[1] == "&&":
            self._take()
            r = self._cmp()
            v = r if _truthy(v) else v
        return v

    def _cmp(self):
        v = self._unary()
        while self._peek()[1] in ("==", "!=", "<", ">", "<=", ">="):
            op = self._take()[1]
            r = self._unary()
            if op == "==":
                v = _eq(v, r)
            elif op == "!=":
                v = not _eq(v, r)
            else:
                a, b = float(_to_str(v) or 0), float(_to_str(r) or 0)
                v = {"<": a < b, ">": a > b, "<=": a <= b, ">=": a >= b}[op]
        return v

    def _unary(self):
        if self._peek()[1] == "!":
            self._take()
            return not _truthy(self._unary())
        return self._primary()

    def _primary(self):
        kind, val = self._take()
        if kind == "str":
            return val[1:-1].replace("''", "'")
        if kind == "num":
            return float(val)
        if val == "(":
            v = self._or()
            self._take(")")
            return v
        if kind == "ident":
            low = val.lower()
            if low in ("true", "false"):
                return low == "true"
            if low == "null":
                return None
            if self._peek()[1] == "(":
                self._take("(")
                args = []
                while self._peek()[1] != ")":
                    args.append(self._or())
                    if self._peek()[1] == ",":
                        self._take(",")
                self._take(")")
                fn = self.FUNCS.get(low)
                if not fn:
                    raise LocalError(f"function {val}() is not supported locally")
                return fn(*args)
            return self.lookup(val)
        raise LocalError(f"unexpected token {val!r}")

    def substitute(self, value):
        """Replace every ``${{ expr }}`` in a string (recursively for lists/dicts)."""
        if isinstance(value, str):
            return EXPR_RE.sub(lambda m: _to_str(self.evaluate(m.group(1))), value)
        if isinstance(value, list):
            return [self.substitute(v) for v in value]
        if isinstance(value, dict):
            return {k: self.substitute(v) for k, v in value.items()}
        if isinstance(value, bool):
            return "true" if value else "false"
        return value

    def condition(self, cond) -> bool:
        if cond is None:
            return True
        if isinstance(cond, bool):
            return cond
        s = str(cond).strip()
        m = re.fullmatch(r"\$\{\{(.*)\}\}", s, re.S)
        if m:
            s = m.group(1)
        return _truthy(self.evaluate(s))


# ---------------------------------------------------------------------------
# Workflow handling
# ---------------------------------------------------------------------------

RUNNER_OS = {"linux": "Linux", "osx": "macOS", "win": "Windows"}


def runs_on_os(runs_on: str) -> str | None:
    r = runs_on.lower()
    if "ubuntu" in r or "linux" in r:
        return "linux"
    if "windows" in r:
        return "win"
    if "macos" in r or "osx" in r:
        return "osx"
    return None


def expand_matrix(matrix) -> list[dict]:
    if not matrix:
        return [{}]
    if isinstance(matrix, str):
        raise LocalError("matrix given as an expression is not supported locally")
    base = {k: v for k, v in matrix.items() if k not in ("include", "exclude")}
    keys = list(base)
    combos = [dict(zip(keys, vals)) for vals in itertools.product(*(base[k] if isinstance(base[k], list) else [base[k]] for k in keys))] if keys else []
    for ex in matrix.get("exclude") or []:
        combos = [c for c in combos if not all(c.get(k) == v for k, v in ex.items())]
    for inc in matrix.get("include") or []:
        matched = False
        for c in combos:
            if all(c.get(k) == v for k, v in inc.items() if k in base):
                c.update({k: v for k, v in inc.items() if k not in base})
                matched = True
        if not matched:
            combos.append(dict(inc))
    return combos or [{}]


def find_action_step(workflow: dict, job_name: str | None, step_name: str | None):
    hits = []
    for jname, job in (workflow.get("jobs") or {}).items():
        if job_name and jname != job_name:
            continue
        for idx, step in enumerate(job.get("steps") or []):
            uses = str(step.get("uses", ""))
            if not ACTION_RE.search(uses):
                continue
            if step_name and step_name not in (step.get("name"), step.get("id")):
                continue
            hits.append((jname, job, idx, step))
    if not hits:
        raise LocalError("no step using conda-forge-upstream-ci found" + (f" in job {job_name!r}" if job_name else ""))
    if len(hits) > 1:
        desc = ", ".join(f"{j}:{s.get('name') or s.get('id') or i}" for j, _, i, s in hits)
        raise LocalError(f"several conda-forge-upstream-ci steps found ({desc}); use --job/--step")
    return hits[0]


def git(*args, cwd) -> str:
    return subprocess.check_output(["git", *args], cwd=cwd, text=True)


def repo_root_of(path: Path) -> Path:
    try:
        return Path(git("rev-parse", "--show-toplevel", cwd=path).strip())
    except subprocess.CalledProcessError:
        raise LocalError(f"{path} is not inside a git repository") from None


def github_repository_of(root: Path) -> str:
    try:
        remotes = git("remote", "-v", cwd=root)
    except subprocess.CalledProcessError:
        return ""
    names = {}
    for line in remotes.splitlines():
        parts = line.split()
        if len(parts) >= 2:
            m = re.search(r"github\.com[:/]([^/]+/[^/\s]+?)(?:\.git)?$", parts[1])
            if m:
                names.setdefault(parts[0], m.group(1))
    return names.get("origin") or names.get("upstream") or next(iter(names.values()), "")


def copy_checkout(src_repo: Path, dest: Path, submodules: bool) -> None:
    """Copy tracked + untracked-not-ignored files (includes uncommitted edits)."""
    tracked = git("ls-files", "-z", *(["--recurse-submodules"] if submodules else []), cwd=src_repo).split("\0")
    untracked = git("ls-files", "-z", "-o", "--exclude-standard", cwd=src_repo).split("\0")
    n = 0
    for rel in sorted(set(filter(None, tracked + untracked))):
        s = src_repo / rel
        if s.is_dir() and not s.is_symlink():
            continue  # submodule gitlink when not recursing
        if not s.exists() and not s.is_symlink():
            continue  # deleted in working tree
        d = dest / rel
        d.parent.mkdir(parents=True, exist_ok=True)
        if s.is_symlink():
            os.symlink(os.readlink(s), d)
        else:
            shutil.copy2(s, d)
        n += 1
    print(f"  copied {n} files from {src_repo}")


def clone_checkout(repository: str, ref: str | None, dest: Path, submodules: bool) -> None:
    url = f"https://github.com/{repository}.git"
    base = ["git", "clone", "--depth", "1"]
    if submodules:
        base += ["--recurse-submodules", "--shallow-submodules"]
    cmd = base + (["--branch", ref] if ref else []) + [url, str(dest)]
    print("  + " + " ".join(cmd))
    if subprocess.call(cmd) == 0:
        return
    if not ref:
        raise LocalError(f"git clone of {repository} failed")
    # ref may be a commit sha
    shutil.rmtree(dest, ignore_errors=True)
    core.run(["git", "clone", url, str(dest)])
    core.run(["git", "checkout", ref], cwd=dest)
    if submodules:
        core.run(["git", "submodule", "update", "--init", "--recursive"], cwd=dest)


def parse_github_env_file(path: Path) -> dict[str, str]:
    out, lines = {}, path.read_text().splitlines() if path.exists() else []
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^([^=<]+)<<(.+)$", line)
        if m:
            key, delim, buf = m.group(1), m.group(2), []
            i += 1
            while i < len(lines) and lines[i] != delim:
                buf.append(lines[i])
                i += 1
            out[key] = "\n".join(buf)
        elif "=" in line:
            k, v = line.split("=", 1)
            out[k] = v
        i += 1
    return out


def prepare_dir(path: Path) -> None:
    if path.exists():
        if any(path.iterdir()) and not (path / core.MARKER).exists():
            raise LocalError(f"{path} exists and was not created by run-local.py; refusing to delete it")
        shutil.rmtree(path)
    path.mkdir(parents=True)
    (path / core.MARKER).write_text("created by conda-forge-upstream-ci run-local.py\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("workflow", type=Path, help="workflow .yml file")
    ap.add_argument("--job", help="job id (if several jobs use the action)")
    ap.add_argument("--step", help="step name or id (if a job uses the action several times)")
    ap.add_argument("--platform", choices=sorted(core.PLATFORMS), help="override platform (only useful with --dry-run)")
    ap.add_argument("--matrix", action="append", default=[], metavar="KEY=VALUE",
                    help="pick the matrix combination with matrix.KEY == VALUE (dotted keys allowed)")
    ap.add_argument("--staging", type=Path, default=Path(".conda-forge-upstream-ci-local"),
                    help="staging directory (default ./.conda-forge-upstream-ci-local)")
    ap.add_argument("--work-dir", type=Path, help="override the action's work-dir")
    ap.add_argument("--source-dir", type=Path,
                    help="use an existing source tree instead of staging checkouts (implies --no-vcs)")
    ap.add_argument("--repo", action="append", default=[], metavar="OWNER/NAME=PATH",
                    help="use a local checkout for actions/checkout of OWNER/NAME instead of cloning")
    ap.add_argument("--var", action="append", default=[], metavar="EXPR=VALUE",
                    help="value for a GitHub expression, e.g. env.FOO=1 or steps.x.outputs.y=2")
    ap.add_argument("--pre-steps", action="store_true", help="run the job's run: steps that come before the action step")
    ap.add_argument("--allow-sudo", action="store_true", help="allow --pre-steps to run steps that use sudo")
    ap.add_argument("--no-vcs", action="store_true", help="skip the vcs-repos import")
    ap.add_argument("--dry-run", action="store_true", help="generate the feedstock and regenerate, do not build")
    args = ap.parse_args(argv)

    try:
        return run(args)
    except core.ActionError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1


def run(args) -> int:
    wf_path = args.workflow.resolve()
    workflow = yaml.safe_load(wf_path.read_text())
    jname, job, step_idx, step = find_action_step(workflow, args.job, args.step)
    print(f"Using job {jname!r}, step {step.get('name') or step_idx}")

    platform_name = args.platform or core.detect_platform()
    os_key = platform_name.split("_")[0]
    repo_root = repo_root_of(wf_path.parent)
    repository = github_repository_of(repo_root)
    repo_map = {}
    for r in args.repo:
        k, _, v = r.partition("=")
        if not v:
            raise LocalError(f"--repo expects OWNER/NAME=PATH, got {r!r}")
        repo_map[k.lower()] = Path(v).expanduser().resolve()

    overrides = {}
    for v in args.var:
        k, _, val = v.partition("=")
        overrides[k.strip()] = val

    staging = args.staging.resolve()
    workspace = staging / "gh-workspace"
    temp = staging / "temp"

    # matrix selection
    combos = expand_matrix((job.get("strategy") or {}).get("matrix"))
    for sel in args.matrix:
        k, _, v = sel.partition("=")
        combos = [c for c in combos if str(ExprEvaluator({"matrix": c}, {}).lookup("matrix." + k)) == v]
    if not combos:
        raise LocalError("no matrix combination matches --matrix filters")

    def mk_eval(matrix: dict, env: dict) -> ExprEvaluator:
        ctx = {
            "github": {
                "workspace": str(workspace),
                "repository": repository,
                "repository_owner": repository.split("/")[0] if repository else "",
                "server_url": "https://github.com",
                "sha": "",
                "ref": "refs/heads/local",
                "ref_name": "local",
                "event_name": "workflow_dispatch",
                "run_id": "0",
                "run_number": "0",
                "action_path": str(Path(__file__).resolve().parent),
            },
            "runner": {"os": RUNNER_OS[os_key], "temp": str(temp), "arch": "ARM64" if "arm64" in platform_name or "aarch64" in platform_name else "X64"},
            "matrix": matrix,
            "env": env,
            "inputs": {},
            "vars": {},
            "secrets": {},
        }
        return ExprEvaluator(ctx, overrides)

    matrix = None
    for c in combos:
        ro = mk_eval(c, {}).substitute(job.get("runs-on", ""))
        ro = " ".join(ro) if isinstance(ro, list) else str(ro)
        if runs_on_os(ro) == os_key:
            matrix = c
            break
    if matrix is None:
        matrix = combos[0]
        print(f"warning: no matrix entry runs on {os_key}; using {matrix}")
    if matrix:
        print(f"Matrix: {matrix}")

    # environment: process env < workflow env < job env (expressions evaluated)
    env_ctx = dict(os.environ)
    for scope in (workflow.get("env") or {}, job.get("env") or {}):
        for k, v in scope.items():
            env_ctx[k] = mk_eval(matrix, env_ctx).substitute(str(v))

    runner_env = {
        "GITHUB_WORKSPACE": str(workspace),
        "RUNNER_TEMP": str(temp),
        "RUNNER_OS": RUNNER_OS[os_key],
        "GITHUB_REPOSITORY": repository,
        "GITHUB_REF": "refs/heads/local",
        "GITHUB_RUN_ID": "0",
        "GITHUB_SHA": "",
        "CI": "",
    }

    if args.source_dir:
        workspace = Path.cwd()
        runner_env["GITHUB_WORKSPACE"] = str(workspace)
    else:
        prepare_dir(staging)
        workspace.mkdir()
        temp.mkdir()

    steps = job.get("steps") or []
    default_shell = ((job.get("defaults") or {}).get("run") or {}).get("shell") or \
        ((workflow.get("defaults") or {}).get("run") or {}).get("shell")
    github_env_file = temp / "github_env" if not args.source_dir else Path(tempfile.mkstemp()[1])
    github_path_file = temp / "github_path" if not args.source_dir else Path(tempfile.mkstemp()[1])
    github_env_file.touch()
    github_path_file.touch()

    for i, st in enumerate(steps[:step_idx]):
        ev = mk_eval(matrix, {**env_ctx, **parse_github_env_file(github_env_file)})
        label = st.get("name") or st.get("uses") or f"step {i}"
        uses = str(st.get("uses", ""))
        try:
            enabled = ev.condition(st.get("if"))
        except core.ActionError as e:
            print(f"- skip {label!r}: cannot evaluate if: ({e})")
            continue
        if not enabled:
            print(f"- skip {label!r} (if: false)")
            continue
        if uses.startswith("actions/checkout"):
            if args.source_dir:
                continue
            w = ev.substitute(st.get("with") or {})
            dest = workspace / (w.get("path") or "")
            subm = str(w.get("submodules", "false")).lower() in ("true", "recursive")
            repo = (w.get("repository") or "").strip()
            print(f"- checkout {repo or '(this repo)'} -> {dest}")
            if not repo or repo.lower() == repository.lower():
                if repo and repo.lower() in repo_map:
                    copy_checkout(repo_map[repo.lower()], dest, subm)
                else:
                    copy_checkout(repo_root, dest, subm)
            elif repo.lower() in repo_map:
                copy_checkout(repo_map[repo.lower()], dest, subm)
            else:
                clone_checkout(repo, w.get("ref") or None, dest, subm)
            continue
        if uses:
            print(f"- skip {label!r} (uses: {uses} is not run locally)")
            continue
        if "run" not in st:
            continue
        if not args.pre_steps:
            print(f"- skip {label!r} (run: step; use --pre-steps to run it)")
            continue
        shell = st.get("shell") or default_shell or "bash"
        if os_key != "win" and not shell.startswith(("bash", "sh")):
            print(f"- skip {label!r} (shell {shell!r} not available locally)")
            continue
        script = ev.substitute(str(st["run"]))
        if re.search(r"(^|[\s;&|(])sudo\s", script) and not args.allow_sudo:
            print(f"- skip {label!r} (uses sudo; pass --allow-sudo to run it)")
            continue
        senv = {**env_ctx, **parse_github_env_file(github_env_file), **runner_env,
                "GITHUB_ENV": str(github_env_file), "GITHUB_PATH": str(github_path_file)}
        for k, v in (st.get("env") or {}).items():
            senv[k] = ev.substitute(str(v))
        extra_path = [p for p in github_path_file.read_text().splitlines() if p.strip()]
        if extra_path:
            senv["PATH"] = os.pathsep.join(extra_path + [senv.get("PATH", "")])
        cwd = workspace / ev.substitute(str(st.get("working-directory", "")))
        print(f"- run {label!r}")
        if os_key == "win" and not shell.startswith(("bash", "sh")):
            cmd = ["cmd", "/d", "/c", script]
        else:
            cmd = ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script]
        rc = subprocess.call(cmd, cwd=cwd, env=senv)
        if rc != 0:
            raise LocalError(f"pre-step {label!r} failed with exit code {rc}")

    final_env = {**env_ctx, **parse_github_env_file(github_env_file)}
    ev = mk_eval(matrix, final_env)
    with_raw = step.get("with") or {}
    inputs_raw = {k: ev.substitute(v) for k, v in with_raw.items()}
    for k in list(inputs_raw):
        if isinstance(inputs_raw[k], (list, dict)):
            inputs_raw[k] = yaml.safe_dump(inputs_raw[k])

    if args.source_dir:
        inputs_raw["source-dir"] = str(args.source_dir.resolve())
        inputs_raw["vcs-repos"] = ""
    if args.no_vcs:
        inputs_raw["vcs-repos"] = ""
    if args.work_dir:
        inputs_raw["work-dir"] = str(args.work_dir.resolve())
    inputs = core.normalize_inputs(inputs_raw)

    # tools
    needed = ["conda-smithy", "rattler-build"]
    if not args.dry_run:
        needed += ["setup_conda_rc", "run_conda_forge_build_setup"]
    if inputs["vcs-repos"].strip():
        needed.append("vcs")
    for tool in needed:
        core.which(tool)
    if not args.dry_run and not os.environ.get("CONDA_PREFIX"):
        raise LocalError("activate the conda environment with the build tools first (CONDA_PREFIX is not set)")
    check_tool_versions(inputs["tool-versions"])

    ctx = core.Context(
        workspace=workspace,
        temp=temp,
        platform=platform_name,
        ci=False,
        repo_url=f"https://github.com/{repository}" if repository else "",
    )
    if args.platform and args.platform != core.detect_platform() and not args.dry_run:
        raise LocalError("--platform different from the host only works with --dry-run")
    return core.main_with(inputs, ctx, dry_run=args.dry_run)


def check_tool_versions(overrides: str) -> None:
    """Warn when the active environment does not match the workflow's tool pins
    (the action installs them in CI; locally the environment is yours)."""
    try:
        wanted = tool_versions.resolved_versions(overrides)
    except tool_versions.ToolVersionError as e:
        raise LocalError(str(e)) from None
    pinned = {k: v for k, v in wanted.items() if v.lower() not in tool_versions.UNPINNED}
    if not pinned or not os.environ.get("CONDA_PREFIX"):
        return
    conda = os.environ.get("CONDA_EXE") or shutil.which("conda")
    if not conda:
        return
    try:
        import json

        out = subprocess.run([conda, "list", "--json", "-p", os.environ["CONDA_PREFIX"]],
                             check=True, capture_output=True, text=True).stdout
        installed = {p["name"]: p["version"] for p in json.loads(out)}
    except (OSError, subprocess.CalledProcessError, ValueError):
        return
    for name, want in pinned.items():
        have = installed.get(name)
        if have is None or not tool_versions.version_matches(have, want):
            print(f"warning: workflow pins {name} {want}, active environment has {have or 'none'}", file=sys.stderr)


if __name__ == "__main__":
    sys.exit(main())
