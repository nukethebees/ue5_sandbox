use crate::{revision::Repetition, support::Result};
use serde::{Deserialize, Serialize};
use std::collections::{BTreeMap, BTreeSet};

pub type Conditions = BTreeMap<String, String>;

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq, Eq, PartialOrd, Ord)]
pub struct Identity {
    pub metric: String,
    pub unit: String,
    pub dimensions: Conditions,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Summary {
    pub samples: usize,
    pub min: f64,
    pub median: f64,
    pub p95: f64,
    pub max: f64,
}
impl Summary {
    pub fn validate_summary(&self) -> Result<()> {
        if self.samples == 0
            || ![self.min, self.median, self.p95, self.max]
                .iter()
                .all(|x| x.is_finite())
            || self.min > self.median
            || self.median > self.p95
            || self.p95 > self.max
        {
            return Err(
                "Metric summary has no samples, non-finite values, or inconsistent quantiles."
                    .into(),
            );
        }
        Ok(())
    }
    pub fn from_samples(values: impl IntoIterator<Item = f64>) -> Result<Self> {
        let mut values: Vec<_> = values.into_iter().collect();
        if values.is_empty() || !values.iter().all(|v| v.is_finite()) {
            return Err("Run summaries must contain finite values.".into());
        }
        values.sort_by(f64::total_cmp);
        let n = values.len();
        let median = if n % 2 == 0 {
            values[n / 2 - 1] / 2.0 + values[n / 2] / 2.0
        } else {
            values[n / 2]
        };
        Ok(Self {
            samples: n,
            min: values[0],
            median,
            p95: values[(0.95 * n as f64).ceil() as usize - 1],
            max: values[n - 1],
        })
    }
}

#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Metric {
    pub identity: Identity,
    pub summary: Summary,
}

#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Capture {
    pub run_id: String,
    pub directory: String,
    pub repetition: Repetition,
    pub conditions: Conditions,
    pub metrics: Vec<Metric>,
    pub schema_version: u32,
}

#[derive(Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Pair {
    repetition: u32,
    baseline: f64,
    candidate: f64,
    delta: f64,
    delta_percent: Option<f64>,
}
#[derive(Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct PairedMetric {
    pub identity: Identity,
    pub baseline: Summary,
    pub candidate: Summary,
    pub delta: Summary,
    pub delta_percent: Option<Summary>,
    pub pairs: Vec<Pair>,
}
#[derive(Serialize, Deserialize)]
pub struct Comparison {
    pub comparable: bool,
    pub errors: Vec<String>,
    pub metrics: Vec<PairedMetric>,
}

type MetricIndex<'a> = BTreeMap<(&'a str, &'a Conditions), &'a Metric>;

fn index_metrics(metrics: &[Metric]) -> Result<MetricIndex<'_>> {
    let mut map = BTreeMap::new();
    for metric in metrics {
        metric.summary.validate_summary()?;
        if metric.identity.metric.trim().is_empty() || metric.identity.unit.trim().is_empty() {
            return Err("Metric name and unit are required.".into());
        }
        let key = (metric.identity.metric.as_str(), &metric.identity.dimensions);
        if map.insert(key, metric).is_some() {
            return Err("Duplicate metric identity.".into());
        }
    }
    if map.is_empty() {
        return Err("Benchmark contains no metrics.".into());
    }
    Ok(map)
}

pub fn compare_captures(captures: &[Capture]) -> Result<Comparison> {
    let measured: Vec<_> = captures.iter().filter(|c| !c.repetition.warmup).collect();
    let reference = *measured
        .first()
        .ok_or("No complete measured repetitions.")?;
    // Reuse capture indexes across all metric comparisons.
    let mut pairs: BTreeMap<u32, BTreeMap<&str, MetricIndex<'_>>> = BTreeMap::new();
    for &capture in &measured {
        let id = capture.repetition.repetition;
        let side = capture.repetition.side.as_str();
        let pair = pairs.entry(id).or_default();
        if id == 0
            || !["baseline", "candidate"].contains(&side)
            || pair
                .insert(side, index_metrics(&capture.metrics)?)
                .is_some()
        {
            return Err(format!(
                "Repetition {id} requires exactly one measured baseline and one candidate."
            )
            .into());
        }
    }

    for (id, pair) in &pairs {
        if pair.len() != 2 {
            return Err(format!(
                "Repetition {id} requires exactly one measured baseline and one candidate."
            )
            .into());
        }
    }

    let expected = index_metrics(&reference.metrics)?;
    let mut errors = BTreeSet::new();
    for capture in &measured {
        for key in reference.conditions.keys().chain(capture.conditions.keys()) {
            if reference.conditions.get(key) != capture.conditions.get(key) {
                errors.insert(format!("Comparability mismatch: {key}"));
            }
        }
    }
    for actual in pairs.values().flat_map(BTreeMap::values) {
        for key in expected.keys().chain(actual.keys()) {
            match (expected.get(key), actual.get(key)) {
                (Some(a), Some(b)) if a.identity.unit != b.identity.unit => {
                    errors.insert(format!("Unit mismatch: {}", key.0));
                }
                (None, _) | (_, None) => {
                    errors.insert(format!("Missing metric or dimension mismatch: {}", key.0));
                }
                _ => {}
            }
        }
    }
    if !errors.is_empty() {
        return Ok(Comparison {
            comparable: false,
            errors: errors.into_iter().collect(),
            metrics: vec![],
        });
    }
    let mut metrics = Vec::new();
    for (key, metric) in expected {
        let mut values = Vec::new();
        for (&id, pair) in &pairs {
            let baseline = pair["baseline"][&key].summary.median;
            let candidate = pair["candidate"][&key].summary.median;
            let delta = candidate - baseline;
            let delta_percent = (baseline != 0.0).then(|| 100.0 * delta / baseline);
            if !delta.is_finite() || delta_percent.is_some_and(|v| !v.is_finite()) {
                return Err("Metric delta overflowed.".into());
            }
            values.push(Pair {
                repetition: id,
                baseline,
                candidate,
                delta,
                delta_percent,
            });
        }
        metrics.push(PairedMetric {
            identity: metric.identity.clone(),
            baseline: Summary::from_samples(values.iter().map(|v| v.baseline))?,
            candidate: Summary::from_samples(values.iter().map(|v| v.candidate))?,
            delta: Summary::from_samples(values.iter().map(|v| v.delta))?,
            delta_percent: if values.iter().all(|v| v.delta_percent.is_some()) {
                Some(Summary::from_samples(
                    values.iter().map(|v| v.delta_percent.unwrap()),
                )?)
            } else {
                None
            },
            pairs: values,
        });
    }
    Ok(Comparison {
        comparable: true,
        errors: vec![],
        metrics,
    })
}

#[cfg(test)]
#[path = "../tests/results/mod.rs"]
mod tests;
