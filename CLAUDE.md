# fyrtur-esphome

ESPHome external component that replaces the IKEA Fyrtur Zigbee/battery controller with an ESP8266 or ESP32 running ESPHome, enabling wired power and native Home Assistant integration.

## On session start

Perform these steps before answering any question:

### 1. Load AION project docs

Read the following files — they are structured AION v3.3 memory files that provide complete project context and save you from having to reverse-engineer the source:

- `docs/project-overview.aion` — purpose, hardware compatibility, connector spec, wire colours
- `docs/motor-protocol.aion` — full UART protocol: frame format, command table, RX packets, position encoding, firmware side-effects
- `docs/component-design.aion` — state machine, calibration flow, NVS persistence, key design decisions

### 2. Check for the AION skill

Check whether the AION skill is installed:
- **Linux / macOS:** `~/.claude/skills/aion-main/SKILL.md`
- **Windows:** `%USERPROFILE%\.claude\skills\aion-main\SKILL.md`

If the file **exists**: load it so you can correctly produce and consume `.aion` files when updating the docs.

If the file **does not exist**: inform the user before proceeding:

> The AION skill is not installed. The `docs/*.aion` files in this project use AION v3.3 format.
> To install the skill and enable correct interpretation of those files, run:
>
> ```bash
> # Linux / macOS
> git clone https://github.com/taita2104/aion ~/.claude/skills/aion-main
> ```
> ```powershell
> # Windows (PowerShell)
> git clone https://github.com/taita2104/aion "$env:USERPROFILE\.claude\skills\aion-main"
> ```
>
> You can continue without it, but AI-assisted doc updates may not conform to the spec.

## Project structure

| Path | Contents |
|---|---|
| `components/fyrtur/` | ESPHome external component source (C++ + Python schema) |
| `examples/` | Ready-to-flash YAML configs for D1 Mini and ESP32 |
| `docs/*.aion` | AION v3.3 structured memory files |

## Doc maintenance

Keep `docs/*.aion` in sync with any changes made to the component, protocol behaviour, or project scope. Use AION v3.3 format (skill spec is the contract). Prefer `CMP` blocks over `RAW`; use `TMPL` for tabular data.
