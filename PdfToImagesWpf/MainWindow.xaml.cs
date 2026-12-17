using System.ComponentModel;
using System.IO;
using Brush = System.Windows.Media.Brush;
using Color = System.Windows.Media.Color;
using Colors = System.Windows.Media.Colors;
using DataFormats = System.Windows.DataFormats;
using DragDropEffects = System.Windows.DragDropEffects;
using DragEventArgs = System.Windows.DragEventArgs;
using MessageBox = System.Windows.MessageBox;
using SolidColorBrush = System.Windows.Media.SolidColorBrush;
using MessageBoxButton = System.Windows.MessageBoxButton;
using MessageBoxImage = System.Windows.MessageBoxImage;
using OpenFileDialog = Microsoft.Win32.OpenFileDialog;
using RoutedEventArgs = System.Windows.RoutedEventArgs;
using Window = System.Windows.Window;

namespace PdfToImagesWpf;

public partial class MainWindow : Window
{
    private static readonly Brush DefaultDropBorderBrush = new SolidColorBrush(Color.FromRgb(0xD1, 0xD5, 0xDB));
    private static readonly Brush DefaultDropBackgroundBrush = new SolidColorBrush(Colors.White);
    private static readonly Brush ActiveDropBorderBrush = new SolidColorBrush(Color.FromRgb(0x10, 0xB9, 0x81));
    private static readonly Brush ActiveDropBackgroundBrush = new SolidColorBrush(Color.FromArgb(40, 0x10, 0xB9, 0x81));

    private CancellationTokenSource? _cancellation;
    private bool _isConverting;

    public MainWindow()
    {
        InitializeComponent();
        OutputDirTextBox.Text = Directory.GetCurrentDirectory();
        DpiTextBox.Text = "300";
        FormatComboBox.ItemsSource = Enum.GetValues<ExportImageFormat>();
        FormatComboBox.SelectedItem = ExportImageFormat.Png;
        AppendLog("PDF 切图工具已就绪。可将 PDF 文件拖入窗口。");
    }

