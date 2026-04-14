# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

import logging
import os
from logging.handlers import RotatingFileHandler
from framework.const_val import *


class Logger:
    _instance = None

    def __new__(cls, *args, **kwargs):
        if cls._instance is None:
            cls._instance = super().__new__(cls, *args, **kwargs)
        return cls._instance

    def __init__(self, log_file=LOG_FILE, level=logging.DEBUG, backup_count=LOG_BACKUP_COUNT,
                 max_bytes=LOG_MAX_BYTES):
        self.create_dir("./logs")
        self.level = level
        self.log_file = log_file
        self.backup_count = backup_count
        self.max_bytes = max_bytes

    def get_logger(self, name):
        formatter = logging.Formatter(
            '[%(asctime)s] [p:%(process)d/t:%(thread)d] [%(filename)s:%(levelname)s] [%(module)s::%(funcName)s::%(lineno)d] %(message)s')
        handler = RotatingFileHandler(self.log_file, maxBytes=self.max_bytes, backupCount=self.backup_count)
        handler.setFormatter(formatter)

        logger = logging.getLogger(name)
        logger.setLevel(self.level)
        logger.addHandler(handler)

        return logger

    @staticmethod
    def create_dir(path):
        if not os.path.exists(path):
            os.mkdir(path)
