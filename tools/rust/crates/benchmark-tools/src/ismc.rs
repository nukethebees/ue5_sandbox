use crate::cli::{IsmcOptions, IsmcReportOptions};
use crate::{
    results::{self, Capture, Conditions},
    revision::{self, Repetition, Revisions, Run, Source},
    support::*,
};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::{
    fs,
    path::{Path, PathBuf},
    process::Command,
};

#[derive(Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Request {
    pub editor: PathBuf,
    pub width: u32,
    pub height: u32,
    pub instances: u32,
    pub update_percent: f64,
    pub mode: String,
    pub visibility: String,
    pub bounds: String,
    pub custom_data: String,
    pub shadows: bool,
    pub churn: bool,
    pub min_instances: u32,
    pub half_cycle_updates: u32,
    pub replacement_percent: f64,
    pub warmup_updates: u32,
    pub warmup_seconds: f64,
    pub seconds: f64,
    pub trace: bool,
}

impl Request {
    fn parse_ismc_options(args: &IsmcOptions, root: &Path) -> Result<Self> {
        let fallback = PathBuf::from(std::env::var_os("UE_ROOT").unwrap_or_default())
            .join("Engine/Binaries/Win64/UnrealEditor-Cmd.exe");
        let editor = resolve_absolute_path(root, args.editor.as_deref().unwrap_or(&fallback))?;
        if !editor.is_file() {
            return Err(format!(
                "Unreal Editor executable does not exist: '{}'. Use --editor or UE_ROOT.",
                editor.display()
            )
            .into());
        }
        let instances = args.instances;
        let min_instances = args.min_instances.unwrap_or(1000.min(instances));
        if min_instances > instances {
            return Err("--min-instances must not exceed --instances.".into());
        }
        Ok(Self {
            editor,
            width: args.width,
            height: args.height,
            instances,
            update_percent: args.update_percent,
            mode: args.mode.as_str().into(),
            visibility: args.visibility.as_str().into(),
            bounds: args.bounds.as_str().into(),
            custom_data: args.custom_data.as_str().into(),
            shadows: args.shadows,
            churn: args.churn,
            min_instances,
            half_cycle_updates: args.half_cycle_updates,
            replacement_percent: args.replacement_percent,
            warmup_updates: args.warmup_updates,
            warmup_seconds: args.warmup_seconds,
            seconds: args.seconds,
            trace: args.trace,
        })
    }
    pub fn build_comparison_conditions(&self) -> Conditions {
        let mut result: Conditions = [
            ("mode", self.mode.clone()),
            ("visibility", format!("{}_visible", self.visibility)),
            ("bounds", self.bounds.clone()),
            (
                "custom_data",
                if self.custom_data == "none" {
                    "no_custom_data".into()
                } else {
                    format!("{}_rgb", self.custom_data)
                },
            ),
            ("instances", self.instances.to_string()),
            ("update_percent", self.update_percent.to_string()),
            ("shadows", u8::from(self.shadows).to_string()),
            ("churn", u8::from(self.churn).to_string()),
            ("min_instances", self.min_instances.to_string()),
            ("half_cycle_updates", self.half_cycle_updates.to_string()),
            ("replacement_percent", self.replacement_percent.to_string()),
            ("warmup_updates", self.warmup_updates.to_string()),
            ("warmup_seconds", self.warmup_seconds.to_string()),
            ("measurement_seconds", self.seconds.to_string()),
            ("trace", u8::from(self.trace).to_string()),
            ("requested_width", self.width.to_string()),
            ("requested_height", self.height.to_string()),
            ("observed_width", self.width.to_string()),
            ("observed_height", self.height.to_string()),
        ]
        .into_iter()
        .map(|(k, v)| (k.into(), v))
        .collect();
        for (k, v) in [
            ("frame_limits_disabled", "1"),
            ("r.VSync", "0"),
            ("r.VSyncEditor", "0"),
            ("t.MaxFPS", "0"),
            ("r.Editor.Viewport.OverridePIEScreenPercentage", "0"),
            ("r.ScreenPercentage", "100"),
            ("r.DynamicRes.OperationMode", "0"),
        ] {
            result.insert(k.into(), v.into());
        }
        result
    }
    fn build_common_editor_arguments(&self, root: &Path, log: &Path) -> Vec<String> {
        let project = project_directory(root);
        let mut args = vec![
            project.join("Sandbox.uproject").to_string_lossy().into_owned(),
            benchmark_map_path(&project).to_string_lossy().into_owned(),
        ];
        args.extend(
            [
                "-unattended",
                "-nop4",
                "-nosplash",
                "-nosound",
                "-stdout",
                "-FullStdOutLogOutput",
                "-RenderOffscreen",
            ]
            .map(str::to_owned),
        );
        args.push(format!("-abslog={}", log.display()));
        args
    }
    fn build_measurement_editor_arguments(&self, root: &Path, run: &Run) -> Vec<String> {
        let mut args = self.build_common_editor_arguments(root, &run.path("unreal.log"));
        args.extend(["-ExecCmds=r.VSync 0,r.Editor.Viewport.OverridePIEScreenPercentage 0,r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,Automation Now;RunTests SandboxISMC.RemoteBenchmark;Quit".into(),
            "-SandboxISMCBenchmarkEndPIE".into(),format!("-ResX={}",self.width),format!("-ResY={}",self.height),"-ForceRes".into(),"-windowed".into(),
            format!("-SandboxISMCBenchmarkOutput={}",run.directory.display()),format!("-SandboxISMCBenchmarkRunId={}",run.id())]);
        for (key, value) in [
            ("Width", self.width.to_string()),
            ("Height", self.height.to_string()),
            ("Instances", self.instances.to_string()),
            ("UpdatePercent", self.update_percent.to_string()),
            ("Mode", self.mode.clone()),
            ("Visibility", self.visibility.clone()),
            ("Bounds", self.bounds.clone()),
            ("CustomData", self.custom_data.clone()),
            ("Shadows", u8::from(self.shadows).to_string()),
            ("Churn", u8::from(self.churn).to_string()),
            ("MinInstances", self.min_instances.to_string()),
            ("HalfCycleUpdates", self.half_cycle_updates.to_string()),
            ("ReplacementPercent", self.replacement_percent.to_string()),
            ("WarmupUpdates", self.warmup_updates.to_string()),
            ("WarmupSeconds", self.warmup_seconds.to_string()),
            ("Seconds", self.seconds.to_string()),
            ("Trace", u8::from(self.trace).to_string()),
        ] {
            args.push(format!("-SandboxISMCBenchmark{key}={value}"));
        }
        args
    }
}
// A baseline can predate the relocation of the Unreal project.
fn project_directory(root: &Path) -> PathBuf {
    if root.join("Sandbox.uproject").is_file() {
        root.to_owned()
    } else {
        root.join("unreal")
    }
}

