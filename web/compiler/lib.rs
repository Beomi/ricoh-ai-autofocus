// SPDX-License-Identifier: AGPL-3.0-only
// Browser adapter for GRKit 1.8.2, built inside a disposable pinned checkout.
use anyhow::{bail, ensure, Context, Result};
use grkit_core::grm::{Import, Module, Segment};
use grkit_core::{camera, card, firmware, packaging, runtime, Files};
use std::cell::RefCell;

#[allow(dead_code, unused_imports)]
mod arm;
use arm::elf_module;
include!("convert.rs");

thread_local! {
    static INPUT: RefCell<Vec<Vec<u8>>> = RefCell::new(vec![vec![]; 3]);
    static OUTPUT: RefCell<Vec<u8>> = const { RefCell::new(Vec::new()) };
}

#[no_mangle]
pub extern "C" fn reserve(slot: usize, len: usize) -> *mut u8 {
    INPUT.with_borrow_mut(|v| {
        v[slot].resize(len, 0);
        v[slot].as_mut_ptr()
    })
}

#[no_mangle]
pub extern "C" fn output_len() -> usize {
    OUTPUT.with_borrow(Vec::len)
}

fn pack(files: Files) -> Vec<u8> {
    let mut bytes = Vec::new();
    for (name, data) in files {
        bytes.extend_from_slice(name.as_bytes());
        bytes.push(0);
        bytes.extend_from_slice(&(data.len() as u32).to_le_bytes());
        bytes.extend(data);
    }
    bytes
}

fn build(step: u32, input: &[Vec<u8>]) -> Result<Vec<u8>> {
    let first = &input[0];
    match step {
        0 => {
            // Caller checks the full official file digest before this point.
            let decoded = firmware::decode(first)?;
            Ok(firmware::rtos_section(&decoded)?.to_vec())
        }
        1 => Ok(arm::elf_text_relocations(first)?.0),
        2 => {
            let mut module = convert("TENAF", 3, first, &[])?;
            module.order = 90;
            for png in [
                include_bytes!("tiles/0.png").as_slice(),
                include_bytes!("tiles/1.png"),
                include_bytes!("tiles/2.png"),
                include_bytes!("tiles/3.png"),
                include_bytes!("tiles/4.png"),
            ] {
                let (width, height, pixels) = grkit_core::png::decode_rgba8(png)?;
                ensure!((width, height) == (40, 40), "Invalid tile");
                module.tiles.extend(pixels);
            }
            module.encode()
        }
        3 => {
            let camera = camera::find("gr4")?;
            let release = runtime::FastRelease::new(camera, "1.21")?;
            runtime::check_fast_file(&release, &input[1])?;
            let fast = Files::from([(release.path(), input[1].clone())]);
            let mut files =
                runtime::runtime_files_with(first, &fast, runtime::icon_stride("gr4-1.21")?);
            files.insert(
                card::FRESH_FILE.into(),
                packaging::FRESH_NOTE.as_bytes().to_vec(),
            );
            files.insert(card::PACKAGE_LIST.into(), b"TENAF.GRM\n".to_vec());
            files.insert("SCRIPT/GRKIT/MODULES/TENAF.GRM".into(), input[2].clone());
            files.extend(runtime::activation_files(camera));
            Ok(pack(files))
        }
        4 => Ok(pack(runtime::activation_files(camera::find("gr4")?))),
        _ => bail!("Invalid build step"),
    }
}

#[no_mangle]
pub extern "C" fn run(step: u32) -> *const u8 {
    INPUT.with_borrow(|input| {
        OUTPUT.with_borrow_mut(|output| {
            *output = build(step, input).expect("Invalid build input");
            output.as_ptr()
        })
    })
}

#[no_mangle]
pub extern "C" fn plan_size() -> usize {
    grkit_core::abi::PLAN_MAX_SIZE
}
