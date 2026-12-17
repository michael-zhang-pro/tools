use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

const PDFIUM_URL: &str = "https://github.com/bblanchon/pdfium-binaries/releases/download/chromium%2F8206/pdfium-win-x64.tgz";

fn main() {
    let manifest = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR"));
    let out = PathBuf::from(env::var("OUT_DIR").expect("OUT_DIR"));
    let cache_dir = manifest.join("pdfium_bin");
    let cached = cache_dir.join("pdfium.dll");

    if !cached.is_file() {
        download_pdfium(&cache_dir);
    }
    assert!(
        cached.is_file(),
        "PDFium DLL was not placed at {}",
        cached.display()
    );

    // OUT_DIR lives under <target>/<profile>/build/...; walk up to the profile
    // directory so the DLL ends up next to the executable.
    let profile_dir = out
        .ancestors()
        .find(|path| {
            matches!(
                path.file_name().and_then(|name| name.to_str()),
                Some("debug") | Some("release")
            )
        })
        .expect("could not find the target profile directory from OUT_DIR");
    fs::create_dir_all(profile_dir).expect("could not create target profile directory");
    let deployed = profile_dir.join("pdfium.dll");
    fs::copy(&cached, &deployed)
        .unwrap_or_else(|e| panic!("could not copy PDFium DLL to {}: {e}", deployed.display()));

    println!("cargo:rerun-if-changed={}", cached.display());
    println!("cargo:rustc-env=PDFIUM_DLL_PATH={}", deployed.display());
}

fn download_pdfium(dir: &Path) {
    fs::create_dir_all(dir).expect("could not create PDFium cache directory");
    let archive = dir.join("pdfium.tgz");

    let mut ok = false;
    for _ in 0..4 {
        let status = Command::new("curl.exe")
            .args([
                "-L",
                "-sS",
                "--retry",
                "3",
                "--retry-all-errors",
                "--max-time",
                "300",
                "-o",
            ])
            .arg(&archive)
            .arg(PDFIUM_URL)
            .status();
        let big_enough = fs::metadata(&archive)
            .map(|m| m.len() > 1_000_000)
            .unwrap_or(false);
        if matches!(status, Ok(s) if s.success()) && big_enough {
            ok = true;
            break;
        }
    }
    assert!(
        ok,
        "failed to download PDFium binaries from {PDFIUM_URL}; place pdfium.dll in {} and retry",
        dir.display()
    );

    let status = Command::new("tar.exe")
        .arg("-xzf")
        .arg(&archive)
        .arg("-C")
        .arg(dir)
        .status()
        .expect("could not run tar.exe to extract PDFium");
    assert!(status.success(), "could not extract PDFium archive");

    let extracted = dir.join("bin").join("pdfium.dll");
    assert!(
        extracted.is_file(),
        "archive did not contain bin/pdfium.dll"
    );
    fs::copy(&extracted, dir.join("pdfium.dll")).expect("could not cache PDFium DLL");
    let _ = fs::remove_file(&archive);
}
