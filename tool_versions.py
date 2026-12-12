#!/usr/bin/env python3
"""Tool versions for conda-forge-upstream-ci (standard library only).

By default the action installs the **latest** conda-smithy, conda-forge-ci-setup
and rattler-build, like a real feedstock's CI. That is intentional: changes in
conda-forge's tooling should break these builds as early as they would break a
feedstock. The conda-forge pinning (dependency versions) is always the current one.

The ``tool-versions`` input pins tools when needed (e.g. to bisect a breakage or
hold a release branch steady), one ``name: spec`` per line (``name=spec`` works too)::

    tool-versions: |
      rattler-build: 0.81.0
      conda-smithy: ">=2026.12"

``python tool_versions.py [OVERRIDES]`` prints the conda specs, one per line.
"""

from __future__ import annotations

import re
import sys

# Tools the action installs. "latest" = unpinned (the default for all of them).
DEFAULT_TOOL_VERSIONS: dict[str, str] = {
    "conda-smithy": "latest",
    "conda-forge-ci-setup": "latest",
    "rattler-build": "latest",
    "vcstool": "latest",
    "pyyaml": "latest",
}

UNPINNED = ("", "latest", "*")
_NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.-]*$")


class ToolVersionError(ValueError):
    pass


def parse_overrides(text: str) -> dict[str, str]:
    """Parse ``name: spec`` / ``name=spec`` lines; ``#`` starts a comment."""
    out: dict[str, str] = {}
    for raw in (text or "").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        m = re.match(r"^([^:=\s]+)\s*(?::|=)\s*(.*)$", line)
        if not m or not _NAME.match(m.group(1)):
            raise ToolVersionError(f"tool-versions: cannot parse {raw.strip()!r} (expected 'name: version')")
        name, spec = m.group(1), m.group(2).strip().strip("'\"")
        if name not in DEFAULT_TOOL_VERSIONS:
            raise ToolVersionError(
                f"tool-versions: unknown tool {name!r} (known: {', '.join(DEFAULT_TOOL_VERSIONS)})"
            )
        out[name] = spec
    return out


def resolved_versions(overrides_text: str = "") -> dict[str, str]:
    versions = dict(DEFAULT_TOOL_VERSIONS)
    versions.update(parse_overrides(overrides_text))
    return versions


def conda_specs(overrides_text: str = "") -> list[str]:
    """Conda match specs, e.g. ``rattler-build=0.81.0`` or ``vcstool`` if unpinned."""
    specs = []
    for name, ver in resolved_versions(overrides_text).items():
        if ver.lower() in UNPINNED:
            specs.append(name)
        elif re.match(r"^[0-9]", ver):
            specs.append(f"{name}={ver}")  # conda: "=1.2" matches 1.2 and 1.2.*
        else:
            specs.append(f"{name}{ver}")  # explicit operator, e.g. ">=0.81"
    return specs


def version_matches(installed: str, wanted: str) -> bool:
    """Loose check used by run-local.py: does an installed version satisfy a pin?"""
    if wanted.lower() in UNPINNED:
        return True
    if not re.match(r"^[0-9]", wanted):
        return True  # operator specs are not checked locally
    return installed == wanted or installed.startswith(wanted + ".")


def main(argv: list[str]) -> int:
    try:
        for spec in conda_specs(argv[0] if argv else ""):
            print(spec)
    except ToolVersionError as e:
        print(f"::error::{e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
