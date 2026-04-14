// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include <iostream>
#include <fstream>
#include <string>

#include <boost/test/unit_test.hpp>

#include "include/cubenet/utils/compressor.h"
#include "include/cubenet/utils/utils.h"
#include "test/log/cubenet_log.h"
#include "test/log/logging.h"

using namespace std;
using namespace cubenet;
BOOST_AUTO_TEST_SUITE(CompressorTests)

BOOST_AUTO_TEST_CASE(SnappyCompressTest) {
    CUBE_LOG_DEBUG("run case begin SnappyCompressTest");
    Compressor compressor;
    auto snappy_callback = [&compressor] (uint32_t length, uint32_t max_message_size, bool check_result) -> void {
        std::string data_str;
        if (length == 0)
        {
            data_str =
                "The coastal town of Elderglow nestles between jagged cliffs and the endless expanse of the sapphire "
                "ocean, where waves crash rhythmically against weathered rocks, sending sprays of saltwater into the "
                "air. Dawn breaks with a soft pink hue, painting the sky as fishermen haul their nets onto creaking "
                "wooden boats, their faces etched with the resilience of lives spent battling the sea. Gulls soar "
                "overhead, their cries mingling with the clatter of market stalls opening along the cobblestone "
                "promenade, where vendors arrange baskets of fresh oysters, crabs, and silvery fish caught just hours "
                "before. The scent of brine blends with the aroma of baking bread from a stone-walled bakery, its "
                "chimney puffing wisps of smoke into the crisp morning air. Beyond the harbor, a winding path climbs "
                "the cliffs, lined with wild heather and gorse that sway in the salty breeze. At the summit, an "
                "ancient lighthouse stands, its faded red and white stripes a beacon for ships navigating the "
                "treacherous reefs. Inside, the keeper, a stooped figure with eyes like the sea itself, polishes the "
                "great lens, whispering tales of storms and shipwrecks to no one but the wind. Below, children chase "
                "each other through narrow alleys, their laughter echoing off pastel-colored cottages adorned with "
                "flower boxes bursting with geraniums. The town square buzzes with activity as merchants barter over "
                "barrels of wine and crates of citrus from distant lands, their voices a lively symphony of accents. A "
                "fiddler plays a jaunty tune near the fountain, where water sparkles in the sunlight, drawing a small "
                "crowd of dancers who twirl in celebration of nothing more than the joy of a new day. Beyond the "
                "square, an old stone bridge arches over a tidal river, its surface worn smooth by centuries of "
                "footsteps. On its banks, an artist sets up her easel, capturing the play of light on the water, her "
                "brushstrokes bold yet delicate. Further inland, rolling fields of lavender stretch toward the "
                "horizon, their purple waves releasing a sweet fragrance that calms the soul. Beekeepers tend to hives "
                "tucked among the blooms, their hands steady as they harvest honey that tastes of the wild coast. In "
                "the distance, a forest of towering pines looms, its shadows hiding trails where locals gather "
                "mushrooms and tell stories of the spirits said to dwell among the trees. As noon approaches, the town "
                "pulses with life: a blacksmith hammers glowing iron, a seamstress stitches sails for the next voyage, "
                "and a poet recites verses to a crowd gathered beneath an ancient oak. The oak, gnarled and sprawling, "
                "is the heart of Elderglow, its roots entwined with the town’s history, from the days of pirates to "
                "the quiet prosperity of today. Elders sit in its shade, sharing tales of ancestors who built the "
                "first ships that sailed to uncharted waters. By afternoon, the tide recedes, revealing tidepools "
                "teeming with starfish and anemones, where children kneel to marvel at the tiny worlds within. The sun "
                "climbs higher, warming the cliffs until they glow like amber, and the sea shimmers with a thousand "
                "points of light. Fishermen return with their catch, their boats bobbing in the harbor as families "
                "gather to mend nets and share meals of grilled fish and crusty bread. As evening falls, the town "
                "gathers for a festival, lanterns glowing like fireflies along the promenade. Musicians play haunting "
                "melodies on fiddles and flutes, while dancers spin under the stars. The lighthouse beam sweeps across "
                "the sea, guiding a lone ship home, its sails catching the last light of day. In the quiet moments, "
                "the townsfolk pause to listen to the waves, each crash a reminder of the ocean’s eternal presence. "
                "Elderglow thrives in this balance of toil and celebration, its people bound to the sea, the cliffs, "
                "and the stories that weave them together. The night deepens, and the stars burn bright, mirroring the "
                "resilience and hope of a town that has weathered storms and emerged stronger, its heart beating in "
                "rhythm with the tides, its spirit as boundless as the horizon that stretches beyond the edge of the "
                "world.";
        }
        else
        {
            data_str = RandomString(length);
        }

        std::shared_ptr<bytes> compressed_value(new bytes());
        BOOST_CHECK_EQUAL(compressor.SnappyCompress(data_str.data(), data_str.size(), compressed_value.get()),
                          true);  // snappy
        std::cout << "original size:" << data_str.size() << " after snappy compress size:" << compressed_value->size() << std::endl;
        // BOOST_CHECK(data_str.size() > compressed_value->size());

        std::shared_ptr<bytes> uncompressed_value(new bytes());
        bool actual_result = compressor.SnappyUnCompress(reinterpret_cast<const char*>(compressed_value->data()),
                                                         compressed_value->size(),
                                                         uncompressed_value.get(),
                                                         max_message_size);
        BOOST_CHECK_EQUAL(actual_result, check_result);
        if (check_result) {
            BOOST_CHECK_EQUAL(uncompressed_value->size(), data_str.size());
            std::string ret = asString(*uncompressed_value);
            BOOST_CHECK_EQUAL(ret, data_str);
        }
    };

    snappy_callback(0, 10, false);
    snappy_callback(0, 100 * 1024 * 1024, true);
    snappy_callback(1024, 10, false);
    snappy_callback(1024, 100 * 1024 * 1024, true);
    snappy_callback(10 * 1024, 10, false);
    snappy_callback(100 * 1024, 100 * 1024 * 1024, true);
    snappy_callback(1024 * 1024, 10, false);
    snappy_callback(1024 * 1024, 100 * 1024 * 1024, true);
    snappy_callback(10 * 1024 * 1024, 10, false);
    snappy_callback(10 * 1024 * 1024, 100 * 1024 * 1024, true);
    CUBE_LOG_DEBUG("run case end SnappyCompressTest");
}

