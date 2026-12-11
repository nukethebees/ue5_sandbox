# Unreal conventions

* Use BindWidget for UPROPERTY widgets and meta=(GeneratorRoot) for generated UMG panel roots.
* Consider the Slate DSL; keep gameplay logic out of widgets.
* Use CQTest/Unreal automation for engine/editor dependencies. Register Unreal Automation benchmarks
  under SandboxBenchmarks.
