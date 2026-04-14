// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

/*
   multi process version
*/

#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <thread>
#include <string>
#include <fstream>


#include "include/cubenet/utils/utils.h"

namespace po = boost::program_options;
namespace bp = boost::property_tree;
namespace bfs = boost::filesystem;

using namespace cubenet;


int main(int argc, char* argv[]) {
    std::string cert_file = "../certs/ca.crt";
    auto pubkey = GetPubkeyFromCertFile(cert_file);

    std::string cert_str = readFileIntoString(cert_file);
    std::cout << "cert_str:\n" << cert_str << std::endl;

    pubkey = GetPubkeyFromCertStr(cert_str);

    return 0;
}
