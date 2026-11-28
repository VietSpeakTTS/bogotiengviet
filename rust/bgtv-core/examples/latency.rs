//! B1 core keystroke latency — same workload as tests/core/property_tests.cpp (B1), for C++/Rust comparison.
//! Run: cargo run --release --example latency -p bgtv-core
use bgtv_core::*;
use std::time::Instant;

fn main() {
    let words = ["tieengs", "dduwowngf", "nguyeenx", "hoafng", "khuyeenr", "dowwnload", "quas"];
    let mut eng = InputEngine::new();
    let mut us: Vec<f64> = Vec::with_capacity(400_000);
    let total = Instant::now();
    for _ in 0..20000 {
        for w in words {
            for c in w.chars() {
                let ev = InputEvent { kind: EventKind::Text, text: vec![c], ..Default::default() };
                let t0 = Instant::now();
                let plan = eng.prepare(&ev, &EmptyMacros);
                eng.resolve(&ApplyReceipt { plan_id: plan.plan_id, status: ApplyStatus::Applied, ..Default::default() });
                us.push(t0.elapsed().as_secs_f64() * 1e6);
            }
            let sp = InputEvent { kind: EventKind::Boundary, boundary: BoundaryKind::Space, ..Default::default() };
            let plan = eng.prepare(&sp, &EmptyMacros);
            eng.resolve(&ApplyReceipt { plan_id: plan.plan_id, status: ApplyStatus::Applied, ..Default::default() });
        }
    }
    let wall = total.elapsed().as_secs_f64() * 1e3;
    us.sort_by(|a, b| a.partial_cmp(b).unwrap());
    let pct = |p: f64| us[(p * (us.len() - 1) as f64) as usize];
    println!(
        "core keystroke latency (n={}): p50={:.2}us p95={:.2}us p99={:.2}us max={:.1}us wall={:.0}ms",
        us.len(), pct(0.5), pct(0.95), pct(0.99), us[us.len() - 1], wall
    );
}
