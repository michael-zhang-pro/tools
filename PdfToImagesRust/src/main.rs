use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, Receiver, Sender};
use std::sync::Arc;
use std::thread::JoinHandle;

use egui::{
    Align, Color32, ComboBox, CornerRadius, DragValue, Frame, Layout, Margin, Pos2, ProgressBar,
    RichText, Stroke, TextEdit, TextStyle, Vec2,
};
use pdf_to_images_rust::{
    convert_pdf, first_pdf_in_dir, is_pdf, sanitize_prefix, ConvertMessage, ConvertOptions,
    OutputFormat, CANCELLED,
};

const BG: Color32 = Color32::from_rgb(0xF5, 0xF3, 0xEE);
const TEXT: Color32 = Color32::from_rgb(0x17, 0x21, 0x2B);
const ACCENT: Color32 = Color32::from_rgb(0x2F, 0x6F, 0xED);
const SUCCESS: Color32 = Color32::from_rgb(0x1B, 0x9E, 0x77);
const BORDER: Color32 = Color32::from_rgb(0xD8, 0xDE, 0xE9);
const MUTED: Color32 = Color32::from_rgb(0x6B, 0x77, 0x85);
const DROP_BG: Color32 = Color32::from_rgb(0xFB, 0xFA, 0xF7);
const DROP_HOVER_BG: Color32 = Color32::from_rgb(0xEA, 0xF0, 0xFE);
const FIELD_BG: Color32 = Color32::from_rgb(0xFF, 0xFF, 0xFF);

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() > 1 && args[1] == "--cli" {
        run_cli(&args);
    } else {
        run_gui();
    }
}

// ---------------------------------------------------------------------------
// Headless mode: --cli <pdf> <prefix> <dpi> <format> <output-dir>
// ---------------------------------------------------------------------------

fn run_cli(args: &[String]) {
    if args.len() < 7 {
        eprintln!(
            "用法: {} --cli <pdf> <prefix> <dpi> <format> <output-dir>",
            args.first()
                .map(String::as_str)
                .unwrap_or("pdf_to_images_rust")
        );
        std::process::exit(2);
    }
    let pdf_path = PathBuf::from(&args[2]);
    let prefix = sanitize_prefix(&args[3]);
    let dpi: u32 = match args[4].parse() {
        Ok(value) if (1..=2400).contains(&value) => value,
        _ => {
            eprintln!("DPI 必须是 1 到 2400 之间的整数");
            std::process::exit(2);
        }
    };
    let format = match OutputFormat::parse(&args[5]) {
        Some(value) => value,
        None => {
            eprintln!("格式必须是 PNG、JPEG、BMP、TIFF 或 GIF");
            std::process::exit(2);
        }
    };
    let options = ConvertOptions {
        pdf_path,
        prefix,
        dpi,
        format,
        output_dir: PathBuf::from(&args[6]),
    };

    let (tx, rx) = mpsc::channel();
    let cancel = Arc::new(AtomicBool::new(false));
    let thread_cancel = Arc::clone(&cancel);
    let thread_tx = tx.clone();
    let handle = std::thread::spawn(move || convert_pdf(&options, &thread_cancel, &thread_tx));
    drop(tx);

    for message in rx {
        match message {
            ConvertMessage::Log(line) => println!("{line}"),
            ConvertMessage::Progress { current, total } => {
                println!("进度 {current}/{total}");
            }
        }
    }

    match handle.join() {
        Ok(Ok(count)) => println!("完成：{count} 页"),
        Ok(Err(error)) => {
            eprintln!("失败：{error}");
            std::process::exit(1);
        }
        Err(_) => {
            eprintln!("失败：转换线程异常退出");
            std::process::exit(1);
        }
    }
}

// ---------------------------------------------------------------------------
// GUI
// ---------------------------------------------------------------------------

fn run_gui() {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("PDF 逐页导出")
            .with_inner_size([880.0, 560.0])
            .with_min_inner_size([760.0, 480.0]),
        ..Default::default()
    };
    let _ = eframe::run_native(
        "PDF 逐页导出",
        options,
        Box::new(|cc| Ok(Box::new(PdfTool::new(cc)) as Box<dyn eframe::App>)),
    );
}

struct PdfTool {
    pdf_path: Option<PathBuf>,
    prefix: String,
    dpi: u32,
    format: OutputFormat,
    output_dir: String,

    running: bool,
    drag_hover: bool,
    progress: f32,
    current: usize,
    total: usize,
    status: String,
    logs: Vec<String>,

    cancel: Arc<AtomicBool>,
    tx: Sender<ConvertMessage>,
    rx: Receiver<ConvertMessage>,
    handle: Option<JoinHandle<Result<usize, String>>>,
}

