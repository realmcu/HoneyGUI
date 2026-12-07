# realgui/kit/ - Functional Kits

**Purpose:** Opt-in reuse units that bundle one interaction scenario

A kit is a widget plus a stance: it carries a visual style, an interaction
timing and a data interface. Widgets in `realgui/widget/` provide mechanics
only. Anything that assumes a specific scenario belongs here, is enabled per
project and stays off by default.

## Kits

| Kit | Purpose |
|-----|---------|
| gui_card_list | Cover-flow 3-D carousel, one card slot selected at a time |
| gui_menu_cellular | Honeycomb launcher menu, two-axis scroll, per-icon clicks |
| gui_scribble | Dot-matrix handwriting pad, Apple Watch Scribble style |
| gui_soccer | Six app icons on a spinning icosahedron (watch ball menu) |

## Rules

- Dependency direction: core, engine and widgets are available to a kit; a
  widget must never depend on a kit, and kits should not depend on each other.
- One Kconfig switch per kit under "HoneyGUI Kit Configuration", default n,
  selected by the demo or application that needs it.
- Both build systems gate on that switch: SConscript with GetDepend, CMake
  with if(CONFIG_...). Do not glob the sources unconditionally.
- State hard resource needs (PSRAM, large buffers) in the Kconfig help and at
  the top of the public header.

## Anti-Patterns

- Adding a general-purpose widget to this directory - it belongs in widget/
- Enabling a kit by default in Kconfig
- Freeing caches or buffers an application may still hold
