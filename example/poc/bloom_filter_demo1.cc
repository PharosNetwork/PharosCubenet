// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/*
 *********************************************************************
 *                                                                   *
 *                           Open Bloom Filter                       *
 *                                                                   *
 * Description: Basic Bloom Filter Usage                             *
 * Author: Arash Partow - 2000                                       *
 * URL: http://www.partow.net                                        *
 * URL: http://www.partow.net/programming/hashfunctions/index.html   *
 *                                                                   *
 * Copyright notice:                                                 *
 * Free use of the Open Bloom Filter Library is permitted under the  *
 * guidelines and in accordance with the MIT License.                *
 * http://www.opensource.org/licenses/MIT                            *
 *                                                                   *
 *********************************************************************
 */

/*
   Description: This example demonstrates basic usage of the Bloom filter.
                Initially some values are inserted then they are subsequently
                queried, noting any false positives or errors.
*/

#include <iostream>
#include <string>

#include "include/cubenet/bloom_filter/bloom_filter.h"

int main() {
    cubenet::BloomParameters parameters;

    // How many elements roughly do we expect to insert?
    parameters.projected_element_count_ = 100;

    // Maximum tolerable false positive probability? (0,1)
    // parameters.false_positive_probability_ = 0.0001; // 1 in 10000
    parameters.false_positive_probability_ = 0.01;  // 1 in 10000

    // Simple randomizer (optional)
    parameters.random_seed_ = 0xA5A6A5A5;

    if (!parameters) {
        std::cout << "Error - Invalid set of bloom filter parameters!" << std::endl;
        return 1;
    }

    parameters.compute_optimal_parameters();

    // Instantiate Bloom Filter
    cubenet::BloomFilter filter1(parameters);

    std::string str_list[] = {"AbC", "iJk", "XYZ"};

    // Insert into Bloom Filter
    {
        // Insert some strings
        for (std::size_t i = 0; i < (sizeof(str_list) / sizeof(std::string)); ++i) {
            filter1.insert(str_list[i]);
        }

        // Insert some numbers
        for (std::size_t i = 0; i < 100; ++i) {
            filter1.insert(i);
        }
    }

    // Serialize bloom fileter to string
    std::string bf_data;
    if (!filter1.SerializeToString(&bf_data)) {
        std::cout << "bloom filter SerializeToString failed" << std::endl;
        return -1;
    }
    // for 1000 elements, 1% error-rate, 1375 Bytes
    // for 100 elements, 1% error-rate, 255 Bytes 
    std::cout << "bloom filter SerializeToString size:" << bf_data.size() << std::endl;

    cubenet::BloomFilter filter;
    if (!filter.ParseFromString(bf_data)) {
        std::cout << "bloom filter ParseFromString failed" << std::endl;
        return -1;
    }

    // Query Bloom Filter
    {
        // Query the existence of strings
        for (std::size_t i = 0; i < (sizeof(str_list) / sizeof(std::string)); ++i) {
            if (filter.contains(str_list[i])) {
                std::cout << "BF contains: " << str_list[i] << std::endl;
            }
        }

        // Query the existence of numbers
        for (std::size_t i = 0; i < 100; ++i) {
            if (filter.contains(i)) {
                std::cout << "BF contains: " << i << std::endl;
            }
        }

        std::string invalid_str_list[] = {"AbCX", "iJkX", "XYZX"};

        // Query the existence of invalid strings
        for (std::size_t i = 0; i < (sizeof(invalid_str_list) / sizeof(std::string)); ++i) {
            if (filter.contains(invalid_str_list[i])) {
                std::cout << "BF falsely contains: " << invalid_str_list[i] << std::endl;
            }
        }

        // Query the existence of invalid numbers
        for (int i = -1; i > -100; --i) {
            if (filter.contains(i)) {
                std::cout << "BF falsely contains: " << i << std::endl;
            }
        }
    }

    return 0;
}