impl PdfTool {
    fn new(cc: &eframe::CreationContext<'_>) -> Self {
        setup_fonts(&cc.egui_ctx);
        cc.egui_ctx.set_visuals(visuals());
        let output_dir = std::env::current_dir()
            .unwrap_or_else(|_| PathBuf::from("."))
            .to_string_lossy()
            .into_owned();
        let (tx, rx) = mpsc::channel();
        Self {
            pdf_path: None,
            prefix: "page".to_string(),
            dpi: 300,
            format: OutputFormat::Png,
            output_dir,
            running: false,
            drag_hover: false,
            progress: 0.0,
            current: 0,
            total: 0,
            status: "就绪".to_string(),
            logs: Vec::new(),
            cancel: Arc::new(AtomicBool::new(false)),
            tx,
            rx,
            handle: None,
        }
    }

    fn log(&mut self, line: impl Into<String>) {
        self.logs.push(line.into());
        if self.logs.len() > 200 {
            self.logs.remove(0);
        }
    }

    fn accept_dropped_files(&mut self, files: &[egui::DroppedFile]) {
        let mut selected: Option<PathBuf> = None;
        for file in files {
            let Some(path) = file.path.as_ref() else {
                continue;
            };
            if is_pdf(path) {
                selected = Some(path.clone());
                break;
            }
            if path.is_dir() {
                if let Some(found) = first_pdf_in_dir(path) {
                    selected = Some(found);
                    break;
                }
            }
        }
        match selected {
            Some(path) => {
                self.log(format!("已选择 PDF：{}", path.display()));
                self.pdf_path = Some(path);
            }
            None => self.log("拖入的内容中没有 PDF 文件，已忽略。"),
        }
    }

    fn pick_pdf(&mut self) {
        if let Some(path) = rfd::FileDialog::new()
            .add_filter("PDF 文件", &["pdf"])
            .pick_file()
        {
            self.log(format!("已选择 PDF：{}", path.display()));
            self.pdf_path = Some(path);
        }
    }

    fn pick_output_dir(&mut self) {
        if let Some(path) = rfd::FileDialog::new().pick_folder() {
            self.output_dir = path.to_string_lossy().into_owned();
        }
    }

    fn start_conversion(&mut self) {
        if self.running {
            return;
        }
        let Some(pdf_path) = self.pdf_path.clone() else {
            self.log("请先选择 PDF 文件。");
            return;
        };
        if !is_pdf(&pdf_path) {
            self.log("所选文件不是 PDF，已拒绝。");
            return;
        }
        let options = ConvertOptions {
            pdf_path,
            prefix: sanitize_prefix(&self.prefix),
            dpi: self.dpi.clamp(1, 2400),
            format: self.format,
            output_dir: PathBuf::from(&self.output_dir),
        };
        self.cancel.store(false, Ordering::SeqCst);
        self.running = true;
        self.progress = 0.0;
        self.current = 0;
        self.total = 0;
        self.status = "正在导出…".to_string();
        self.log(format!(
            "开始导出：{} · {} DPI · {} · 输出目录 {}",
            options.prefix,
            options.dpi,
            options.format.label(),
            options.output_dir.display()
        ));

        let cancel = Arc::clone(&self.cancel);
        let tx = self.tx.clone();
        self.handle = Some(std::thread::spawn(move || {
            convert_pdf(&options, &cancel, &tx)
        }));
    }
}

impl eframe::App for PdfTool {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        let dropped = ctx.input(|input| input.raw.dropped_files.clone());
        if !dropped.is_empty() && !self.running {
            self.accept_dropped_files(&dropped);
        }
        self.drag_hover = ctx.input(|input| !input.raw.hovered_files.is_empty());

        while let Ok(message) = self.rx.try_recv() {
            match message {
                ConvertMessage::Log(line) => self.log(line),
                ConvertMessage::Progress { current, total } => {
                    self.current = current;
                    self.total = total;
                    self.progress = current as f32 / total.max(1) as f32;
                }
            }
        }

        if self.running
            && self
                .handle
                .as_ref()
                .is_some_and(|handle| handle.is_finished())
        {
            let handle = self.handle.take().expect("finished handle");
            match handle.join() {
                Ok(Ok(count)) => {
                    self.status = format!("完成：已导出 {count} 页");
                    self.progress = 1.0;
                    self.log(format!("导出完成，共 {count} 页。"));
                }
                Ok(Err(error)) => {
                    self.status = if error == CANCELLED {
                        "已取消".to_string()
                    } else {
                        format!("失败：{error}")
                    };
                    self.log(self.status.clone());
                }
                Err(_) => {
                    self.status = "失败：转换线程异常退出".to_string();
                    self.log(self.status.clone());
                }
            }
            self.running = false;
        }

