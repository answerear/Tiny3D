import argparse
import logging
import xml.etree.ElementTree as ET
import zipfile


def _read_excel_stdlib(input_file):
    ns = {'m': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'}
    with zipfile.ZipFile(input_file, 'r') as zf:
        shared = []
        if 'xl/sharedStrings.xml' in zf.namelist():
            root = ET.fromstring(zf.read('xl/sharedStrings.xml'))
            for si in root.findall('m:si', ns):
                shared.append(''.join(t.text or '' for t in si.findall('.//m:t', ns)))

        sheet = ET.fromstring(zf.read('xl/worksheets/sheet1.xml'))
        rows = []
        for row in sheet.findall('.//m:sheetData/m:row', ns):
            vals = {}
            for cell in row.findall('m:c', ns):
                ref = cell.attrib.get('r', '')
                col = ''.join(ch for ch in ref if ch.isalpha())
                cell_type = cell.attrib.get('t', '')
                v_el = cell.find('m:v', ns)
                is_el = cell.find('m:is', ns)
                if cell_type == 's' and v_el is not None and v_el.text is not None:
                    val = shared[int(v_el.text)]
                elif cell_type == 'inlineStr' and is_el is not None:
                    val = ''.join(x.text or '' for x in is_el.findall('.//m:t', ns))
                elif v_el is not None and v_el.text is not None:
                    val = v_el.text
                else:
                    val = ''
                vals[col] = val
            if vals.get('A'):
                rows.append((vals.get('A', ''), vals.get('B', '')))

    # 跳过首行表头，与 pandas.read_excel 默认行为一致
    return rows[1:] if len(rows) > 1 else []


def _read_excel_rows(input_file):
    try:
        import pandas as pd
        df = pd.read_excel(input_file)
        return [(row.iloc[0], row.iloc[1]) for _, row in df.iterrows()]
    except ImportError:
        logging.info('pandas/openpyxl not available; falling back to stdlib xlsx parser.')
        return _read_excel_stdlib(input_file)


def main(input_file, output_h, output_txt):
    logging.info('Reading input Excel file: {}'.format(input_file))
    rows = _read_excel_rows(input_file)
    logging.info('Input Excel file has {} rows.'.format(len(rows)))

    logging.info('Writing output C++ header file: {}'.format(output_h))
    logging.info('Writing output text file: {}'.format(output_txt))
    with open(output_h, 'w') as h_file, open(output_txt, 'w', encoding='utf-8') as txt_file:
        h_file.write("// Generated code exported from excel_to_hpp.\n")
        h_file.write("// DO NOT modify this manually! Edit the corresponding language excel file instead!\n\n")
        h_file.write("#pragma once\n\n")
        for index, (macro_name, text) in enumerate(rows):
            macro_value = index
            h_file.write('#define {} {}\n'.format(macro_name, macro_value))
            txt_file.write('{}\n'.format(text))

    logging.info('Conversion completed successfully.')

if __name__ == '__main__':
    logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(levelname)s - %(message)s')

    parser = argparse.ArgumentParser(description='Convert Excel file to C++ header and text file.')
    parser.add_argument('input_file', type=str, help='Input Excel file.')
    parser.add_argument('output_h', type=str, help='Output C++ header file.')
    parser.add_argument('output_txt', type=str, help='Output text file.')

    args = parser.parse_args()

    main(args.input_file, args.output_h, args.output_txt)