BOOST_AUTO_TEST_CASE(SnappyCompressWithMetaInfoTest) {
    CUBE_LOG_DEBUG("run case begin SnappyCompressWithMetaInfoTest");
    Compressor compressor;
    auto snappy_callback = [&compressor] (uint32_t length, uint32_t max_message_size, bool check_result) -> void {
        std::string data_str;
        if (length == 0)
        {
            data_str =
                "The coastal town of Elderglow nestles between jagged cliffs and the endless expanse of the sapphire "
                "ocean, where waves crash rhythmically against weathered rocks, sending sprays of saltwater into the "
                "air. Dawn breaks with a soft pink hue, painting the sky as fishermen haul their nets onto creaking "
                "wooden boats, their faces etched with the resilience of lives spent battling the sea. Gulls soar "
                "overhead, their cries mingling with the clatter of market stalls opening along the cobblestone "
                "promenade, where vendors arrange baskets of fresh oysters, crabs, and silvery fish caught just hours "
                "before. The scent of brine blends with the aroma of baking bread from a stone-walled bakery, its "
                "chimney puffing wisps of smoke into the crisp morning air. Beyond the harbor, a winding path climbs "
                "the cliffs, lined with wild heather and gorse that sway in the salty breeze. At the summit, an "
                "ancient lighthouse stands, its faded red and white stripes a beacon for ships navigating the "
                "treacherous reefs. Inside, the keeper, a stooped figure with eyes like the sea itself, polishes the "
                "great lens, whispering tales of storms and shipwrecks to no one but the wind. Below, children chase "
                "each other through narrow alleys, their laughter echoing off pastel-colored cottages adorned with "
                "flower boxes bursting with geraniums. The town square buzzes with activity as merchants barter over "
                "barrels of wine and crates of citrus from distant lands, their voices a lively symphony of accents. A "
                "fiddler plays a jaunty tune near the fountain, where water sparkles in the sunlight, drawing a small "
                "crowd of dancers who twirl in celebration of nothing more than the joy of a new day. Beyond the "
                "square, an old stone bridge arches over a tidal river, its surface worn smooth by centuries of "
                "footsteps. On its banks, an artist sets up her easel, capturing the play of light on the water, her "
                "brushstrokes bold yet delicate. Further inland, rolling fields of lavender stretch toward the "
                "horizon, their purple waves releasing a sweet fragrance that calms the soul. Beekeepers tend to hives "
                "tucked among the blooms, their hands steady as they harvest honey that tastes of the wild coast. In "
                "the distance, a forest of towering pines looms, its shadows hiding trails where locals gather "
                "mushrooms and tell stories of the spirits said to dwell among the trees. As noon approaches, the town "
                "pulses with life: a blacksmith hammers glowing iron, a seamstress stitches sails for the next voyage, "
                "and a poet recites verses to a crowd gathered beneath an ancient oak. The oak, gnarled and sprawling, "
                "is the heart of Elderglow, its roots entwined with the town’s history, from the days of pirates to "
                "the quiet prosperity of today. Elders sit in its shade, sharing tales of ancestors who built the "
                "first ships that sailed to uncharted waters. By afternoon, the tide recedes, revealing tidepools "
                "teeming with starfish and anemones, where children kneel to marvel at the tiny worlds within. The sun "
                "climbs higher, warming the cliffs until they glow like amber, and the sea shimmers with a thousand "
                "points of light. Fishermen return with their catch, their boats bobbing in the harbor as families "
                "gather to mend nets and share meals of grilled fish and crusty bread. As evening falls, the town "
                "gathers for a festival, lanterns glowing like fireflies along the promenade. Musicians play haunting "
                "melodies on fiddles and flutes, while dancers spin under the stars. The lighthouse beam sweeps across "
                "the sea, guiding a lone ship home, its sails catching the last light of day. In the quiet moments, "
                "the townsfolk pause to listen to the waves, each crash a reminder of the ocean’s eternal presence. "
                "Elderglow thrives in this balance of toil and celebration, its people bound to the sea, the cliffs, "
                "and the stories that weave them together. The night deepens, and the stars burn bright, mirroring the "
                "resilience and hope of a town that has weathered storms and emerged stronger, its heart beating in "
                "rhythm with the tides, its spirit as boundless as the horizon that stretches beyond the edge of the "
                "world.";
        }
        else
        {
            data_str = RandomString(length);
        }

        std::shared_ptr<bytes> compressed_value_with_meta(new bytes());
        BOOST_CHECK_EQUAL(
            compressor.SnappyCompressWithMetaInfo(data_str.data(), data_str.size(), compressed_value_with_meta.get()),
            true);  // snappy with meta
    
        std::cout << "original size:" << data_str.size() << " after snappy compress with metainfo size:" << compressed_value_with_meta->size() << std::endl;

        // check meta
        CompressType compress_type = CompressType::UNKNOWN_TYPE;
        uint32_t compressed_data_len = 0;
        BOOST_CHECK(compressor.CheckMetaInfo(reinterpret_cast<const char*>(compressed_value_with_meta->data()),
                                             compressed_value_with_meta->size(),
                                             compress_type,
                                             compressed_data_len));
        BOOST_CHECK_EQUAL(compress_type, CompressType::SNAPPY);
    
        // uncompress
        std::shared_ptr<bytes> uncompressed_value(new bytes());
        bytes data_with_meta = *compressed_value_with_meta;

        bool actual_result = compressor.SnappyUnCompress(reinterpret_cast<const char*>(data_with_meta.data() + 3),
                                                         data_with_meta.size() - 5,
                                                         uncompressed_value.get(),
                                                         max_message_size);
        BOOST_CHECK_EQUAL(actual_result, check_result);
        if (check_result) {
            auto ret = asString(*uncompressed_value);
            BOOST_CHECK_EQUAL(data_str, ret);
        }

    };

    snappy_callback(0, 10, false);
    snappy_callback(0, 100 * 1024 * 1024, true);
    snappy_callback(1024, 10, false);
    snappy_callback(1024, 100 * 1024 * 1024, true);
    snappy_callback(10 * 1024, 10, false);
    snappy_callback(100 * 1024, 100 * 1024 * 1024, true);
    snappy_callback(1024 * 1024, 10, false);
    snappy_callback(1024 * 1024, 100 * 1024 * 1024, true);
    snappy_callback(10 * 1024 * 1024, 10, false);
    snappy_callback(10 * 1024 * 1024, 100 * 1024 * 1024, true);

    CUBE_LOG_DEBUG("run case end SnappyCompressWithMetaInfoTest");
}

