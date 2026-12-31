/*
 * cli.cpp — Command-line mode, the same on every system
 * Part of dmgconverter  —  2026 Jeff Molofee (NeHe)
 */
#include "dmg-converter.h"
#include <cstdio>
#include <exception>

static void printUsage(const char* exe) {
    printf("Usage:\n");
    printf("  %s input.dmg                 Convert to .img\n", exe);
    printf("  %s input.dmg output.img      Convert to specified output\n", exe);
    printf("  %s -l input.dmg              List partitions\n", exe);
    printf("  %s -h                        Show this help\n", exe);
}

static std::string replaceExt(const std::string& path, const std::string& newExt) {
    size_t dot = path.rfind('.');
    if (dot == std::string::npos) return path + newExt;
    return path.substr(0, dot) + newExt;
}

int runCli(const std::vector<std::string>& args) {
    const int argc = (int)args.size();

    // ── Parse arguments ───────────────────────────────────────────────────────
    bool listMode = false;
    std::string inputPath, outputPath;

    for (int i = 1; i < argc; ++i) {
        const std::string& a = args[i];
        if (a == "-l" || a == "--list") {
            listMode = true;
        } else if (a == "-h" || a == "--help") {
            printUsage(args[0].c_str());
            fflush(stdout);
            return 0;
        } else if (inputPath.empty()) {
            inputPath = a;
        } else if (outputPath.empty()) {
            outputPath = a;
        }
    }

    if (inputPath.empty()) {
        printUsage(args[0].c_str());
        fflush(stdout);
        return 1;
    }

    // ── List mode ─────────────────────────────────────────────────────────────
    if (listMode) {
        try {
            auto parts = listPartitions(inputPath);
            printf("Partitions in %s:\n\n", inputPath.c_str());
            printf("  %-4s  %10s  %10s  %6s  %s\n", "#", "Size (MB)", "Sectors", "Runs", "Name");
            printf("  %-4s  %10s  %10s  %6s  %s\n", "----", "----------", "----------", "------", "----------------------------------------");
            for (auto& p : parts)
                printf("  %-4d  %10.1f  %10llu  %6d  %s\n",
                       p.index, p.sizeMB, (unsigned long long)p.sectors, p.runs, p.name.c_str());
            printf("\n");
        } catch (const std::exception& e) {
            fprintf(stderr, "Error: %s\n", e.what());
            fflush(stderr);
            return 1;
        }
        fflush(stdout);
        return 0;
    }

    // ── Convert mode ──────────────────────────────────────────────────────────
    if (outputPath.empty())
        outputPath = replaceExt(inputPath, ".img");

    try {
        convertDmgToIso(inputPath, outputPath, [](int pct, const std::string& msg) {
            printf("[%3d%%] %s\n", pct, msg.c_str());
            fflush(stdout);
        });
        printf("\nDone! Output: %s\n", outputPath.c_str());
        fflush(stdout);

        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "Error: %s\n", e.what());
        fflush(stderr);
        return 1;
    }
}
