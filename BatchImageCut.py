import os
from PIL import Image


def rotate_image_if_needed(image):
    # 尝试使用 pytesseract 进行文本方向检测
    try:
        import pytesseract
        # 获取图片中的文本方向（角度）
        angle = pytesseract.image_to_osd(image).split('\n')[0].split(":")[1].strip()
        angle = int(angle)

        # 如果角度不是 0，则需要旋转图片
        if angle != 0:
            print(f"图片需要旋转 {angle} 度")
            image = image.rotate(-angle, expand=True)  # 旋转图片
        else:
            print("图片不需要旋转")

    except ImportError:
        print("未安装 pytesseract，跳过图片方向检测")
    except Exception as e:
        print(f"检测图片方向时出错: {e}")

    return image


def split_images_in_directory(directory_path):
    # 检查目录是否存在
    if not os.path.exists(directory_path):
        print(f"目录不存在: {directory_path}")
        return

    # 遍历指定目录中的所有文件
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
            cut_x = 2390
            if width <= cut_x:
                print(f"图片 {filename} 宽度不足，无法切割: 宽度 {width}px")
                continue

            # 切割图片成两部分
            left_img = img.crop((0, 0, cut_x, height))  # 左侧部分
            right_img = img.crop((cut_x, 0, width, height))  # 右侧部分

            # 获取图片的文件名（不包括扩展名）
            base_filename = os.path.splitext(filename)[0]

            try:
                # 保存切割后的两部分图片
                left_img.save(os.path.join(directory_path, f"{base_filename}_1.jpg"))
                right_img.save(os.path.join(directory_path, f"{base_filename}_2.jpg"))

                print(f"已保存 {base_filename}_1.jpg 和 {base_filename}_2.jpg")
            except Exception as e:
                print(f"保存图片时出错 {filename}: {e}")


# 示例使用：传入文件夹路径进行批量切割
directory_path = r'C:\Users\liang\Desktop\JD\2班\无缺陷 - 副本'  # 你的图片所在文件夹路径

if __name__ == "__main__":
    if os.path.exists(directory_path):
        split_images_in_directory(directory_path)
    else:
        print(f"指定的目录不存在: {directory_path}")
