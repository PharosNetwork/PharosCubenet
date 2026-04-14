# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import datetime
import enum
import xml.etree.ElementTree as et


class ExecStatus(enum.Enum):
    exec_init = 1
    exec_fail = 10
    exec_success = 20


class CaseResult:
    case_file: str
    start_time: str
    end_time: str
    exec_status: int


class ResultSummary:
    start_time: str
    end_time: str
    case_total: int = 0
    success_num: int = 0
    fail_num: int = 0
    init_num: int = 0
    success_rate: str


class ResultReport:

    def __init__(self, case_list):
        self.current_case = ""
        self.report_path = "./TEST-report.xml"
        self.case_result = {}
        self.init_case_result(case_list)
        self.case_summary = ResultSummary()

    def init_case_result(self, case_list):
        for case in case_list:
            case_result = CaseResult()
            case_result.start_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
            case_result.end_time = ""
            case_result.exec_status = ExecStatus.exec_init.value
            self.case_result[case] = case_result

    def calc_case_result(self):
        print("=======================================")
        for case, result in self.case_result.items():
            if result.exec_status == ExecStatus.exec_success.value:
                self.case_summary.success_num += 1
            elif result.exec_status == ExecStatus.exec_fail.value:
                self.case_summary.fail_num += 1
            else:
                self.case_summary.init_num += 1
            self.case_summary.case_total += 1
            print(f"case_name: {case}, start_time: {result.start_time}, "
                  f"end_time: {result.end_time}, exec_status: {result.exec_status}")
        self.case_summary.success_rate = f"{round(self.case_summary.success_num / self.case_summary.case_total, 4) * 100}%"
        # print(
        #     f"case total: {self.case_summary.case_total}, success case num:{self.case_summary.success_num},fail case num: {self.case_summary.fail_num},"
        #     f"init case num: {self.case_summary.init_num},"
        #     f"success rate: {round(self.case_summary.success_num / self.case_summary.case_total, 4) * 100}%")
        # print("=======================================")

    def generate_xml_report(self):
        """Generate report XML"""
        table = et.Element("table")
        header = et.SubElement(table, "header")
        headers = ["Case Number", "Case File", "Execution Time", "Execution Result"]
        for h in headers:
            head_cell = et.SubElement(header, "cell")
            head_cell.text = h
        for k, v in self.case_result.items():
            row = et.SubElement(table, "row")
            for j in range(4):
                cell = et.SubElement(row, "cell")
                if j == 0:
                    cell.text = k
                elif j == 1:
                    cell.text = v.case_file
                elif j == 2:
                    time_format = "%Y-%m-%d %H:%M:%S"
                    time_diff = datetime.datetime.strptime(v.end_time, time_format) - datetime.datetime.strptime(
                        v.start_time, time_format)
                    seconds_diff = time_diff.total_seconds()
                    cell.text = f"{seconds_diff}"
                elif j == 3:
                    status = ""
                    if v.exec_status == ExecStatus.exec_init.value:
                        status = "Not Executed"
                    elif v.exec_status == ExecStatus.exec_success.value:
                        status = "Success"
                    elif v.exec_status == ExecStatus.exec_fail.value:
                        status = "Failed"
                    cell.text = f"{status}"

        tree = et.ElementTree(table)
        tree.write(self.report_path, encoding="utf-8", xml_declaration=True)

    def generate_xml(self):
        root = et.Element("testsuites")
        time_format = "%Y-%m-%d %H:%M:%S"
        time_diff = datetime.datetime.strptime(self.case_summary.end_time, time_format) - datetime.datetime.strptime(
            self.case_summary.start_time, time_format)
        seconds_diff = time_diff.total_seconds()
        testsuite = et.SubElement(root, "testsuite", {
            "tests": f"{self.case_summary.case_total}",
            "time": f"{seconds_diff}",
            "failures": f"{self.case_summary.fail_num}",
            "error": "0"
        })

        for k, v in self.case_result.items():
            fmt = "%Y-%m-%d %H:%M:%S"
            st = datetime.datetime.strptime(v.start_time, fmt)
            etime = datetime.datetime.strptime(v.end_time, fmt)
            duration = (etime - st).total_seconds()

            # testcase element
            testcase = et.SubElement(
                testsuite,
                "testcase",
                {
                    "name": k,
                    "time": f"{duration}",
                    "classname": v.case_file
                }
            )
            if v.exec_status != ExecStatus.exec_success.value:
                failure = et.SubElement(
                    testcase,
                    "failure",
                    message="case failure"
                )
                failure.text = "Execution failed"

        tree = et.ElementTree(root)
        tree.write(self.report_path, encoding="utf-8", xml_declaration=True)