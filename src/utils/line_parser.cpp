// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/line_parser.h"

namespace cubenet {

LineParser::LineParser(const char* in, char del, uint32_t len) : div_(del), buf_(NULL) {
    buf_ = new char[KMAXLINELEN];
    Split(in, len);
}

LineParser::~LineParser() {
    if (buf_ != NULL) {
        delete[] buf_;
    }
}

void LineParser::Split(const char* in, uint32_t len) {
    cnt_ = 0;
    if (NULL == in) {
        return;
    }

    uint32_t in_len = len;
    if (in_len <= 0) {
        in_len = strlen(in);
    }

    if (0 == in_len) {
        return;
    }

    const char* ptr = in;
    char* p_buf = buf_;
    uint32_t tmp_div_cnt = 0;
    pt_[tmp_div_cnt] = p_buf;
    uint32_t str_len = 0;
    for (uint32_t i = 0; i < in_len; ++i) {
        *p_buf = *ptr;
        ++str_len;
        if (div_ == *ptr) {
            if (KMAXSPLITNUM > tmp_div_cnt) {
                str_len_[tmp_div_cnt] = str_len - 1;
                str_len = 0;
                ++tmp_div_cnt;
                if (tmp_div_cnt >= KMAXSPLITNUM) {
                    break;
                }

                pt_[tmp_div_cnt] = p_buf + 1;
                *p_buf = '\0';
            } else {
                break;
            }
        }
        ++p_buf;
        ++ptr;
    }
    *p_buf = '\0';
    str_len_[tmp_div_cnt] = str_len;
    cnt_ = tmp_div_cnt + 1;
}

}  // namespace cubenet