fn benchmark_map_path(project: &Path) -> PathBuf {
    project.join("Plugins/SandboxISMCLab/Content/Lab/FT_SandboxISMCBenchmark.umap")
}

#[derive(Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Plan {
    pub output: PathBuf,
    pub candidate: Source,
    pub baseline: Source,
    pub sequence: Vec<Repetition>,
    pub ismc: Option<Request>,
    pub validation_only: bool,
}

fn build_editor(root: &Path, editor: &Path) -> Result<()> {
    let engine = editor
        .ancestors()
        .nth(4)
        .ok_or("Editor must be under Engine/Binaries/Win64")?;
    run_process_inherited(
        root,
        "cmake",
        &[
            "--preset",
            "development",
            &format!("-DUE_ROOT={}", engine.display()),
        ],
    )?;
    run_process_inherited(
        root,
        "cmake",
        &["--build", "--preset", "development", "--target", "editor"],
    )
}

fn validate_measurement_protocol(root: &Path) -> Result<()> {
    let path = project_directory(root)
        .join("Plugins/SandboxISMCLab/Source/SandboxISMCLab/Private/SandboxISMCBenchmarkActor.cpp");
    if !fs::read_to_string(path)
        .unwrap_or_default()
        .contains("SandboxISMCBenchmarkRunId=")
    {
        return Err(format!("SandboxISMC in '{}' lacks the run identity and viewport result protocol. Choose a baseline with the current benchmark harness.",root.display()).into());
    }
    Ok(())
}