BOOST_AUTO_TEST_CASE(SnappyCompressRealBlocksTest) {
    CUBE_LOG_DEBUG("run case begin SnappyCompressRealBlocksTest");
    Compressor compressor;

    double total_compression_ratio = 0.0;
    // /root/cubenet/h_testnet_block.data is not found, snappy_callback don't call, if use SnappyCompressRealBlocksTest should set max_message_size
    uint32_t max_message_size = 700 * 1024 * 1024;
    uint32_t count = 0;
    auto snappy_callback = [&compressor, &total_compression_ratio, &count](const std::string& data_str, uint32_t max_message_size) -> void {
        std::shared_ptr<bytes> compressed_value(new bytes());
        BOOST_CHECK_EQUAL(compressor.SnappyCompress(data_str.data(), data_str.size(), compressed_value.get()),
                          true);  // snappy
        auto compression_ratio = double(data_str.size()) / compressed_value->size();
        total_compression_ratio += compression_ratio;
        std::cout << "original size:" << data_str.size() << " after snappy compress size:" << compressed_value->size() << " compression_ratio:" << compression_ratio << std::endl;
        //BOOST_CHECK(data_str.size() > compressed_value->size());

        std::shared_ptr<bytes> uncompressed_value(new bytes());
        BOOST_CHECK_EQUAL(compressor.SnappyUnCompress(reinterpret_cast<const char*>(compressed_value->data()),
                                                      compressed_value->size(),
                                                      uncompressed_value.get(),
                                                      max_message_size),
                          true);

        std::string ret = asString(*uncompressed_value);
        BOOST_CHECK_EQUAL(data_str, ret);
        ++count;
    };


    // Open the file
    std::string file_name("/root/cubenet/h_testnet_block.data");
    std::ifstream file(file_name);

    // Check if the file was opened successfully
    if (!file.is_open()) {
        std::cerr << "Error: Could not open the file!" << std::endl;
        return ;
    }

    std::string content;
    // Read the file line by line using a for loop
    std::string line;
    for (int line_number = 1; std::getline(file, line); ++line_number) {
        // Process each line here
        std::cout << "Line " << line_number << std::endl;
        content += line;
        // Add your processing logic here, e.g., parsing, modifying, or analyzing the line
        snappy_callback(line, max_message_size);
    }

    snappy_callback(content, max_message_size);

    // Check for errors during reading
    if (file.bad()) {
        std::cerr << "Error: An I/O error occurred while reading the file!" << std::endl;
    }

    // Close the file (optional, as it closes automatically when file goes out of scope)
    file.close();

    auto avg_compression_ratio = total_compression_ratio / count;
    std::cout << "for " << count << " times compress, avg_compression_ratio:" << avg_compression_ratio << std::endl;
    CUBE_LOG_DEBUG("run case end SnappyCompressRealBlocksTest");
}


