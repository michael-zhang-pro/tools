import csv

# 假设 CSV 文件名为 'class2_page.csv'
CSV_FILE = 'class2_page.csv'


def generate_update_statements(csv_file):
    # 读取 CSV 文件
    with open(csv_file, newline='', encoding='utf-8') as f:
        reader = csv.reader(f)
        # 读取所有行数据
        rows = list(reader)
    
    # 输出批量更新语句
    for row in rows:
        if len(row) >= 2:  # 确保每行至少有两列数据
            image_name = row[0].strip()  # 第一列是图片名
            page_number = row[1].strip()  # 第二列是页码
            # 输出更新语句
            print(f"UPDATE s_work_submit_record SET page_number = {page_number} WHERE work_id = '2003709089482764289' and original_file_name = '{image_name}';")


if __name__ == '__main__':
    generate_update_statements(CSV_FILE)