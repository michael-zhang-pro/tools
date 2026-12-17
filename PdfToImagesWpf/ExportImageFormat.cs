using Windows.Graphics.Imaging;

namespace PdfToImagesWpf;

public enum ExportImageFormat
{
    Png,
    Jpeg,
    Bmp,
    Tiff,
    Gif
}

internal static class ExportImageFormats
{
    public static string GetExtension(ExportImageFormat format) => format switch
    {
        ExportImageFormat.Png => ".png",
        ExportImageFormat.Jpeg => ".jpg",
        ExportImageFormat.Bmp => ".bmp",
        ExportImageFormat.Tiff => ".tif",
        ExportImageFormat.Gif => ".gif",
        _ => throw new ArgumentOutOfRangeException(nameof(format), format, "不支持的图片格式。")
    };

    public static Guid GetEncoderId(ExportImageFormat format) => format switch
    {
        ExportImageFormat.Png => BitmapEncoder.PngEncoderId,
        ExportImageFormat.Jpeg => BitmapEncoder.JpegEncoderId,
        ExportImageFormat.Bmp => BitmapEncoder.BmpEncoderId,
        ExportImageFormat.Tiff => BitmapEncoder.TiffEncoderId,
        ExportImageFormat.Gif => BitmapEncoder.GifEncoderId,
        _ => throw new ArgumentOutOfRangeException(nameof(format), format, "不支持的图片格式。")
    };
}