BOOST_AUTO_TEST_CASE(ZlibCompressTest) {
    CUBE_LOG_DEBUG("run case begin ZlibCompressTest");
    Compressor compressor;
    auto zlib_callback = [&compressor] (uint32_t length, uint32_t max_message_size, bool check_result) -> void {
        std::string data_str;
        if (length == 0)
        {
            data_str =
                "The coastal town of Elderglow nestles between jagged cliffs and the endless expanse of the sapphire "
                "ocean, where waves crash rhythmically against weathered rocks, sending sprays of saltwater into the "
                "air. Dawn breaks with a soft pink hue, painting the sky as fishermen haul their nets onto creaking "
                "wooden boats, their faces etched with the resilience of lives spent battling the sea. Gulls soar "
                "overhead, their cries mingling with the clatter of market stalls opening along the cobblestone "
                "promenade, where vendors arrange baskets of fresh oysters, crabs, and silvery fish caught just hours "
                "before. The scent of brine blends with the aroma of baking bread from a stone-walled bakery, its "
                "chimney puffing wisps of smoke into the crisp morning air. Beyond the harbor, a winding path climbs "
                "the cliffs, lined with wild heather and gorse that sway in the salty breeze. At the summit, an "
                "ancient lighthouse stands, its faded red and white stripes a beacon for ships navigating the "
                "treacherous reefs. Inside, the keeper, a stooped figure with eyes like the sea itself, polishes the "
                "great lens, whispering tales of storms and shipwrecks to no one but the wind. Below, children chase "
                "each other through narrow alleys, their laughter echoing off pastel-colored cottages adorned with "
                "flower boxes bursting with geraniums. The town square buzzes with activity as merchants barter over "
                "barrels of wine and crates of citrus from distant lands, their voices a lively symphony of accents. A "
                "fiddler plays a jaunty tune near the fountain, where water sparkles in the sunlight, drawing a small "
                "crowd of dancers who twirl in celebration of nothing more than the joy of a new day. Beyond the "
                "square, an old stone bridge arches over a tidal river, its surface worn smooth by centuries of "
                "footsteps. On its banks, an artist sets up her easel, capturing the play of light on the water, her "
                "brushstrokes bold yet delicate. Further inland, rolling fields of lavender stretch toward the "
                "horizon, their purple waves releasing a sweet fragrance that calms the soul. Beekeepers tend to hives "
                "tucked among the blooms, their hands steady as they harvest honey that tastes of the wild coast. In "
                "the distance, a forest of towering pines looms, its shadows hiding trails where locals gather "
                "mushrooms and tell stories of the spirits said to dwell among the trees. As noon approaches, the town "
                "pulses with life: a blacksmith hammers glowing iron, a seamstress stitches sails for the next voyage, "
                "and a poet recites verses to a crowd gathered beneath an ancient oak. The oak, gnarled and sprawling, "
                "is the heart of Elderglow, its roots entwined with the town’s history, from the days of pirates to "
                "the quiet prosperity of today. Elders sit in its shade, sharing tales of ancestors who built the "
                "first ships that sailed to uncharted waters. By afternoon, the tide recedes, revealing tidepools "
                "teeming with starfish and anemones, where children kneel to marvel at the tiny worlds within. The sun "
                "climbs higher, warming the cliffs until they glow like amber, and the sea shimmers with a thousand "
                "points of light. Fishermen return with their catch, their boats bobbing in the harbor as families "
                "gather to mend nets and share meals of grilled fish and crusty bread. As evening falls, the town "
                "gathers for a festival, lanterns glowing like fireflies along the promenade. Musicians play haunting "
                "melodies on fiddles and flutes, while dancers spin under the stars. The lighthouse beam sweeps across "
                "the sea, guiding a lone ship home, its sails catching the last light of day. In the quiet moments, "
                "the townsfolk pause to listen to the waves, each crash a reminder of the ocean’s eternal presence. "
                "Elderglow thrives in this balance of toil and celebration, its people bound to the sea, the cliffs, "
                "and the stories that weave them together. The night deepens, and the stars burn bright, mirroring the "
                "resilience and hope of a town that has weathered storms and emerged stronger, its heart beating in "
                "rhythm with the tides, its spirit as boundless as the horizon that stretches beyond the edge of the "
                "world.";
        }
        else
        {
            data_str = RandomString(length);
        }

        // zlib
        bytes data = asBytes(data_str);
        std::shared_ptr<bytes> compressed_value(new bytes());
        BOOST_CHECK_EQUAL(compressor.Compress(data, compressed_value.get()), true);

        std::cout << "original size:" << data_str.size() << " after zlib compress size:" << compressed_value->size() << std::endl;
        // BOOST_CHECK(data_str.size() > compressed_value->size());

        std::shared_ptr<bytes> uncompressed_value(new bytes());
        bool actual_result = compressor.UnCompress(*compressed_value.get(),
                                                    uncompressed_value.get(),
                                                    data.size(),
                                                    max_message_size);
        BOOST_CHECK_EQUAL(actual_result, check_result);
        if (check_result) {
            BOOST_CHECK_EQUAL(data_str, std::string(uncompressed_value->begin(), uncompressed_value->end()));
        }
    };

    zlib_callback(0, 10, false);
    zlib_callback(0, 100 * 1024 * 1024, true);
    zlib_callback(1024, 10, false);
    zlib_callback(1024, 100 * 1024 * 1024, true);
    zlib_callback(10 * 1024, 10, false);
    zlib_callback(100 * 1024, 100 * 1024 * 1024, true);
    zlib_callback(1024 * 1024, 10, false);
    zlib_callback(1024 * 1024, 100 * 1024 * 1024, true);
    zlib_callback(10 * 1024 * 1024, 10, false);
    zlib_callback(10 * 1024 * 1024, 100 * 1024 * 1024, true);
    CUBE_LOG_DEBUG("run case end ZlibCompressTest");
}

