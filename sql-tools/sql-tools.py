import csv


def parse_class_csv(class_csv_path):
    filenames = []
    
    with open(class_csv_path, 'r', encoding='utf-8') as f:
        reader = csv.reader(f)
        header = next(reader)  # 读取表头
        
        # 读取所有行的数据
        for row in reader:
            # 每行前两列是文件名
            for i in range(2):
                if i < len(row) and row[i].strip() and row[i].strip().endswith('.jpg'):
                    filenames.append(row[i].strip())

    print("从2班.csv中提取的文件名:")
    for fname in filenames:
        print(f"  {fname}")

    file_to_info = {}
    i = 0
    while i < len(filenames):
        fname = filenames[i]
        # 检查是否以JD02开头（这是学号）
        if fname.startswith('JD02'):
            # 但实际上fname是文件名，不是学号
            # 我们需要从第三列获取学号
            i += 1
            continue
        i += 1
    
    # 重新读取CSV文件，这次正确处理
    with open(class_csv_path, 'r', encoding='utf-8') as f:
        reader = csv.reader(f)
        header = next(reader)  # 读取表头
        
        # 读取所有行的数据
        for row in reader:
            # 第1列和第2列是文件名，第3列是学号
            file1 = row[0].strip() if len(row) > 0 and row[0].strip().endswith('.jpg') else None
            file2 = row[1].strip() if len(row) > 1 and row[1].strip().endswith('.jpg') else None
            school_number = row[2].strip() if len(row) > 2 else None
            
            if school_number and school_number.startswith('JD02'):
                if file1:
                    file_to_info[file1] = (school_number, 1)
                if file2:
                    file_to_info[file2] = (school_number, 2)

    # 打印解析结果用于调试
    print("\n解析到的文件信息:")
    for filename, (school_number, page_number) in file_to_info.items():
        print(f"  {filename}: {school_number}, 第{page_number}页")
    
    return file_to_info


def generate_update_sql(record_csv_path, file_to_info):
    print(f"\n正在处理记录文件: {record_csv_path}")
    print(f"映射字典中有 {len(file_to_info)} 个文件")
    
    with open(record_csv_path, 'r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        processed_count = 0
        matched_count = 0
        
        for row in reader:
            original_name = row['original_file_name'].strip()
            processed_count += 1
            
            if not original_name or not original_name.endswith('.jpg'):
                continue
                
            # print(f"处理文件: {original_name}")
            
            if original_name in file_to_info:
                school_num, page_num = file_to_info[original_name]
                # 转义单引号
                safe_name = original_name.replace("'", "''")
                sql = f"UPDATE s_work_submit_record SET school_number = '{school_num}', page_number = {page_num} WHERE work_id = '2001556005769785345' and original_file_name = '{safe_name}';"
                print(sql)
                matched_count += 1
            else:
                print(f"-- 警告: {original_name} 在映射中未找到")
        
        print(f"\n总共处理了 {processed_count} 行记录，匹配到 {matched_count} 条记录")


def main():
    class_csv = '2班.csv'
    record_csv = 'ic_sc_s_work_submit_record.csv'

    print(f"正在解析班级CSV文件: {class_csv}")
    file_to_info = parse_class_csv(class_csv)
    generate_update_sql(record_csv, file_to_info)


if __name__ == '__main__':
    main()