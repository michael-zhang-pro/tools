"""
PDF 切图工具 - 将 PDF 按页码转换为 300 DPI PNG 图片

使用方法:
    python pdf_to_images.py
    按提示输入 PDF 路径、文件名前缀和图片保存目录即可
"""

try:
    import pymupdf as fitz  # PyMuPDF >= 1.24 的规范导入名
except ImportError:
    import fitz  # 兼容旧版本
import os
import sys


def pdf_to_images(pdf_path, prefix, output_dir=".", dpi=300):
    """
    将 PDF 每一页转换为 PNG 图片

    Args:
        pdf_path: PDF 文件路径
        prefix: 输出文件名前缀
        output_dir: 输出目录，默认当前目录
        dpi: 图片分辨率，默认 300
    """
    # 检查文件是否存在
    if not os.path.exists(pdf_path):
        print(f"错误: 文件不存在 - {pdf_path}")
        return False

    # 检查是否是 PDF 文件
    if not pdf_path.lower().endswith(".pdf"):
        print(f"错误: 不是 PDF 文件 - {pdf_path}")
        return False

    try:
        # 打开 PDF
        doc = fitz.open(pdf_path)
    except Exception as e:
        print(f"错误: 无法打开 PDF 文件 - {e}")
        return False

    total_pages = len(doc)
    print(f"PDF 共有 {total_pages} 页，开始转换...")

    # 遍历每一页
    for page_num in range(total_pages):
        page = doc.load_page(page_num)

        # 渲染为 300 DPI 图片
        # PyMuPDF 中 dpi 参数: matrix = fitz.Matrix(dpi/72, dpi/72)
        zoom = dpi / 72
        matrix = fitz.Matrix(zoom, zoom)
        pix = page.get_pixmap(matrix=matrix)

        # 生成文件名: {prefix}_{page_number}.png
        output_filename = f"{prefix}_{page_num + 1}.png"
        output_path = os.path.join(output_dir, output_filename)

        # 保存图片
        pix.save(output_path)
        print(f"  第 {page_num + 1}/{total_pages} 页 -> {output_filename}")

    doc.close()
    print(f"\n转换完成! 共生成 {total_pages} 张图片，保存在: {os.path.abspath(output_dir)}")
    return True


def _pause():
    """仅在以 exe 双击运行时(控制台窗口模式)暂停,避免黑框闪退"""
    # sys.frozen 在 PyInstaller 打包后为 True;python 脚本运行时不暂停
    if getattr(sys, "frozen", False):
        input("\n按 Enter 键退出...")


def main():
    print("=" * 50)
    print("PDF 切图工具 (300 DPI PNG)")
    print("=" * 50)

    # 交互式输入 PDF 路径（兼容从 Windows“复制文件地址”粘贴的带引号路径）
    pdf_path = input("\n请输入 PDF 文件路径: ").strip().strip('"').strip("'")

    # 交互式输入文件名前缀
    prefix = input("请输入输出文件名前缀: ").strip()

    # 交互式输入输出目录（兼容带引号路径；直接回车默认保存到当前目录）
    output_dir = input("请输入图片保存目录 (回车=当前目录): ").strip().strip('"').strip("'")
    if not output_dir:
        output_dir = "."
    try:
        os.makedirs(output_dir, exist_ok=True)
    except OSError as e:
        print(f"错误: 无法创建输出目录 - {e}")
        sys.exit(1)
    print(f"图片将保存到: {os.path.abspath(output_dir)}")

    print("-" * 50)

    # 执行转换
    success = pdf_to_images(pdf_path, prefix, output_dir, dpi=300)

    if not success:
        _pause()
        sys.exit(1)

    _pause()


if __name__ == "__main__":
    main()