    private void BrowsePdfButton_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = "选择 PDF 文件",
            Filter = "PDF 文件 (*.pdf)|*.pdf",
            CheckFileExists = true,
            Multiselect = false
        };

        if (dialog.ShowDialog() == true)
        {
            PdfPathTextBox.Text = dialog.FileName;
            AppendLog($"已选择 PDF：{dialog.FileName}");
        }
    }

    private void BrowseOutputButton_Click(object sender, RoutedEventArgs e)
    {
        using var dialog = new System.Windows.Forms.FolderBrowserDialog
        {
            Description = "选择图片保存目录",
            ShowNewFolderButton = true
        };

        string current = Clean(OutputDirTextBox.Text);
        if (Directory.Exists(current))
        {
            dialog.SelectedPath = current;
        }

        if (dialog.ShowDialog() == System.Windows.Forms.DialogResult.OK)
        {
            OutputDirTextBox.Text = dialog.SelectedPath;
            AppendLog($"保存目录：{dialog.SelectedPath}");
        }
    }

    private async void ConvertButton_Click(object sender, RoutedEventArgs e)
    {
        if (_isConverting || !TryGetArguments(
                out string pdfPath,
                out string prefix,
                out string outputDir,
                out int dpi,
                out ExportImageFormat format))
        {
            return;
        }

        _cancellation = new CancellationTokenSource();
        SetBusy(true);
        LogTextBox.Clear();
        AppendLog("开始转换...");

        var progress = new Progress<ConversionProgress>(ReportProgress);

        try
        {
            int totalPages = await PdfPageRenderer.ConvertAsync(
                pdfPath,
                prefix,
                outputDir,
                dpi,
                format,
                progress,
                _cancellation.Token);

            StatusTextBlock.Text = "转换完成";
            AppendLog($"转换完成：共生成 {totalPages} 张图片，保存在：{outputDir}");
        }
        catch (OperationCanceledException)
        {
            StatusTextBlock.Text = "已取消";
            AppendLog("转换已取消。");
        }
        catch (Exception ex)
        {
            StatusTextBlock.Text = "转换失败";
            AppendLog($"错误：{ex.Message}");
            MessageBox.Show(this, ex.Message, "转换失败", MessageBoxButton.OK, MessageBoxImage.Error);
        }
        finally
        {
            _cancellation.Dispose();
            _cancellation = null;
            SetBusy(false);
        }
    }

    private void CancelButton_Click(object sender, RoutedEventArgs e)
    {
        if (_cancellation is null || _cancellation.IsCancellationRequested)
        {
            return;
        }

        _cancellation.Cancel();
        CancelButton.IsEnabled = false;
        StatusTextBlock.Text = "正在取消...";
        AppendLog("已发出取消请求，将在当前页完成后停止。");
    }

    private void Window_DragOver(object sender, DragEventArgs e)
    {
        e.Effects = !_isConverting && e.Data.GetDataPresent(DataFormats.FileDrop)
            ? DragDropEffects.Copy
            : DragDropEffects.None;
        e.Handled = true;
    }

    private void Window_Drop(object sender, DragEventArgs e)
    {
        HandleDroppedFiles(e);
        e.Handled = true;
    }

    private void PdfDropBorder_DragEnter(object sender, DragEventArgs e)
    {
        if (_isConverting || !e.Data.GetDataPresent(DataFormats.FileDrop))
        {
            e.Effects = DragDropEffects.None;
            e.Handled = true;
            return;
        }

        e.Effects = DragDropEffects.Copy;
        PdfDropBorder.BorderBrush = ActiveDropBorderBrush;
        PdfDropBorder.Background = ActiveDropBackgroundBrush;
        e.Handled = true;
    }

    private void PdfDropBorder_DragLeave(object sender, DragEventArgs e)
    {
        ResetDropHighlight();
        e.Handled = true;
    }

    private void PdfDropBorder_Drop(object sender, DragEventArgs e)
    {
        ResetDropHighlight();
        HandleDroppedFiles(e);
        e.Handled = true;
    }

    private void ResetDropHighlight()
    {
        PdfDropBorder.BorderBrush = DefaultDropBorderBrush;
        PdfDropBorder.Background = DefaultDropBackgroundBrush;
    }

    private void HandleDroppedFiles(DragEventArgs e)
    {
        if (_isConverting || !e.Data.GetDataPresent(DataFormats.FileDrop))
        {
            return;
        }

        if (e.Data.GetData(DataFormats.FileDrop) is not string[] paths || paths.Length == 0)
        {
            return;
        }

        string? pdf = paths.Select(FindPdfInPath).FirstOrDefault(path => path is not null);
        if (pdf is null)
        {
            ShowValidationError("拖入的内容中没有 PDF 文件。");
            return;
        }

        PdfPathTextBox.Text = pdf;
        AppendLog($"已选择 PDF：{pdf}");
        if (paths.Length > 1)
        {
            AppendLog($"本次拖入 {paths.Length} 项，已选用第一个 PDF。");
        }
    }

    private static string? FindPdfInPath(string path)
    {
        if (Directory.Exists(path))
        {
            return Directory.EnumerateFiles(path, "*.pdf", SearchOption.TopDirectoryOnly)
                .OrderBy(file => file, StringComparer.OrdinalIgnoreCase)
                .FirstOrDefault();
        }

        return File.Exists(path) && Path.GetExtension(path).Equals(".pdf", StringComparison.OrdinalIgnoreCase)
            ? path
            : null;
    }

    private void Window_Closing(object sender, CancelEventArgs e)
    {
        if (!_isConverting)
        {
            return;
        }

        e.Cancel = true;
        StatusTextBlock.Text = "正在取消，稍后可关闭窗口";
        _cancellation?.Cancel();
    }

    private bool TryGetArguments(
        out string pdfPath,
        out string prefix,
        out string outputDir,
        out int dpi,
        out ExportImageFormat format)
    {
        pdfPath = string.Empty;
        prefix = string.Empty;
        outputDir = string.Empty;
        dpi = 0;
        format = ExportImageFormat.Png;

        string pdfInput = Clean(PdfPathTextBox.Text);
        if (pdfInput.Length == 0)
        {
            ShowValidationError("请选择 PDF 文件。");
            return false;
        }

        try
        {
            pdfPath = Path.GetFullPath(pdfInput);
        }
        catch (Exception ex)
        {
            ShowValidationError($"PDF 路径无效：{ex.Message}");
            return false;
        }

        if (!File.Exists(pdfPath))
        {
            ShowValidationError($"PDF 文件不存在：{pdfPath}");
            return false;
        }

        if (!Path.GetExtension(pdfPath).Equals(".pdf", StringComparison.OrdinalIgnoreCase))
        {
            ShowValidationError("所选文件不是 PDF 文件。");
            return false;
        }

        prefix = Clean(PrefixTextBox.Text);
        if (prefix.Length == 0)
        {
            ShowValidationError("请输入文件名前缀。");
            return false;
        }

        if (prefix.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
        {
            ShowValidationError("文件名前缀包含非法字符。");
            return false;
        }

        string outputInput = Clean(OutputDirTextBox.Text);
        if (outputInput.Length == 0)
        {
            outputInput = Directory.GetCurrentDirectory();
        }

        try
        {
            outputDir = Path.GetFullPath(outputInput);
        }
        catch (Exception ex)
        {
            ShowValidationError($"保存目录无效：{ex.Message}");
            return false;
        }

        if (!int.TryParse(DpiTextBox.Text.Trim(), out dpi) || dpi <= 0)
        {
            ShowValidationError("DPI 必须是大于 0 的整数。");
            return false;
        }

        if (FormatComboBox.SelectedItem is not ExportImageFormat selectedFormat)
        {
            ShowValidationError("请选择图片格式。");
            return false;
        }

        format = selectedFormat;
        return true;
    }

    private void ShowValidationError(string message)
    {
        StatusTextBlock.Text = "无法开始转换";
        AppendLog($"错误：{message}");
        MessageBox.Show(this, message, "无法开始转换", MessageBoxButton.OK, MessageBoxImage.Warning);
    }

    private void SetBusy(bool busy)
    {
        _isConverting = busy;
        ConvertButton.IsEnabled = !busy;
        CancelButton.IsEnabled = busy;
        BrowsePdfButton.IsEnabled = !busy;
        BrowseOutputButton.IsEnabled = !busy;
        PdfPathTextBox.IsEnabled = !busy;
        PrefixTextBox.IsEnabled = !busy;
        OutputDirTextBox.IsEnabled = !busy;
        DpiTextBox.IsEnabled = !busy;
        FormatComboBox.IsEnabled = !busy;
    }

    private void ReportProgress(ConversionProgress progress)
    {
        StatusTextBlock.Text = progress.Message;
        ProgressBar.Value = progress.TotalPages == 0
            ? 0
            : (double)progress.CurrentPage / progress.TotalPages * 100;
        AppendLog(progress.Message);
    }

    private void AppendLog(string message)
    {
        LogTextBox.AppendText($"[{DateTime.Now:HH:mm:ss}] {message}{Environment.NewLine}");
        LogTextBox.ScrollToEnd();
    }

    private static string Clean(string value) => value.Trim().Trim('"', '\'');
}
