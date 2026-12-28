# Third-Party Notices & Attribution

Atlantis is licensed under the **GNU Affero General Public License v3.0 (AGPLv3)** (see `LICENSE`) and builds upon the following open-source works:

1. **Mz950 (`simozzer/Mz950`)** — Copyright © Simon Moscrop, licensed under **AGPLv3**.
   - Source files derived and modified from `simozzer/Mz950`: `Plugin/Source/S950/*` (`Cal.h`, `Engine.h/.cpp`, `Voice.h/.cpp`, `Filter.h`, `Patch.h`, `Disk.*`, `Hfe.*`, `Synth.*`, `SynthPatch.*`) and `Plugin/Source/PluginProcessor.*`, `PluginEditor.*`, `CMakeLists.txt`.
   - Modifications in Atlantis include: exclusive keygroup choke groups, oversampled variable-clock ZOH DAC mode, MF6CN-50 filter saturation & analog output stage, coefficient/trim fast paths, plain UTF-8 JSON `raw_state` support in `PluginProcessor`, and standalone headless C ABI integration.

2. **Z950 (`keebz/Z950`)** — Copyright © Keebz, licensed under the **MIT License**.
   - `Headless/TimeStretch.h` adapts the Akai S1000 v4.4 ROM `CYCLIC` and `INTELL` time-stretch algorithms documented and implemented in `keebz/Z950` (`src/DeepStretch.cpp`).

3. **JUCE 8 (`juce-framework/JUCE`)** — licensed under **AGPLv3** (used solely by the optional `Plugin/` VST3/AU build target; `Headless/` has zero JUCE dependencies).

4. **wokwi-elements (`wokwi/wokwi-elements`)** — Copyright © 2020 Uri Shaked, licensed under the **MIT License**.
   - `Plugin/Source/Lcd/LcdFontA00.h` is converted from `src/lcd1602-font-a00.ts`, a rasterisation of the Hitachi HD44780 A00 character ROM from the HD44780 datasheet. The bit order was reversed on import.