        egui::CentralPanel::default().show(ctx, |ui| {
            ui.add_space(12.0);
            ui.horizontal(|ui| {
                ui.label(RichText::new("PDF 逐页导出").heading().strong().color(TEXT));
                ui.add_space(10.0);
                ui.label(
                    RichText::new("文档处理工作台")
                        .text_style(TextStyle::Small)
                        .color(MUTED),
                );
            });
            ui.add_space(8.0);
            ui.separator();
            ui.add_space(10.0);

            let available = ui.available_width();
            let main_height = (ui.available_height() - 104.0).max(180.0);
            let left_width = (available - 18.0) * 0.6;
            let right_width = available - 18.0 - left_width;
            ui.horizontal(|ui| {
                ui.allocate_ui_with_layout(
                    Vec2::new(left_width, main_height),
                    Layout::top_down(Align::LEFT),
                    |ui| self.drop_zone_ui(ui),
                );
                ui.add_space(18.0);
                ui.allocate_ui_with_layout(
                    Vec2::new(right_width, main_height),
                    Layout::top_down(Align::LEFT),
                    |ui| self.settings_ui(ui),
                );
            });

            ui.add_space(8.0);
            ui.separator();
            ui.add_space(6.0);
            self.bottom_ui(ui);
        });
    }
}

impl PdfTool {
    fn drop_zone_ui(&mut self, ui: &mut egui::Ui) {
        let fill = if self.drag_hover {
            DROP_HOVER_BG
        } else {
            DROP_BG
        };
        let response = Frame::new()
            .inner_margin(Margin::same(18))
            .fill(fill)
            .corner_radius(CornerRadius::same(2))
            .show(ui, |ui| {
                ui.vertical_centered(|ui| {
                    ui.add_space(24.0);
                    ui.label(
                        RichText::new("把 PDF 拖到这里")
                            .size(26.0)
                            .strong()
                            .color(if self.drag_hover { ACCENT } else { TEXT }),
                    );
                    ui.add_space(6.0);
                    ui.label(RichText::new("也可拖入文件夹").size(13.0).color(MUTED));
                    ui.add_space(20.0);
                    let button =
                        egui::Button::new(RichText::new("选择 PDF").color(Color32::WHITE).strong())
                            .fill(ACCENT)
                            .corner_radius(CornerRadius::same(3));
                    if ui.add_sized([132.0, 36.0], button).clicked() {
                        self.pick_pdf();
                    }
                    ui.add_space(18.0);
                    match &self.pdf_path {
                        Some(path) => {
                            ui.label(
                                RichText::new(
                                    path.file_name()
                                        .unwrap_or_default()
                                        .to_string_lossy()
                                        .into_owned(),
                                )
                                .size(14.0)
                                .strong()
                                .color(TEXT),
                            );
                            ui.add_space(4.0);
                            ui.label(
                                RichText::new(path.to_string_lossy().into_owned())
                                    .text_style(TextStyle::Small)
                                    .color(MUTED),
                            );
                        }
                        None => {
                            ui.label(RichText::new("尚未选择文件").size(13.0).color(MUTED));
                        }
                    }
                });
            })
            .response;

        let border = if self.drag_hover { ACCENT } else { BORDER };
        draw_dashed_rect(ui.painter(), response.rect, border, 2.0, 11.0, 7.0);
    }

    fn settings_ui(&mut self, ui: &mut egui::Ui) {
        ui.label(RichText::new("导出设置").size(16.0).strong().color(TEXT));
        ui.add_space(12.0);

        ui.label(RichText::new("文件名前缀").color(MUTED));
        ui.add(TextEdit::singleline(&mut self.prefix).desired_width(ui.available_width()));
        ui.add_space(10.0);

        ui.label(RichText::new("DPI").color(MUTED));
        ui.horizontal(|ui| {
            ui.add(
                DragValue::new(&mut self.dpi)
                    .range(1..=2400)
                    .speed(1)
                    .suffix(" dpi"),
            );
            ui.label(
                RichText::new("默认 300")
                    .text_style(TextStyle::Small)
                    .color(MUTED),
            );
        });
        ui.add_space(10.0);

        ui.label(RichText::new("输出格式").color(MUTED));
        ComboBox::from_id_salt("output_format")
            .selected_text(self.format.label())
            .show_ui(ui, |ui| {
                for format in OutputFormat::all() {
                    ui.selectable_value(&mut self.format, format, format.label());
                }
            });
        ui.add_space(10.0);

        ui.label(RichText::new("输出目录").color(MUTED));
        ui.horizontal(|ui| {
            let width = ui.available_width() - 60.0;
            ui.add(TextEdit::singleline(&mut self.output_dir).desired_width(width));
            if ui.button("浏览…").clicked() {
                self.pick_output_dir();
            }
        });
        ui.add_space(16.0);

        let (label, color) = if self.running {
            ("导出中…", MUTED)
        } else {
            ("开始导出", SUCCESS)
        };
        let button = egui::Button::new(RichText::new(label).color(Color32::WHITE).strong())
            .fill(color)
            .corner_radius(CornerRadius::same(3));
        if ui.add_sized([ui.available_width(), 38.0], button).clicked() {
            self.start_conversion();
        }
    }

