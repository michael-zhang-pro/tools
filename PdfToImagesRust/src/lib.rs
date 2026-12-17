//! Core PDF-to-images conversion, shared by the GUI and the headless CLI mode.

use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::Sender;
use std::sync::OnceLock;

use image::DynamicImage;
use pdfium_render::prelude::*;

pub const CANCELLED: &str = "已取消";

// pdfium-render keeps a process-wide binding table, so the engine must be
// initialized exactly once even when the user exports several PDFs in a row.
static PDFIUM: OnceLock<Result<Pdfium, String>> = OnceLock::new();

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum OutputFormat {
    Png,
    Jpeg,
    Bmp,
    Tiff,
    Gif,
}

impl OutputFormat {
    pub fn all() -> [Self; 5] {
        [Self::Png, Self::Jpeg, Self::Bmp, Self::Tiff, Self::Gif]
    }

    pub fn label(self) -> &'static str {
        match self {
            Self::Png => "PNG",
            Self::Jpeg => "JPEG",
            Self::Bmp => "BMP",
            Self::Tiff => "TIFF",
            Self::Gif => "GIF",
        }
    }

    pub fn extension(self) -> &'static str {
        match self {
            Self::Png => "png",
            Self::Jpeg => "jpg",
            Self::Bmp => "bmp",
            Self::Tiff => "tif",
            Self::Gif => "gif",
        }
    }

    pub fn parse(value: &str) -> Option<Self> {
        match value.trim().to_ascii_uppercase().as_str() {
            "PNG" => Some(Self::Png),
            "JPG" | "JPEG" => Some(Self::Jpeg),
            "BMP" => Some(Self::Bmp),
            "TIF" | "TIFF" => Some(Self::Tiff),
            "GIF" => Some(Self::Gif),
            _ => None,
        }
    }
}

#[derive(Clone, Debug)]
pub struct ConvertOptions {
    pub pdf_path: PathBuf,
    pub prefix: String,
    pub dpi: u32,
    pub format: OutputFormat,
    pub output_dir: PathBuf,
}

#[derive(Clone, Debug)]
pub enum ConvertMessage {
    Log(String),
    Progress { current: usize, total: usize },
}

pub fn is_pdf(path: &Path) -> bool {
    path.is_file()
        && path
            .extension()
            .and_then(|ext| ext.to_str())
            .map(|ext| ext.eq_ignore_ascii_case("pdf"))
            .unwrap_or(false)
}

/// Returns the first PDF in a directory (sorted by name), or `None`.
pub fn first_pdf_in_dir(dir: &Path) -> Option<PathBuf> {
    let mut found: Vec<PathBuf> = fs::read_dir(dir)
        .ok()?
        .filter_map(|entry| entry.ok().map(|entry| entry.path()))
        .filter(|path| is_pdf(path))
        .collect();
    found.sort();
    found.into_iter().next()
}

pub fn sanitize_prefix(value: &str) -> String {
    let cleaned: String = value
        .chars()
        .map(|c| match c {
            '\\' | '/' | ':' | '*' | '?' | '"' | '<' | '>' | '|' => '_',
            c if c.is_control() => '_',
            c => c,
        })
        .collect();
    let cleaned = cleaned.trim().trim_matches('.').to_string();
    if cleaned.is_empty() {
        "page".to_string()
    } else {
        cleaned
    }
}

fn pdfium_library_path() -> PathBuf {
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            let candidate = dir.join(Pdfium::pdfium_platform_library_name());
            if candidate.is_file() {
                return candidate;
            }
        }
    }
    PathBuf::from(Pdfium::pdfium_platform_library_name())
}

fn pdfium_engine(messages: &Sender<ConvertMessage>) -> Result<&'static Pdfium, String> {
    PDFIUM
        .get_or_init(|| -> Result<Pdfium, String> {
            let library = pdfium_library_path();
            let _ = messages.send(ConvertMessage::Log(format!(
                "加载 PDF 引擎：{}",
                library.display()
            )));
            let bindings = Pdfium::bind_to_library(&library)
                .or_else(|_| Pdfium::bind_to_system_library())
                .map_err(|error| format!("无法加载 PDFium：{error}"))?;
            Ok(Pdfium::new(bindings))
        })
        .as_ref()
        .map_err(Clone::clone)
}

fn save_image(image: &DynamicImage, path: &Path, format: OutputFormat) -> image::ImageResult<()> {
    match format {
        OutputFormat::Png => image.save(path),
        // JPEG, BMP and TIFF encoders reject 4-channel input; GIF wants RGBA.
        OutputFormat::Jpeg | OutputFormat::Bmp | OutputFormat::Tiff => image.to_rgb8().save(path),
        OutputFormat::Gif => image.to_rgba8().save(path),
    }
}

/// Renders every page of `pdf_path` to `{prefix}_{1-based page}.{ext}` in `output_dir`.
/// Existing files with the same name are overwritten.
pub fn convert_pdf(
    options: &ConvertOptions,
    cancel: &AtomicBool,
    messages: &Sender<ConvertMessage>,
) -> Result<usize, String> {
    let pdfium = pdfium_engine(messages)?;
    let document = pdfium
        .load_pdf_from_file(&options.pdf_path, None)
        .map_err(|error| format!("无法打开 PDF：{error}"))?;

    let pages = document.pages();
    let total = pages.len() as usize;
    if total == 0 {
        return Err("PDF 没有页面".to_string());
    }

    fs::create_dir_all(&options.output_dir)
        .map_err(|error| format!("无法创建输出目录：{error}"))?;

    // PDF points are defined at 72 DPI.
    let scale = options.dpi as f32 / 72.0;
    let render_config = PdfRenderConfig::new().scale_page_by_factor(scale);
    let extension = options.format.extension();

    for (index, page) in pages.iter().enumerate() {
        if cancel.load(Ordering::SeqCst) {
            return Err(CANCELLED.to_string());
        }

        let page_number = index + 1;
        let bitmap = page
            .render_with_config(&render_config)
            .map_err(|error| format!("第 {page_number} 页渲染失败：{error}"))?;
        let image = bitmap
            .as_image()
            .map_err(|error| format!("第 {page_number} 页读取位图失败：{error}"))?;
        let output_path = options
            .output_dir
            .join(format!("{}_{}.{}", options.prefix, page_number, extension));
        save_image(&image, &output_path, options.format)
            .map_err(|error| format!("第 {} 页保存失败：{error}", page_number))?;

        let _ = messages.send(ConvertMessage::Log(format!(
            "已导出 {}（{}/{}）",
            output_path
                .file_name()
                .unwrap_or_default()
                .to_string_lossy(),
            page_number,
            total
        )));
        let _ = messages.send(ConvertMessage::Progress {
            current: page_number,
            total,
        });
    }

    Ok(total)
}
