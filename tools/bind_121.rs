// SPDX-License-Identifier: AGPL-3.0-only
// Local build step, regular GR IV 1.21 only. No generic firmware reader.
use anyhow::{ensure, Context, Result};
use grkit_build::{firmware::sha256, target, verify_firmware};
use std::{env, fmt::Write, fs, path::PathBuf};

const CHECKS: &[(&str, u32)] = &[
    ("tenaf_detect", 0x53897048),
    ("tenaf_release", 0x53897058),
    ("tenaf_report", 0x53897060),
    ("tenaf_read", 0x5360f564),
    ("tenaf_plan", 0x5361b3d4),
    ("tenaf_window", 0x5361591c),
    ("tenaf_gate", 0x5360f5b8),
    ("tenaf_select", 0x53614c5c),
];

fn main() -> Result<()> {
    let filename = PathBuf::from(
        env::args_os()
            .nth(1)
            .context("Supply the official 1.21 file")?,
    );
    let target = target::find("gr4-1.21")?;
    let image = verify_firmware(&filename, target)?;
    let file = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("src/target/gr4_121.rs");
    let mut profile = fs::read_to_string(&file)?;
    ensure!(
        sha256(profile.as_bytes())
            == "34051ac2ba462b683011501fbe71f0196f068661bc916f1dbb543c473c13f696",
        "Unexpected GRKit source"
    );
    let mut extra = String::new();
    for &(name, address) in CHECKS {
        let original = hex::encode(image.read(address, 4)?);
        writeln!(extra, "    (\"{name}\", {address:#x}, \"{original}\"),")?;
    }
    profile.insert_str(21770, &extra);
    ensure!(
        sha256(profile.as_bytes())
            == "4f2097a783436d89385df1ae2b11f2a035e5d475b0f5c419ed03aacd6a13a01b",
        "The 1.21 compatibility checks do not match"
    );
    fs::write(file, profile)?;
    Ok(())
}