fn prepare_shader_cache(
    context: &mut Run,
    source: &Source,
    request: &Request,
    side: &str,
) -> Result<()> {
    let mut run = Run::new(
        &source.root,
        "sandbox-ismc-cache",
        &context.path("preparation"),
        json!(request),
        "",
        false,
    )?;
    let mut args = request.build_common_editor_arguments(&source.root, &run.path("unreal.log"));
    args.push("-ExecCmds=r.VSync 0,r.Editor.Viewport.OverridePIEScreenPercentage 0,r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,Editor.AsyncAssetCompilationFinishAll,Automation Now;SoftQuit".into());
    run.manifest["purpose"] = json!("cache-preparation");
    run.manifest["provenance"] = json!({"source":source,"side":side,"arguments":args});
    for name in ["process.log", "unreal.log"] {
        run.expect_artifact(name)?;
    }
    context.manifest["artifacts"][format!("cache-{side}")] = json!(run.path("manifest.json"));
    context.write_manifest()?;
    println!(
        "Preparing {side} shader/cache data: {}",
        run.directory.display()
    );
    let result = (|| {
        revision::verify_source_unchanged(source)?;
        if !benchmark_map_path(&project_directory(&source.root)).is_file() {
            return Err("SandboxISMC cache preparation map is missing.".into());
        }
        let process = run_process_with_log(
            Command::new(&request.editor)
                .args(args)
                .current_dir(&source.root),
            &run.path("process.log"),
        )?;
        require_process_success(process)?;
        revision::verify_source_unchanged(source)?;
        run.validate_artifacts()
    })();
    run.finish_run(result)
}

fn collect_measurement_captures(plan: &Plan, timeout_seconds: u32) -> Result<Vec<Capture>> {
    let request = plan
        .ismc
        .as_ref()
        .ok_or("SandboxISMC plan has no workload.")?;
    let mut captures = Vec::new();
    for repetition in &plan.sequence {
        let source = if repetition.side == "baseline" {
            &plan.baseline
        } else {
            &plan.candidate
        };
        let mut run = Run::new(
            &source.root,
            "sandbox-ismc",
            &plan.output.join("runs"),
            json!(request),
            "",
            false,
        )?;
        run.manifest["purpose"] = json!(if plan.validation_only {
            "validation"
        } else {
            "measurement"
        });
        let args = request.build_measurement_editor_arguments(&source.root, &run);
        run.manifest["provenance"] = json!({"source":source,"repetition":repetition,"editor":request.editor,"arguments":args});
        for name in ["metrics.csv", "result.json", "unreal.log", "process.log"] {
            run.expect_artifact(name)?;
        }
        if request.trace {
            run.expect_artifact("capture.utrace")?;
        }
        let result = (|| -> Result<Capture> {
            run.set_status("measuring")?;
            let process = crate::unreal::run_editor_with_timeout(
                Command::new(&request.editor)
                    .args(&args)
                    .current_dir(&source.root),
                &run.path("process.log"),
                std::time::Instant::now() + std::time::Duration::from_secs(timeout_seconds.into()),
            )?;
            if !run.path("result.json").is_file() {
                return Err(format!(
                    "Unreal exited with {} without publishing result.json; see '{}'.",
                    process.status,
                    run.directory.display()
                )
                .into());
            }
            let terminal: Value = read_json(&run.path("result.json"))?;
            if terminal["schemaVersion"] != 1 || terminal["runId"] != run.id() {
                return Err("SandboxISMC result schema/run identity mismatch.".into());
            }
            let conditions: Conditions = serde_json::from_value(terminal["conditions"].clone())?;
            run.manifest["comparability"] = json!(conditions);
            run.write_manifest()?;
            if terminal["complete"] != true {
                return Err(format!("SandboxISMC did not complete: {}", terminal["error"]).into());
            }
            results::validate_ismc_conditions(&conditions)?;
            results::validate_ismc_request(&conditions, request)?;
            require_process_success(process)?;
            run.validate_artifacts()?;
            Ok(Capture {
                run_id: run.id().into(),
                directory: run.directory.to_string_lossy().into_owned(),
                repetition: repetition.clone(),
                metrics: results::read_ismc_metrics(&run.path("metrics.csv"), &conditions)?,
                conditions,
                schema_version: 1,
            })
        })();
        captures.push(run.finish_run(result)?);
        write_json(&plan.output.join("captures.json"), &captures)?;
    }
    Ok(captures)
}

