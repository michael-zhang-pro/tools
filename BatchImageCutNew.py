import os
from PIL import Image
import argparse

def rotate_image_if_needed(image):
    """
    自动旋转图片，确保文字方向正确
    """
    try:
        import pytesseract
        
        # 首先尝试使用EXIF数据检测图片方向
        try:
            exif = image._getexif()
            if exif is not None:
                orientation = exif.get(274)  # 274是Orientation标签的ID
                if orientation == 3:
                    image = image.rotate(180, expand=True)
                elif orientation == 6:
                    image = image.rotate(270, expand=True)
                elif orientation == 8:
                    image = image.rotate(90, expand=True)
        except AttributeError:
            # 某些图片格式可能没有_getexif方法
            pass

        # 然后使用pytesseract进行更精确的方向检测
        try:
            osd = pytesseract.image_to_osd(image)
            for line in osd.split('\n'):
                if 'Rotate' in line:
                    angle = int(line.split(':')[1].strip())
                    if angle != 0:
                        print(f"图片需要旋转 {angle} 度")
                        image = image.rotate(-angle, expand=True)
                    else:
                        print("图片不需要旋转")
                    break
        except (pytesseract.TesseractError, ValueError):
            print("无法使用OSD检测图片方向，跳过此步骤")
            
    except ImportError:
        print("未安装 pytesseract，仅使用EXIF数据进行图片方向检测")
    except Exception as e:
        print(f"检测图片方向时出错: {e}")

    return image

def split_images_in_directory(directory_path, cut_position=2426):
    """
    批量切割目录中的图片
    
    Args:
        directory_path (str): 图片目录路径
        cut_position (int): 切割位置，默认为2426像素
    """
    # 检查目录是否存在
    if not os.path.exists(directory_path):
        print(f"目录不存在: {directory_path}")
        return

    # 创建输出目录
    output_dir = os.path.join(directory_path,"output")
    if not os.path.exists(output_dir):
        os.makedirs(output_dir)
        print(f"创建输出目录: {output_dir}")

    # 遍历指定目录中的所有文件
    processed_count = 0
    for filename in os.listdir(directory_path):
        # 只处理图片文件（根据扩展名）
        if filename.lower().endswith(('.jpg', '.jpeg', '.png')):
            # 构造图片的完整路径
            image_path = os.path.join(directory_path, filename)
            
            try:
                # 打开图片
                img = Image.open(image_path)
            except Exception as e:
                print(f"无法打开图片 {image_path}: {e}")
                continue

            # 先旋转图片使文字方向正确
            img = rotate_image_if_needed(img)

            # 获取图片的宽度和高度
            width, height = img.size

            # 检查图片宽度是否足够进行切割
            if width <= cut_position:
                print(f"图片 {filename} 宽度不足，无法切割: 宽度 {width}px，切割位置 {cut_position}px")
                continue

            # 切割图片成两部分
            left_img = img.crop((0, 0, cut_position, height))  # 左侧部分
            right_img = img.crop((cut_position, 0, width, height))  # 右侧部分

            # 获取图片的文件名（不包括扩展名）
            base_filename = os.path.splitext(filename)[0]

            try:
                # 保存切割后的两部分图片到输出目录
                left_output_path = os.path.join(output_dir, f"{base_filename}_1.jpg")
                right_output_path = os.path.join(output_dir, f"{base_filename}_2.jpg")
                
                left_img.save(left_output_path, "JPEG", quality=95)
                right_img.save(right_output_path, "JPEG", quality=95)

                print(f"已保存 {os.path.basename(left_output_path)} 和 {os.path.basename(right_output_path)}")
                processed_count += 1
            except Exception as e:
                print(f"保存图片时出错 {filename}: {e}")
    
    print(f"处理完成，共处理 {processed_count} 张图片")

def main():
    parser = argparse.ArgumentParser(description="批量切割图片工具")
    parser.add_argument("directory", nargs="?", default=None, help="图片所在的目录路径")
    parser.add_argument("-c", "--cut-position", type=int, default=2426, help="切割位置（像素），默认为2426")
    
    args = parser.parse_args()
    
    # 如果命令行参数没有提供目录，则使用默认路径
    directory_path = args.directory
    if directory_path is None:
        directory_path = r'C:\Users\liang\Desktop\新建文件夹 (2)\左侧'
    
    print(f"开始处理目录: {directory_path}")
    print(f"切割位置: {args.cut_position} 像素")
    
    if os.path.exists(directory_path):
        split_images_in_directory(directory_path, args.cut_position)
    else:
        print(f"指定的目录不存在: {directory_path}")

if __name__ == "__main__":
    main()
