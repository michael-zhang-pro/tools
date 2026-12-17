import os
from pathlib import Path

def batch_rename_files(folder_path, start_student_num=1, page_numbers=[38, 39]):
    folder = Path(folder_path)
    if not folder.exists():
        print(f"文件夹不存在: {folder_path}")
        return
    
    # 创建输出文件夹
    output_folder = folder / "renamed"
    output_folder.mkdir(exist_ok=True)
    
    # 获取所有jpg文件并排序
    files = sorted([f for f in folder.glob("*.jpg")], key=lambda x: x.name)
    
    if len(files) % 2 != 0:
        print(f"警告: 文件数量({len(files)})不是偶数，可能无法正确分组")
    
    student_num = start_student_num
    for i in range(0, len(files), 2):
        for j, page in enumerate(page_numbers):
            if i + j < len(files):
                old_file = files[i + j]
                new_name = f"{student_num:03d}-{page}.jpg"
                new_file = output_folder / new_name
                import shutil
                shutil.copy2(old_file, new_file)
                print(f"{old_file.name} -> {new_name}")
        student_num += 1
    
    print(f"\n完成! 共处理 {len(files)} 个文件, {student_num - start_student_num} 个学生")
    print(f"输出文件夹: {output_folder}")

if __name__ == "__main__":
    folder_path = r"C:\Users\liang\Desktop\xxx\english"
    batch_rename_files(folder_path)