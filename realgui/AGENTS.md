# realgui/ - Core GUI Engine

**Purpose:** Core GUI framework library (not an application)

## Structure

    realgui/
    +-- core/        # Event system, definitions (def_*.h)
    +-- widget/      # 21 UI components
    +-- kit/         # Opt-in functional kits (scenario-specific)
    +-- engine/      # Rendering, fonts, codecs, post-processing
    +-- dc/          # Display controller layer
    +-- input/       # Touch/keyboard handling
    +-- server/      # GUI server components
    +-- 3rd/         # Third-party: Arm2D, box2d, nanovg, stb, h264bsd, Lite3D

## Key Components

| Component | Files | Purpose |
|-----------|-------|---------|
| core/ | 20+ def_*.h | Object model, event types, base structures |
| widget/ | 50+ gui_*.c | All UI widgets |
| kit/ | gui_scribble | Off-by-default kits: a widget plus one scenario |
| engine/ | 40+ | Blit, fonts, codecs, post-fx |
| 3rd/ | 15+ libraries | Arm2D, Lite3D, h264bsd, ezXML |

## Build Integration

- Included via CMakeLists.txt or SConscript in parent
- Linked into: simulator/win32, simulator/web, simulator/keil, lib/*, zephyr
- Kconfig options in Kconfig.gui for feature selection

## Anti-Patterns

- Edit auto-generated cconfig.h - NEVER
- Modify 3rd-party without understanding - WARNING
- Use printf() instead of gui_log() - forbidden