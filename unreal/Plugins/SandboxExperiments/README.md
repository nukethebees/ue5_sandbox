# Open a showcase

Enable `SandboxExperiments` in the [Unreal project](../../Sandbox.uproject), rebuild with `cmake --build --preset debug-game-editor`, and open the editor.

**Energy bomb.** Open `/SandboxExperiments/ShaderShowcase/EnergyBombShowcase` and press **Play**. A spherical shockwave expands to a 120 m radius around a cluster of crystal spikes. Their tips extend and fade while their bases stay joined. The central burst and four smaller variants repeat every 3.8 seconds. Select **Energy Bomb** in the Outliner to edit the central burst under **Settings** or change the surrounding bursts under **Variants**. Start delays take effect when Play begins. Select **Showcase Exposure and Bloom** to tune bloom under fixed exposure.

**Lasers.** Open `/SandboxExperiments/ShaderShowcase/LaserShowcase` to see the static gameplay turret beams in the editor. From left to right, blue, green and red have radii of 25, 80 and 180 cm. Press **Play** for the fixed camera view.

**Shaders.** Choose **Window → Sandbox Shaders → Open Shader Showcase**. Select an actor to edit its settings. [Effects catalog](../SandboxShaders/README.md#shader-experiments)

**UI.** In `/SandboxExperiments/UIExamples`, right-click a widget and choose **Run Editor Utility Widget**. For a command-line benchmark, run `cmake --build --preset debug-game-editor --target <target>`.

| Widget | Shows | Benchmark target |
| --- | --- | --- |
| `EUW_SandboxUIShowcase` | Live SandboxUI gallery | — |
| `EUW_HeatmapRDGShowcase` | RDG versus Slate custom vertices | `heatmap-benchmark` |
| `EUW_Radar3DShowcase` | Production radar with synthetic contacts | `radar-3d-benchmark` |
| `EUW_Scatter3DShowcase` | Depth-tested point clusters | `scatter-3d-benchmark` |
| `EUW_VolumeHeatmap3DShowcase` | Dense volume rendered in slices | `volume-heatmap-3d-benchmark` |
