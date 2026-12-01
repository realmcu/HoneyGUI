#
# Copyright (c) 2026, Realtek Semiconductor Corporation
#
# SPDX-License-Identifier: MIT
#
"""Print what a simulator .config builds, and reject one whose demo cannot be.

Shared by the SCons and CMake simulator builds so both report the same thing.

Usage: python config_summary.py <.config> <example dir>
"""

import os
import re
import subprocess
import sys

PREFIX = "[HoneyGUI]"

_WIDGET_PREFIX = "CONFIG_REALTEK_GUI_WIDGET_"
# Left out of the option list: always on, or already told by the demo line.
_HIDDEN = {"CONFIG_REALTEK_HONEYGUI", "CONFIG_REALTEK_BUILD_EXAMPLE_ANY"}


def _read_enabled(config_path):
    enabled = []
    with open(config_path, encoding="utf-8") as f:
        for line in f:
            key, sep, value = line.strip().partition("=")
            if sep and not key.startswith("#") and value == "y":
                enabled.append(key)
    return enabled


def _read_demos(kconfig_path):
    """Map CONFIG_<name> to its prompt for each entry of the demo choice."""
    demos = {}
    in_choice = False
    current = None
    with open(kconfig_path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if line == "choice":
                in_choice = True
            elif line == "endchoice":
                in_choice = False
                current = None
            elif in_choice:
                match = re.match(r"config\s+(\w+)$", line)
                if match:
                    current = "CONFIG_" + match.group(1)
                    demos[current] = None
                    continue
                match = re.match(r'bool\s+"(.*)"', line)
                if match and current and demos[current] is None:
                    demos[current] = match.group(1)
    return demos


def summarize(config_path, example_dir):
    """Return (lines, error); error is None when the config can be built."""
    enabled = _read_enabled(config_path)
    kconfig_path = os.path.normpath(os.path.join(example_dir, "Kconfig"))
    has_examples = os.path.isfile(kconfig_path)
    demos = _read_demos(kconfig_path) if has_examples else {}
    selected = [s for s in enabled if s in demos]
    error = None

    lines = ["config : " + os.path.abspath(config_path)]
    if selected:
        lines.append("demo   : " + ", ".join(
            "%s (%s)" % (s[len("CONFIG_"):], demos[s] or "no prompt")
            for s in selected))
    elif "CONFIG_REALTEK_BUILD_EXAMPLE_ANY" not in enabled:
        lines.append("demo   : none (engine only)")
    else:
        lines.append("demo   : <unknown>")
        if not has_examples:
            error = ("this .config selects a demo, but %s is missing.\n"
                     "  Run 'git submodule update --init' and build again."
                     % kconfig_path)
        else:
            error = ("this .config selects a demo that %s no longer defines.\n"
                     "  Run 'menuconfig ../../Kconfig.gui' in simulator/win32"
                     " and pick a demo again." % kconfig_path)

    widgets = sorted(s[len(_WIDGET_PREFIX):].lower()
                     for s in enabled if s.startswith(_WIDGET_PREFIX))
    options = sorted(s[len("CONFIG_REALTEK_"):] for s in enabled
                     if not s.startswith(_WIDGET_PREFIX)
                     and s not in _HIDDEN and s not in demos)
    lines.append("widgets: " + (" ".join(widgets) or "none"))
    lines.append("options: " + (" ".join(options) or "none"))
    return lines, error


def _init_examples(example_dir):
    """Check out the example submodule, as a non-recursive clone leaves it empty.

    Only called when example/ is absent, so a submodule the developer has
    moved to another commit is never reset.
    """
    repo_root = os.path.dirname(os.path.abspath(example_dir))
    if not os.path.isfile(os.path.join(repo_root, ".gitmodules")):
        return
    print(PREFIX, "example/ is empty, running"
          " 'git submodule update --init example'")
    sys.stdout.flush()
    try:
        subprocess.run(["git", "-C", repo_root, "submodule", "update",
                        "--init", "example"], check=False)
    except OSError as e:
        sys.stderr.write("%s git failed: %s\n" % (PREFIX, e))


def report(config_path, example_dir):
    """Print the summary; return False when the build must not go on."""
    if not os.path.isfile(config_path):
        sys.stdout.flush()
        sys.stderr.write("%s ERROR: %s not found.\n"
                         "  Run 'menuconfig ../../Kconfig.gui' in"
                         " simulator/win32 first.\n" % (PREFIX, config_path))
        return False
    if ("CONFIG_REALTEK_BUILD_EXAMPLE_ANY" in _read_enabled(config_path)
            and not os.path.isfile(os.path.join(example_dir, "Kconfig"))):
        _init_examples(example_dir)
    lines, error = summarize(config_path, example_dir)
    for line in lines:
        print(PREFIX, line)
    sys.stdout.flush()
    if error:
        sys.stderr.write("%s ERROR: %s\n" % (PREFIX, error))
        return False
    return True


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__.strip().splitlines()[-1])
    sys.exit(0 if report(sys.argv[1], sys.argv[2]) else 1)
