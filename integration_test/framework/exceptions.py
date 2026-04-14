# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

from framework.const_val import *


class AssertException(Exception):
    def __init__(self, message, logger):
        super().__init__(message)
        self.exception_code = ASSERT_EXCEPTION
        self.logger = logger

    def __str__(self):
        format_str = f"exception_code: {self.exception_code}, message: {self.args[0]}"
        self.logger.error(format_str)
        return format_str
