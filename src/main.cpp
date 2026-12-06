// nrsim: 5G NR downlink MAC scheduler simulator.
//   ./nrsim --config configs/uma_200ue_mixed.yaml --scheduler qos_pf --seed 42
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "nrsim/config.hpp"
#include "nrsim/scheduler.hpp"
#include "nrsim/sim.hpp"

namespace {

void usage() {
    std::cerr << "usage: nrsim --config FILE [--scheduler NAME] [--seed N] [--out results.json]\n"
                 "             [--ue-csv FILE] [--bler-csv FILE] [--set key=value]... [--quiet]\n"
                 "schedulers:";
    for (const auto& s : nrsim::scheduler_names()) std::cerr << ' ' << s;
    std::cerr << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string config_path, sched = "pf", out_path, ue_csv, bler_csv;
    uint64_t seed = 42;
    bool quiet = false;
    std::vector<std::pair<std::string, std::string>> sets;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                usage();
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--config") config_path = next();
        else if (a == "--scheduler") sched = next();
        else if (a == "--seed") seed = std::stoull(next());
        else if (a == "--out") out_path = next();
        else if (a == "--ue-csv") ue_csv = next();
        else if (a == "--bler-csv") bler_csv = next();
        else if (a == "--quiet") quiet = true;
        else if (a == "--set") {
            const std::string kv = next();
            const auto eq = kv.find('=');
            if (eq == std::string::npos) {
                std::cerr << "--set expects key=value\n";
                return 2;
            }
            sets.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
        } else if (a == "--help" || a == "-h") {
            usage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << a << "\n";
            usage();
            return 2;
        }
    }
    try {
        nrsim::Config cfg = config_path.empty() ? nrsim::Config{} : nrsim::load_config(config_path);
        for (const auto& [k, v] : sets) nrsim::apply_override(cfg, k, v);
        nrsim::validate(cfg);
        const nrsim::SimResult r = nrsim::run_simulation(cfg, sched, seed);
        const std::string json = r.to_json();
        if (out_path.empty()) {
            std::cout << json;
        } else {
            std::ofstream(out_path) << json;
        }
        if (!ue_csv.empty()) r.write_ue_csv(ue_csv);
        if (!bler_csv.empty()) r.write_bler_csv(bler_csv);
        if (!quiet) std::cerr << r.summary_text();
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
