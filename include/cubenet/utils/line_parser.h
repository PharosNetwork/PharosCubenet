// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBE_NET_UTILS_LINE_PARSER_H_
#define CUBE_NET_UTILS_LINE_PARSER_H_

#include <stdint.h>
#include <string.h>

#include <iostream>

namespace cubenet {

static const uint32_t KMAXSPLITNUM = 1024;
static const uint32_t KMAXLINELEN = 1024 * 1024;

class LineParser {
public:
    explicit LineParser(const char* in, char del = '\t', uint32_t len = 0);
    ~LineParser();

    inline char* operator[](uint32_t i) const {
        if (cnt_ <= i) {
            return NULL;
        }

        return pt_[i];
    }

    inline uint32_t Count() const { return cnt_; }

    inline int32_t SubLen(uint32_t i) {
        if (cnt_ <= i) {
            return -1;
        }

        return str_len_[i];
    }

private:
    const LineParser& operator=(const LineParser& src);
    LineParser(const LineParser&);

    void Split(const char* in, uint32_t len);

    uint32_t cnt_;
    char div_;
    char* pt_[KMAXSPLITNUM];
    uint32_t str_len_[KMAXSPLITNUM];
    char* buf_;
};

}  // namespace cubenet

#endif // CUBE_NET_UTILS_LINE_PARSER_H_
