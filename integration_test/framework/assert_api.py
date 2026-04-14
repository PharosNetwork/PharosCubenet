# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

class AssertApi:

    @staticmethod
    def assert_equal(src, target):
        return src == target

    @staticmethod
    def assert_not_equal(src, target):
        return src != target

    @staticmethod
    def assert_true(target):
        return True if target else False

    @staticmethod
    def assert_false(target):
        return True if not target else False

    @staticmethod
    def assert_is(src, target):
        return src is target

    @staticmethod
    def assert_is_not(src, target):
        return not (src is target)

    @staticmethod
    def assert_is_none(target):
        return target is None

    @staticmethod
    def assert_is_not_none(target):
        return not (target is None)

    @staticmethod
    def assert_in(src, target):
        return src in target

    @staticmethod
    def assert_not_in(src, target):
        return src not in target

    @staticmethod
    def assert_greater(src, target):
        return src > target

    @staticmethod
    def assert_greater_equal(src, target):
        return src >= target

    @staticmethod
    def assert_less(src, target):
        return src < target

    @staticmethod
    def assert_less_equal(src, target):
        return src <= target