BOOST_AUTO_TEST_CASE(ZlibCompressWithMetaInfoTest) {
    CUBE_LOG_DEBUG("run case begin ZlibCompressWithMetaInfoTest");
    Compressor compressor;
    auto zlib_callback = [&compressor] (uint32_t length, uint32_t max_message_size, bool check_result) -> void {
        std::string data_str;
        if (length == 0)
        {
            data_str =
                "The coastal town of Elderglow nestles between jagged cliffs and the endless expanse of the sapphire "
                "ocean, where waves crash rhythmically against weathered rocks, sending sprays of saltwater into the "
                "air. Dawn breaks with a soft pink hue, painting the sky as fishermen haul their nets onto creaking "
                "wooden boats, their faces etched with the resilience of lives spent battling the sea. Gulls soar "
                "overhead, their cries mingling with the clatter of market stalls opening along the cobblestone "
                "promenade, where vendors arrange baskets of fresh oysters, crabs, and silvery fish caught just hours "
                "before. The scent of brine blends with the aroma of baking bread from a stone-walled bakery, its "
                "chimney puffing wisps of smoke into the crisp morning air. Beyond the harbor, a winding path climbs "
                "the cliffs, lined with wild heather and gorse that sway in the salty breeze. At the summit, an "
                "ancient lighthouse stands, its faded red and white stripes a beacon for ships navigating the "
                "treacherous reefs. Inside, the keeper, a stooped figure with eyes like the sea itself, polishes the "
                "great lens, whispering tales of storms and shipwrecks to no one but the wind. Below, children chase "
                "each other through narrow alleys, their laughter echoing off pastel-colored cottages adorned with "
                "flower boxes bursting with geraniums. The town square buzzes with activity as merchants barter over "
                "barrels of wine and crates of citrus from distant lands, their voices a lively symphony of accents. A "
                "fiddler plays a jaunty tune near the fountain, where water sparkles in the sunlight, drawing a small "
                "crowd of dancers who twirl in celebration of nothing more than the joy of a new day. Beyond the "
                "square, an old stone bridge arches over a tidal river, its surface worn smooth by centuries of "
                "footsteps. On its banks, an artist sets up her easel, capturing the play of light on the water, her "
                "brushstrokes bold yet delicate. Further inland, rolling fields of lavender stretch toward the "
                "horizon, their purple waves releasing a sweet fragrance that calms the soul. Beekeepers tend to hives "
                "tucked among the blooms, their hands steady as they harvest honey that tastes of the wild coast. In "
                "the distance, a forest of towering pines looms, its shadows hiding trails where locals gather "
                "mushrooms and tell stories of the spirits said to dwell among the trees. As noon approaches, the town "
                "pulses with life: a blacksmith hammers glowing iron, a seamstress stitches sails for the next voyage, "
                "and a poet recites verses to a crowd gathered beneath an ancient oak. The oak, gnarled and sprawling, "
                "is the heart of Elderglow, its roots entwined with the town’s history, from the days of pirates to "
                "the quiet prosperity of today. Elders sit in its shade, sharing tales of ancestors who built the "
                "first ships that sailed to uncharted waters. By afternoon, the tide recedes, revealing tidepools "
                "teeming with starfish and anemones, where children kneel to marvel at the tiny worlds within. The sun "
                "climbs higher, warming the cliffs until they glow like amber, and the sea shimmers with a thousand "
                "points of light. Fishermen return with their catch, their boats bobbing in the harbor as families "
                "gather to mend nets and share meals of grilled fish and crusty bread. As evening falls, the town "
                "gathers for a festival, lanterns glowing like fireflies along the promenade. Musicians play haunting "
                "melodies on fiddles and flutes, while dancers spin under the stars. The lighthouse beam sweeps across "
                "the sea, guiding a lone ship home, its sails catching the last light of day. In the quiet moments, "
                "the townsfolk pause to listen to the waves, each crash a reminder of the ocean’s eternal presence. "
                "Elderglow thrives in this balance of toil and celebration, its people bound to the sea, the cliffs, "
                "and the stories that weave them together. The night deepens, and the stars burn bright, mirroring the "
                "resilience and hope of a town that has weathered storms and emerged stronger, its heart beating in "
                "rhythm with the tides, its spirit as boundless as the horizon that stretches beyond the edge of the "
                "world.";
        }
        else
        {
            data_str = RandomString(length);
        }

        // zlib
        bytes data = asBytes(data_str);
        std::shared_ptr<bytes> compressed_value(new bytes());
        BOOST_CHECK_EQUAL(compressor.CompressWithMetaInfo(data, compressed_value.get()), true);
        std::cout << "original size:" << data_str.size() << " after zlib compress with metainfo size:" << compressed_value->size() << std::endl;

        CompressType compress_type;
        uint32_t compressed_data_len;
        BOOST_CHECK(compressor.CheckMetaInfo((const char*)compressed_value->data(),
                                             compressed_value->size(),
                                             compress_type,
                                             compressed_data_len));
        BOOST_CHECK_EQUAL(compress_type, CompressType::ZLIB);

        std::shared_ptr<bytes> uncompressed_value(new bytes());

        bool actual_result = compressor.UnCompress(bytes(compressed_value->begin() + 3, compressed_value->end() - 2),
                                                   uncompressed_value.get(),
                                                   data.size(),
                                                   max_message_size);
        BOOST_CHECK_EQUAL(actual_result, check_result);
        if (check_result) {
            BOOST_CHECK_EQUAL(data_str, std::string(uncompressed_value->begin(), uncompressed_value->end()));
        }

    };

    zlib_callback(0, 10, false);
    zlib_callback(0, 100 * 1024 * 1024, true);
    zlib_callback(1024, 10, false);
    zlib_callback(1024, 100 * 1024 * 1024, true);
    zlib_callback(10 * 1024, 10, false);
    zlib_callback(100 * 1024, 100 * 1024 * 1024, true);
    zlib_callback(1024 * 1024, 10, false);
    zlib_callback(1024 * 1024, 100 * 1024 * 1024, true);
    zlib_callback(10 * 1024 * 1024, 10, false);
    zlib_callback(10 * 1024 * 1024, 100 * 1024 * 1024, true);

    CUBE_LOG_DEBUG("run case end ZlibCompressWithMetaInfoTest");
}

BOOST_AUTO_TEST_SUITE_END()
