"""Adapt the DSP sections of a local, unmodified NitroTron3 checkout."""
from pathlib import Path
import subprocess

REVISION = "d259c25317bd86f700f7f04817c0a0e75b3745fa"
source = Path("upstream/pedals/nitrotron3/main.cpp")
if not source.exists():
    raise SystemExit("Clone NitroTron3 first. See experiments/nitrotron3/README.md.")
git = ["git", "-C", "upstream"]
revision = subprocess.check_output([*git, "rev-parse", "HEAD"], text=True).strip()
if revision != REVISION:
    raise SystemExit(f"Use NitroTron3 at {REVISION}")
if subprocess.check_output([*git, "status", "--porcelain", "--", "src/core", "pedals/nitrotron3"]):
    raise SystemExit("Use a clean NitroTron3 checkout for the DSP sources.")

text = source.read_text(encoding="utf-8")


def section(start, stop):
    offset = text.index(start)
    return text[offset:text.index(stop, offset)]


# The upstream DSP shares one translation unit with the Hothouse hardware
# and preset manager. Keep only the processors, their state and initialization.
includes = section('#include "constants.h"', 'using clevelandmusicco')
state = section('DroneOsc     drone_osc;', '// Preset system + flash storage')
dsp = section('enum DroneMode', '// Audio callback — dispatches')
init = section('  drone_osc.Init(sr);', '  led_status.Init(')
if dsp.count("preset.GetEditBuffer()") != 3:
    raise SystemExit("Expected three processors with preset reads")
body = (
    f"// Generated from NitroTron3 {REVISION} (GPLv3). See upstream/LICENSE.\n"
    + includes.replace('#include "preset_system.h"', '')
    + state
    + dsp.replace('Led led_bypass;', '').replace('Led led_status;', '')
         .replace('preset.GetEditBuffer()', 'settings')
    + 'void InitDsp(float sr) {\n' + init + '}\n'
)
output = Path("generated/dsp.inc")
output.parent.mkdir(exist_ok=True)
if not output.exists() or output.read_text(encoding="utf-8") != body:
    output.write_text(body, encoding="utf-8")
