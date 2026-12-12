# conda-forge-upstream-ci

CI for upstream projects whose packages are built on conda-forge.

conda-forge builds against specific dependency versions (Boost, Eigen, spdlog, ...), and a project
can pass its own CI yet fail with those exact versions. This action builds and tests the project the
way its feedstock would, against conda-forge's current dependency versions and tooling, so those
incompatibilities show up in the project's CI instead of in the feedstock. No feedstock files are
kept in the repository.

It is for checking compatibility, not for producing packages to publish (Linux builds run on the
runner, not in conda-forge's `linux-anvil` container).

Project-specific content (dependencies, CMake/colcon options, activation scripts) goes either in
the workflow's `with:` block, or in one rattler-build recipe file in the repository (see
[Recipe file mode](#recipe-file-mode)). The action generates a throwaway feedstock from it:
- `conda-forge.yml`
- a rattler-build v1 `recipe/recipe.yaml`
- `build.sh` or `build.bat`

It then does what conda-forge's own CI does:

1. `conda-smithy regenerate` turns the recipe into `.ci_support/<platform>_*.yaml` variant
   configs. That step applies conda-smithy's logic: pinning, `zip_keys`, migrations, `c_stdlib`,
   variant reduction.
2. For each config of the current platform it runs the steps of conda-smithy's generated CI scripts:
   `setup_conda_rc`, `run_conda_forge_build_setup` (on macOS also `mangle_compiler` and the SDK download),
   then `rattler-build build -m .ci_support/<config>.yaml`.

`run-local.py` reads the same workflow step and runs the identical build on your machine.

## Example: plain CMake

```yaml
jobs:
  conda:
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix:
        os: [windows-latest, ubuntu-latest, macos-15-intel]
    steps:
    - uses: actions/checkout@v4
      with:
        path: mylib
    - uses: johnwason/conda-forge-upstream-ci@v1
      with:
        name: mylib
        source-dir: mylib
        cmake-args: |
          - -DBUILD_TESTING=ON
          - if: unix
            then: -DBUILD_SHARED_LIBS=ON
        host-requirements: |
          - libboost-devel
          - eigen
          - gtest
          - if: linux
            then: libusb
```

That is a complete job: compilers, `cmake`, `ninja`, the build/test/install commands and
conda-forge.yml are filled in. More complete examples:

- [examples/robotraconteur-cmake.yml](examples/robotraconteur-cmake.yml): CMake + Python variant, pre-steps, `build-env`
- [examples/companion-multi-cmake.yml](examples/companion-multi-cmake.yml): two CMake projects built from source in one recipe
- [examples/tesseract-colcon.yml](examples/tesseract-colcon.yml): colcon workspace, vcs import, variant pins, activation scripts, recipe tests

## Recipe file mode

For larger projects, put the recipe in one native rattler-build file instead of inline inputs:
there is no `$[[ ]]` escaping, and editors with the rattler-build schema can validate it.

```yaml
    - uses: johnwason/conda-forge-upstream-ci@v1
      with:
        recipe: mylib/.conda/recipe.yaml
        source-dir: mylib
        build-system: colcon        # build-script presets still apply
        cmake-args: |
          - -DBUILD_TESTING=ON
```

```yaml
# mylib/.conda/recipe.yaml
context:
  version: "1.2.0"
package:
  name: mylib
  version: ${{ version }}
requirements:
  host:
    - libboost-devel
    - if: linux
      then: libusb
tests:
  - package_contents:
      lib: [mylib]
```

The file is the base of the recipe. The action only fills in what it leaves out:

| recipe file leaves out | action adds |
|---|---|
| `package.name` / `version` | `name` / `version` inputs |
| `source` | `path:` to `source-dir` (a `source` in the file is used as is; relative paths are resolved from the generated `recipe/` dir, so prefer leaving it out) |
| `build.number` | `build-number` input |
| `build.script` | the generated `build.sh`/`build.bat` for `build-system` (with `build-env`). If the file has its own script, nothing is generated and `cmake`/`ninja` are not added. |
| compilers in `requirements.build` | `compilers`/`stdlib` inputs (skipped if any `compiler(...)` is listed) |
| `about.homepage` | repository URL |

Inline `build-/host-/run-requirements` are appended to the file's lists, and `recipe-extra` is
merged last, so a workflow can still add matrix-specific bits. Files next to the recipe
(`variants.yaml`, patches, scripts) are copied into the feedstock; keep the recipe in its own
directory (e.g. `.conda/`). If it sits in the source root, only a sibling `variants.yaml` is
taken. Multi-output recipes are not supported.

## Tool versions

conda-smithy, conda-forge-ci-setup and rattler-build are installed at their **latest** releases,
like a real feedstock's CI. That is deliberate: the action relies on conda-smithy's generated
scripts and conda-forge-ci-setup's behavior, and upstream changes should break these builds as
early as they would break a feedstock. To hold a version (to bisect a breakage, or keep a release
branch steady), pin it:

```yaml
        tool-versions: |
          rattler-build: 0.81.0
          conda-smithy: ">=2026.12"
```

Known tools: `conda-smithy`, `conda-forge-ci-setup`, `rattler-build`, `vcstool`, `pyyaml`.
`run-local.py` warns when the active environment does not match a pin.

## Conditionals and Jinja

List inputs are YAML lists. An entry can be a rattler-build style conditional:

```yaml
cmake-args: |
  - -DALWAYS=ON
  - if: linux
    then: [-DA=1, -DB=2]
    else: -DC=3
  - if: osx and arm64
    then: -DD=4
```

- **Requirements** (`build-/host-/run-requirements`) go into `recipe.yaml` verbatim and are evaluated by rattler-build.
- **Everything else** (`cmake-args`, `ctest-args`, `cmake-projects`, colcon lists) is evaluated by the action for
  the current platform. Selectors: `unix linux osx win x86_64 aarch64 arm64 linux64 osx64 win64`,
  `target_platform == "linux-64"`, combined with `and`/`or`/`not`.

GitHub evaluates `${{ }}` in workflow inputs before the action sees them. Write recipe Jinja as
`$[[ expr ]]` and the action turns it into `${{ expr }}`, e.g. `- $[[ cdt('mesa-libgl-devel') ]]`.
GitHub expressions such as `${{ env.VERSION }}` or `${{ github.workspace }}` still work and are evaluated first.

In generated scripts, arguments are double-quoted on unix, so `$PREFIX`, `$PYTHON` and other variables expand.
On Windows, `%LIBRARY_PREFIX%` and similar expand.

## Build systems (`build-system`)

| mode | what it runs |
|---|---|
| `cmake` (default) | for each project: `cmake -S -B -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=<prefix> -DCMAKE_PREFIX_PATH=<prefix> $CMAKE_ARGS <cmake-args>`, then build, install, and (if `run-tests`) `ctest <ctest-args>`. `<prefix>` is `$PREFIX`, or `%LIBRARY_PREFIX%` on Windows. |
| `colcon` | `colcon build --merge-install --install-base=<prefix>/<colcon-install-subdir> ... --cmake-args -GNinja ... <cmake-args>`; then, if `run-tests`, source `setup.sh`/`setup.bat`, run `pre-test-script` and `colcon test`. |
| `script` | `build-script` / `build-script-win` verbatim. |

`cmake-projects` builds several CMake projects in order from one source tree. Each project is installed
before the next one configures, so `find_package` finds it:

```yaml
source-dir: ws
cmake-projects: |
  - path: robotraconteur
    test: false
    cmake-args: [-DBUILD_GEN=ON]
  - path: robotraconteur_companion
```

## Inputs

| input | default | |
|---|---|---|
| `recipe` | | rattler-build recipe file to start from; see [Recipe file mode](#recipe-file-mode) |
| `name` | | package name; required unless the recipe file sets it |
| `version`, `build-number` | `0.1.0`, `0` | |
| `source-dir` | `.` | recipe `source: path:` (relative to `github.workspace`); `.gitignore` is honored |
| `vcs-repos`, `vcs-import-dir` | | `vcs import` a `.repos` file (into `<source-dir>/src` for colcon, else `<source-dir>`) |
| `build-system` | `cmake` | `cmake`, `colcon`, `script` |
| `cmake-args`, `ctest-args` | | YAML lists |
| `cmake-source-subdir`, `cmake-projects` | `.` | cmake mode |
| `colcon-build-args`, `colcon-packages-select`, `colcon-packages-up-to`, `colcon-packages-ignore`, `colcon-install-subdir` | | colcon mode |
| `run-tests` | `true` | |
| `pre-build-script(-win)`, `pre-test-script(-win)` | | shell / cmd snippets |
| `build-script(-win)` | | script mode |
| `build-env` | | YAML map passed into the build. rattler-build does not pass the runner environment through, so use this for runner paths and values. |
| `compilers`, `stdlib` | `c cxx`, `c` | `${{ compiler() }}` / `${{ stdlib() }}` entries; set `compilers: " "` to disable |
| `build-requirements`, `host-requirements`, `run-requirements` | | YAML lists; `cmake`, `ninja` and `colcon-common-extensions` are added automatically |
| `activate-script(-win)`, `deactivate-script(-win)` | | installed to `$PREFIX/etc/conda/(de)activate.d` |
| `recipe-extra` | | YAML mapping deep-merged into recipe.yaml (`tests:`, `build: skip:`, `about:` ...) |
| `about-homepage`, `about-summary` | repo URL | |
| `conda-forge-yml` | | merged into conda-forge.yml (`conda_build_tool: rattler-build` is always set) |
| `variant-config` | | `recipe/variants.yaml`, e.g. to hold a pin back: `libboost_devel: ['1.88']` |
| `migrations` | | in-progress conda-forge migrations to apply (e.g. `libboost190`), the same files the conda-forge bot adds to `.ci_support/migrations` |
| `variant` | all for platform | glob(s) on `.ci_support` config names, e.g. `*python3.12*` |
| `rattler-build-args` | `--test skip` | extra `rattler-build build` arguments; `--test native` runs recipe tests |
| `setup-conda` | `true` | install miniforge + `conda-smithy conda-forge-ci-setup rattler-build vcstool pyyaml` into base |
| `tool-versions` | latest | pins for those tools, `name: version` per line; see [Tool versions](#tool-versions) |
| `work-dir` | `$RUNNER_TEMP/upstream-ci-feedstock` | generated feedstock; packages end up in `build_artifacts/` |

Output: `work-dir`.

## Running locally

```bash
conda create -n conda-forge-upstream-ci -c conda-forge conda-smithy conda-forge-ci-setup rattler-build vcstool pyyaml
conda activate conda-forge-upstream-ci

python run-local.py path/to/repo/.github/workflows/conda.yml            # build like CI
python run-local.py path/to/workflow.yml --dry-run                       # generate + regenerate only
python run-local.py path/to/workflow.yml --dry-run --platform win_64     # inspect another platform's build.bat
python run-local.py main.yml --job build-conda --pre-steps \
    --repo robotraconteur/robotraconteur=~/src/robotraconteur            # use a local checkout for another repo
```

What it does:

- **Step.** Finds the job/step that uses `conda-forge-upstream-ci` (`--job`, `--step` to choose one), and the matrix
  entry whose `runs-on` matches your OS (`--matrix key=value` to override).
- **Workspace.** Recreates the CI layout in `./.conda-forge-upstream-ci-local/gh-workspace` (`--staging`) by replaying the
  job's `actions/checkout` steps:
  - the workflow's own repository is copied from your working tree, including uncommitted changes and
    submodules when the step sets `submodules:`;
  - other repositories are cloned, or copied from `--repo OWNER/NAME=PATH`.
- **Earlier steps.** With `--pre-steps`, it runs the job's earlier `run:` steps with working `GITHUB_ENV`/`GITHUB_PATH`
  files. Steps using `sudo` are skipped unless `--allow-sudo`. Other `uses:` steps are skipped.
- **Expressions.** Evaluates the GitHub expressions in `with:` and `if:`: `github.*`, `runner.*`, `matrix.*`, `env.*`,
  plus `contains`/`startsWith`/`format` and similar. Anything else can be supplied with `--var steps.x.outputs.y=VALUE`.
- **Build.** Calls the same code as the action.

`--source-dir DIR` skips staging and builds an existing source tree. It also skips `vcs import`.

Notes:

- `run_conda_forge_build_setup` modifies the *active* environment (`conda config --env`, an activate.d hook),
  exactly as in CI. Use a dedicated environment such as the one above.
- On Windows, `run_conda_forge_build_setup.bat` runs `conda activate base`, as in real feedstocks, so the tools
  must be installed in the **base** environment (`conda install -n base ...`). The action does this in CI.
- Linux builds run directly on the host, not in conda-forge's `linux-anvil` docker image. That matches what
  this action does on GitHub runners.

## Development

```bash
python -m unittest discover -s tests
python tests/make_scratch_workflow.py <workflow.yml> --job <job> --repository OWNER/NAME -o out.yml
```
