#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>
#include <string>

#include "nrsim/config.hpp"

using namespace nrsim;

TEST(Config, LoadsShippedScenario) {
    const Config c = load_config(std::string(NRSIM_SOURCE_DIR) + "/configs/uma_200ue_mixed.yaml");
    EXPECT_EQ(c.cells, 3);
    EXPECT_EQ(c.ues_per_cell, 200);
    ASSERT_EQ(c.speeds_kmh.size(), 3u);
    EXPECT_EQ(c.speeds_kmh[2], 120.0);
    EXPECT_EQ(c.cqi_table, 2);
    EXPECT_EQ(c.harq_processes, 16);
    EXPECT_EQ(c.n_rbg(), 18);  // 273 PRBs / 16 = 17 full RBGs + 1 PRB
    EXPECT_EQ(c.n_slots(), 20000);
}

TEST(Config, AllShippedConfigsParse) {
    for (const char* f : {"uma_200ue_mixed.yaml", "uma_full_buffer.yaml", "latency_1cell.yaml", "speed_test.yaml"})
        EXPECT_NO_THROW(load_config(std::string(NRSIM_SOURCE_DIR) + "/configs/" + f)) << f;
}

TEST(Config, NestedKeysAndComments) {
    const std::string path = ::testing::TempDir() + "nrsim_cfg_test.yaml";
    {
        std::ofstream f(path);
        f << "# comment\ncells: 2   # trailing\nues_per_cell: 7\nharq:\n  max_tx: 3\n  combining: \"ir\"\n"
             "channel:\n  fixed_sinr_db: 12.5\nspeeds_kmh: [3, 60]\n";
    }
    const Config c = load_config(path);
    EXPECT_EQ(c.cells, 2);
    EXPECT_EQ(c.ues_per_cell, 7);
    EXPECT_EQ(c.harq_max_tx, 3);
    EXPECT_EQ(c.harq_combining, "ir");
    EXPECT_DOUBLE_EQ(c.fixed_sinr_db, 12.5);
    EXPECT_EQ(c.speeds_kmh.size(), 2u);
    std::remove(path.c_str());
}

TEST(Config, OverridesAndErrors) {
    Config c;
    apply_override(c, "sched.pdcch_max_ue", "8");
    EXPECT_EQ(c.pdcch_max_ue, 8);
    apply_override(c, "la.olla", "false");
    EXPECT_FALSE(c.olla);
    EXPECT_THROW(apply_override(c, "no.such.key", "1"), std::runtime_error);
    EXPECT_THROW(apply_override(c, "cells", "abc"), std::runtime_error);
    c.cells = 4;
    EXPECT_THROW(validate(c), std::runtime_error);
}