    fn bottom_ui(&mut self, ui: &mut egui::Ui) {
        ui.horizontal(|ui| {
            let bar_width = ui.available_width() - 84.0;
            let bar_text = if self.total > 0 {
                format!("{} · {}/{}", self.status, self.current, self.total)
            } else {
                self.status.clone()
            };
            ui.add(
                ProgressBar::new(self.progress)
                    .desired_width(bar_width)
                    .text(bar_text),
            );
            if self.running {
                let cancel_button = egui::Button::new("取消").corner_radius(CornerRadius::same(3));
                if ui.add_sized([76.0, 24.0], cancel_button).clicked() {
                    self.cancel.store(true, Ordering::SeqCst);
                    self.status = "正在取消…".to_string();
                }
            } else {
                ui.label(
                    RichText::new("PDFium 引擎")
                        .text_style(TextStyle::Small)
                        .color(MUTED),
                );
            }
        });
        ui.add_space(4.0);
        egui::ScrollArea::vertical()
            .max_height(46.0)
            .stick_to_bottom(true)
            .show(ui, |ui| {
                for line in &self.logs {
                    ui.label(
                        RichText::new(line)
                            .text_style(TextStyle::Small)
                            .color(MUTED),
                    );
                }
            });
    }
}

fn draw_dashed_rect(
    painter: &egui::Painter,
    rect: egui::Rect,
    color: Color32,
    width: f32,
    dash: f32,
    gap: f32,
) {
    let tl = rect.left_top();
    let tr = rect.right_top();
    let br = rect.right_bottom();
    let bl = rect.left_bottom();
    draw_dashed_line(painter, tl, tr, color, width, dash, gap);
    draw_dashed_line(painter, tr, br, color, width, dash, gap);
    draw_dashed_line(painter, br, bl, color, width, dash, gap);
    draw_dashed_line(painter, bl, tl, color, width, dash, gap);
}

fn draw_dashed_line(
    painter: &egui::Painter,
    a: Pos2,
    b: Pos2,
    color: Color32,
    width: f32,
    dash: f32,
    gap: f32,
) {
    let delta = b - a;
    let length = delta.length();
    if length < 1.0 {
        return;
    }
    let direction = delta / length;
    let mut offset = 0.0;
    while offset < length {
        let end = (offset + dash).min(length);
        painter.line_segment(
            [a + direction * offset, a + direction * end],
            Stroke::new(width, color),
        );
        offset = end + gap;
    }
}

fn setup_fonts(ctx: &egui::Context) {
    let mut fonts = egui::FontDefinitions::default();
    let candidates = [
        ("segoe", "C:/Windows/Fonts/segoeui.ttf"),
        ("simhei", "C:/Windows/Fonts/simhei.ttf"),
    ];
    for (name, path) in candidates {
        if let Ok(data) = std::fs::read(path) {
            fonts
                .font_data
                .insert(name.to_string(), egui::FontData::from_owned(data).into());
            if let Some(family) = fonts.families.get_mut(&egui::FontFamily::Proportional) {
                if name == "segoe" {
                    family.insert(0, name.to_string());
                } else {
                    family.push(name.to_string());
                }
            }
        }
    }
    ctx.set_fonts(fonts);
}

fn visuals() -> egui::Visuals {
    let mut visuals = egui::Visuals::light();
    visuals.window_fill = BG;
    visuals.panel_fill = BG;
    visuals.faint_bg_color = Color32::from_rgb(0xEC, 0xEA, 0xE4);
    visuals.extreme_bg_color = FIELD_BG;
    visuals.widgets.noninteractive.bg_fill = BG;
    visuals.widgets.noninteractive.fg_stroke.color = TEXT;
    visuals.widgets.inactive.bg_fill = FIELD_BG;
    visuals.widgets.inactive.fg_stroke.color = TEXT;
    visuals.widgets.hovered.bg_fill = Color32::from_rgb(0xE8, 0xEE, 0xFB);
    visuals.widgets.hovered.fg_stroke.color = TEXT;
    visuals.widgets.active.bg_fill = Color32::from_rgb(0xDC, 0xE8, 0xFD);
    visuals.widgets.active.fg_stroke.color = TEXT;
    visuals.selection.bg_fill = ACCENT;
    visuals.selection.stroke.color = Color32::WHITE;
    visuals.window_corner_radius = CornerRadius::ZERO;
    visuals.menu_corner_radius = CornerRadius::same(2);
    visuals
}