pub fn run_ismc_benchmark(
    root: &Path,
    parsed: &IsmcOptions,
    args: &[String],
    comparison: bool,
) -> Result<()> {
    let mut settings = Request::parse_ismc_options(parsed, root)?;
    let timeout_seconds = parsed.timeout_seconds;
    let prepare = parsed.prepare_only;
    let validate = parsed.validate_only;
    let mut repetitions = parsed.repetitions.unwrap_or(if comparison { 2 } else { 1 });
    let mut warmups = parsed.warmup_runs;
    if !comparison
        && (prepare
            || validate
            || parsed.baseline.is_some()
            || parsed.baseline_worktree.is_some()
            || repetitions != 1
            || warmups != 0)
    {
        return Err("Revision and repetition options require sandbox-ismc-revision-ab.".into());
    }
    if validate {
        settings.warmup_updates = 0;
        settings.warmup_seconds = 0.25;
        settings.seconds = 0.5;
        repetitions = 1;
        warmups = 0;
        println!("Validation only: one short A/B pair; no performance conclusions.");
    }
    let supplied = parsed.baseline_worktree.as_deref();
    if comparison && parsed.skip_build && supplied.is_none() {
        return Err("--skip-build requires --baseline-worktree for revision comparisons.".into());
    }
    let command = if comparison {
        "sandbox-ismc-revision-ab"
    } else {
        "sandbox-ismc"
    };
    let parent = format!(".local/benchmarks/{command}");
    let mut context = Run::new(
        root,
        command,
        parsed.output_dir.as_deref().unwrap_or(Path::new(&parent)),
        json!(settings),
        &parsed.label,
        true,
    )?;
    context.manifest["purpose"] = json!(if prepare {
        "preparation"
    } else if validate {
        "validation"
    } else {
        "measurement"
    });
    context.write_manifest()?;
    println!("Artifacts: {}", context.directory.display());
    let result = (|| -> Result<()> {
        let mut revisions = if comparison {
            Some(Revisions::new(
                root,
                parsed
                    .baseline
                    .as_deref()
                    .ok_or("--baseline is required for revision comparisons.")?,
                supplied,
                parsed.keep_baseline_worktree,
                &context.directory,
            )?)
        } else {
            None
        };
        let verify_sources = |candidate: &Source, baseline: &Source| -> Result<()> {
            revision::verify_source_unchanged(candidate)?;
            if comparison {
                revision::verify_source_unchanged(baseline)?;
            }
            Ok(())
        };
        let operation = (|| -> Result<()> {
            let candidate = if let Some(revisions) = &revisions {
                revisions.candidate.clone()
            } else {
                revision::capture_source_identity(root, Some(&context.directory))?
            };
            let baseline = revisions
                .as_ref()
                .map(|r| r.baseline.clone())
                .unwrap_or_else(|| candidate.clone());
            context.manifest["provenance"] = json!({"candidate":candidate,"baseline":if comparison{Some(&baseline)}else{None},"baselineOwned":revisions.as_ref().map(|r|r.owned),
                "orchestrator":std::env::current_exe()?,"effectiveArguments":args});
            context.write_manifest()?;
            validate_measurement_protocol(&candidate.root)?;
            if comparison {
                validate_measurement_protocol(&baseline.root)?;
            }
            if !parsed.skip_build {
                build_editor(&candidate.root, &settings.editor)?;
                if let Some(revisions) = &revisions
                    && !revision::paths_equal(&baseline.root, &candidate.root)
                {
                    if revisions.owned {
                        revision::initialize_submodules(
                            &baseline.root,
                            Some(&candidate.root),
                            None,
                        )?;
                    }
                    build_editor(&baseline.root, &settings.editor)?;
                }
            }
            verify_sources(&candidate, &baseline)?;
            if prepare {
                context.expect_artifact("preparation.json")?;
                write_json(
                    &context.path("preparation.json"),
                    &json!({"candidate":candidate,"baseline":baseline,"baselineOwned":revisions.as_ref().unwrap().owned,
                    "retainedBaselinePath":baseline.root,"workload":settings}),
                )?;
                context.set_status("prepared")?;
                revisions.as_mut().unwrap().keep = true;
                println!("Prepared baseline retained: {}", baseline.root.display());
                return Ok(());
            }
            prepare_shader_cache(&mut context, &candidate, &settings, "candidate")?;
            if comparison {
                prepare_shader_cache(&mut context, &baseline, &settings, "baseline")?;
            }
            let sequence = if comparison {
                revision::balanced_repetitions(repetitions, warmups)
            } else {
                vec![Repetition {
                    sequence: 1,
                    repetition: 1,
                    side: "candidate".into(),
                    warmup: false,
                }]
            };
            let plan = Plan {
                output: context.directory.clone(),
                candidate,
                baseline,
                sequence,
                ismc: Some(settings),
                validation_only: validate,
            };
            for name in ["sequence.json", "measurement-plan.json"] {
                context.manifest["artifacts"][name] = json!(context.path(name));
            }
            write_json(&context.path("sequence.json"), &plan.sequence)?;
            write_json(&context.path("measurement-plan.json"), &plan)?;
            context.expect_artifact("captures.json")?;
            context.set_status("measuring")?;
            verify_sources(&plan.candidate, &plan.baseline)?;
            let captures = collect_measurement_captures(&plan, timeout_seconds)?;
            verify_sources(&plan.candidate, &plan.baseline)?;
            context.validate_artifacts()?;
            context.manifest["comparability"] = json!(captures[0].conditions);
            if comparison {
                let comparable = results::write_ismc_comparison_reports(
                    &context.directory,
                    &context.manifest,
                    &plan,
                    &captures,
                )?;
                for name in ["comparison.json", "comparison.csv", "comparison.md"] {
                    context.expect_artifact(name)?;
                }
                if !comparable {
                    context.manifest["failure"] =
                        json!("Comparison conditions or metric identities differ.");
                    context.set_status("incomparable")?;
                    return Err("Comparison is incomparable; see comparison.json.".into());
                }
            }
            context.set_status("complete")
        })();
        if let Some(revisions) = revisions {
            revisions.cleanup_worktrees(operation)
        } else {
            operation
        }
    })();
    if let Err(error) = &result
        && context.manifest["status"] != "incomparable"
    {
        context.manifest["failure"] = json!(error.to_string());
        context.set_status("failed")?;
    }
    result
}

pub fn regenerate_comparison_reports(args: &IsmcReportOptions) -> Result<()> {
    let directory = resolve_absolute_path(&std::env::current_dir()?, &args.run_dir)?;
    let manifest: Value = read_json(&directory.join("manifest.json"))?;
    if manifest["schemaVersion"] != 1
        || manifest["benchmark"] != "sandbox-ismc-revision-ab"
        || !["complete", "incomparable"].contains(&manifest["status"].as_str().unwrap_or(""))
    {
        return Err("Run directory is not a completed SandboxISMC revision comparison.".into());
    }
    let plan: Plan = read_json(&directory.join("measurement-plan.json"))?;
    let sequence: Vec<Repetition> = read_json(&directory.join("sequence.json"))?;
    if sequence != plan.sequence {
        return Err("Comparison plan and sequence disagree.".into());
    }
    let captures: Vec<Capture> = read_json(&directory.join("captures.json"))?;
    if !results::write_ismc_comparison_reports(&directory, &manifest, &plan, &captures)? {
        return Err("Comparison is incomparable.".into());
    }
    println!("Reports regenerated: {}", directory.display());
    Ok(())
}

#[cfg(test)]
#[path = "../tests/ismc/mod.rs"]
mod tests;
