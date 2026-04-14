# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import re
import os

def process_file(file_path):
    # Read file content
    with open(file_path, 'r', encoding='utf-8') as file:
        content = file.read()

    # Regex to match entire BOOST_AUTO_TEST_CASE code block
    pattern = r'(BOOST_AUTO_TEST_CASE\(\w+\)\s*\{)(\s*std::cout\s*<<\s*"run case begin \w+"\s*<<\s*std::endl;\s*)(.*?)(\s*std::cout\s*<<\s*"run case end \w+"\s*<<\s*std::endl;\s*)(\})'

    def replacement(match):
        # Extract test case name
        test_name = re.search(r'run case (begin|end) (\w+)', match.group(2)).group(2)
        
        # Get indent of first std::cout line (for CUBE_LOG_DEBUG)
        begin_cout_line = match.group(2).rstrip()
        cout_indent = re.match(r'^\s*', begin_cout_line).group(0)
        print(cout_indent)
        
        # Get indent of BOOST_AUTO_TEST_CASE line (for closing })
        boost_line = match.group(1).rstrip()
        boost_indent = re.match(r'^\s*', boost_line).group(0)
        
        # Prepare replacement content, ensure CUBE_LOG_DEBUG has same indent as std::cout
        return (
            f"{match.group(1)}\n"  # BOOST_AUTO_TEST_CASE and {
            f'{cout_indent}CUBE_LOG_DEBUG("run case begin {test_name}");\n'
            f'{match.group(2)}'  # Original begin std::cout
            f'{match.group(3)}'  # Middle code
            f'{match.group(4)}'  # Original end std::cout
            f'{cout_indent}CUBE_LOG_DEBUG("run case end {test_name}");\n'
            f'{boost_indent}}}'  # Closing }
        )

    # Perform replacement
    modified_content = re.sub(pattern, replacement, content, flags=re.DOTALL)

    # Write back to file
    with open(file_path, 'w', encoding='utf-8') as file:
        file.write(modified_content)
    print(f"Processed file: {file_path}")

def process_directory(directory):
    # Traverse all .cpp files in directory
    for root, _, files in os.walk(directory):
        for file in files:
            if file.endswith('.cpp'):
                process_file(os.path.join(root, file))

# Specify directory containing C++ test files
directory = '.'
process_directory(directory)
