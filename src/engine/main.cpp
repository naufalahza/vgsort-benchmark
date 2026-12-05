#include <CLI/CLI.hpp>

#include <print>

int main(int argc, char** argv) {
    CLI::App app{"sortbench — Video Game Sales Sorting & Benchmarking Engine"};
    app.set_version_flag("-v,--version", "1.0.0");
    CLI11_PARSE(app, argc, argv);
    std::println("sortbench 1.0.0 (Phase 0 setup ready)");
    return 0;
}
