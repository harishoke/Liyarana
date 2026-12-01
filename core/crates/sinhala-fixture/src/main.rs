//! Prints the fixture report: every case, and a summary. Exits non-zero when
//! the engine got anything wrong that is not a documented fixture erratum.

use sinhala_fixture::{failures, run_all};

/// Where two strings first disagree, with a few code points of context on
/// either side, so joiner-level differences are visible.
fn first_diff(expected: &str, got: &str) -> String {
    let e: Vec<char> = expected.chars().collect();
    let g: Vec<char> = got.chars().collect();
    let mut at = 0;
    while at < e.len() && at < g.len() && e[at] == g[at] {
        at += 1;
    }
    let show = |v: &[char]| -> String {
        let start = at.saturating_sub(4);
        let end = (at + 4).min(v.len());
        v[start..end]
            .iter()
            .map(|c| format!("{c}({:04X}) ", *c as u32))
            .collect()
    };
    format!(
        "at char {}: expected [...{}] got [...{}]",
        at,
        show(&e),
        show(&g)
    )
}

fn main() {
    let results = run_all();
    let mut passed = 0;
    let mut errata = 0;
    for case in &results {
        let mark = if case.ok { "ok" } else { "FAIL" };
        let note = if case.note.is_empty() {
            String::new()
        } else {
            format!("  [erratum: {}]", case.note)
        };
        println!("[{mark}] {}/{}", case.group, case.input);
        if !case.ok || !case.note.is_empty() {
            println!("       expected: {}", case.expected);
            println!("       got:      {}", case.got);
            if !case.ok {
                println!("       {}", first_diff(&case.expected, &case.got));
            }
            println!("       {note}");
        }
        if case.ok {
            passed += 1;
            if !case.note.is_empty() {
                errata += 1;
            }
        }
    }
    let failed = failures(&results).len() as usize;
    println!();
    println!(
        "cases: {} passed, {} failed, {} passed as documented errata",
        passed - errata,
        failed,
        errata
    );
    if failed > 0 {
        std::process::exit(1);
    }
}
