using System.IO;
using Windows.Data.Pdf;
using Windows.Graphics.Imaging;
using Windows.Storage;
using Windows.Storage.Streams;

namespace PdfToImagesWpf;

public sealed record ConversionProgress(int CurrentPage, int TotalPages, string Message);

internal static class PdfPageRenderer
{
    // Windows.Data.Pdf 的页面尺寸以 96 DIP/in 表示。
    private const double WinRtDpi = 96.0;

    public static async Task<int> ConvertAsync(
        string pdfPath,
        string prefix,
        string outputDirectory,
        int dpi,
        ExportImageFormat format,
        IProgress<ConversionProgress>? progress = null,
        CancellationToken cancellationToken = default)
    {
        Validate(pdfPath, prefix, outputDirectory, dpi, format);

        string fullPdfPath = Path.GetFullPath(pdfPath);
        string fullOutputDirectory = Path.GetFullPath(outputDirectory);
        Directory.CreateDirectory(fullOutputDirectory);

        StorageFile file = await StorageFile.GetFileFromPathAsync(fullPdfPath);
        PdfDocument document = await PdfDocument.LoadFromFileAsync(file);

        int totalPages = checked((int)document.PageCount);
        progress?.Report(new ConversionProgress(0, totalPages, $"PDF 共有 {totalPages} 页，开始转换..."));

        for (uint index = 0; index < document.PageCount; index++)
        {
            cancellationToken.ThrowIfCancellationRequested();

            int pageNumber = checked((int)index + 1);
            using PdfPage page = document.GetPage(index);
            PdfPageRenderOptions options = CreateRenderOptions(page, dpi, format);
            string fileName = $"{prefix}_{pageNumber}{ExportImageFormats.GetExtension(format)}";
            string outputPath = Path.Combine(fullOutputDirectory, fileName);

            using var stream = new InMemoryRandomAccessStream();
            await page.RenderToStreamAsync(stream, options);
            await WriteToFileAsync(stream, outputPath, cancellationToken);

            progress?.Report(new ConversionProgress(pageNumber, totalPages, $"第 {pageNumber}/{totalPages} 页 -> {fileName}"));
        }

        return totalPages;
    }

    private static void Validate(string pdfPath, string prefix, string outputDirectory, int dpi, ExportImageFormat format)
    {
        if (string.IsNullOrWhiteSpace(pdfPath) || !File.Exists(pdfPath))
        {
            throw new FileNotFoundException("PDF 文件不存在。", pdfPath);
        }

        if (!Path.GetExtension(pdfPath).Equals(".pdf", StringComparison.OrdinalIgnoreCase))
        {
            throw new ArgumentException("所选文件不是 PDF 文件。", nameof(pdfPath));
        }

        if (string.IsNullOrWhiteSpace(prefix) || prefix.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
        {
            throw new ArgumentException("文件名前缀为空或包含非法字符。", nameof(prefix));
        }

        if (string.IsNullOrWhiteSpace(outputDirectory))
        {
            throw new ArgumentException("保存目录不能为空。", nameof(outputDirectory));
        }

        if (dpi <= 0)
        {
            throw new ArgumentOutOfRangeException(nameof(dpi), dpi, "DPI 必须大于 0。");
        }

        if (!Enum.IsDefined(format))
        {
            throw new ArgumentOutOfRangeException(nameof(format), format, "不支持的图片格式。");
        }
    }

    private static PdfPageRenderOptions CreateRenderOptions(PdfPage page, int dpi, ExportImageFormat format)
    {
        Windows.Foundation.Size size = page.Size;
        double scale = dpi / WinRtDpi;
        double width = Math.Max(1, size.Width * scale);
        double height = Math.Max(1, size.Height * scale);

        if (width > uint.MaxValue || height > uint.MaxValue)
        {
            throw new InvalidOperationException("页面尺寸超出可导出范围。");
        }

        return new PdfPageRenderOptions
        {
            BitmapEncoderId = ExportImageFormats.GetEncoderId(format),
            DestinationWidth = (uint)Math.Round(width),
            DestinationHeight = (uint)Math.Round(height)
        };
    }

    private static async Task WriteToFileAsync(
        InMemoryRandomAccessStream stream,
        string outputPath,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        ulong length = stream.Size;
        if (length == 0 || length > int.MaxValue)
        {
            throw new IOException("单页渲染结果为空或超出可保存范围。");
        }

        int byteCount = (int)length;
        stream.Seek(0);
        using var reader = new DataReader(stream.GetInputStreamAt(0));

        uint loaded = await reader.LoadAsync((uint)byteCount);
        if (loaded != (uint)byteCount)
        {
            throw new IOException("读取渲染结果失败。");
        }

        var bytes = new byte[byteCount];
        reader.ReadBytes(bytes);
        await File.WriteAllBytesAsync(outputPath, bytes, cancellationToken);
    }
}
