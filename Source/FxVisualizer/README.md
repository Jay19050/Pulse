# FxSound Mac visualizer

Adapted from [okku007/fxsound-macos, experimental](https://github.com/okku007/fxsound-macos/tree/5cb48a9ea251a283871c17fd303539072e289e7e/FxSoundMac/Source)
under the [GNU Affero General Public License v3](LICENSE).

Adapted on 2026-12-27. The marked files come from UI/Visualizer and Visualizer. Pulse uses its own theme,
renames SpectrumAnalyzer to MonitorSpectrum, and replaces the Mac controller
with an EQ preview. The spectrum uses a shorter 2,048-sample window for faster
response. The amber curve shows live output levels by default. Choose **Edit EQ**
to drag a dot vertically or double-click to zero it. **Done** restores live levels. The preview only processes a copy of captured audio for display.

The goniometer starts in FIT mode. Click it to toggle raw amplitude. Both clouds
use the same display scale. Correlation and level readings use the original samples.
