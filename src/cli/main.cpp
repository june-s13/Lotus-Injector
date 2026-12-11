#include "lotus/core/Config.hpp"
#include "lotus/core/InjectionManager.hpp"
#include "lotus/core/Injector.hpp"
#include "lotus/core/Logger.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/Version.hpp"

#include <CLI/CLI.hpp>
#include <cstdio>
#include <iostream>
#include <string>

using namespace lotus;

namespace {

void printMethods() {
    std::printf("Available injection methods:\n");
    for (const auto& descriptor : allMethods()) {
        std::printf("  %-22s %s\n",
                    std::string(descriptor.id).c_str(),
                    std::string(descriptor.name).c_str());
        std::printf("  %-22s   %s\n", "", std::string(descriptor.summary).c_str());
    }
}

void printProcesses(const std::string& filter) {
    std::printf("%-8s %-10s %s\n", "PID", "ARCH", "NAME");
    for (const auto& p : process::enumerate()) {
        if (!filter.empty() && !str::icontains(p.name, filter) &&
            std::to_string(p.pid).find(filter) == std::string::npos) {
            continue;
        }
        std::printf(
            "%-8u %-10s %s\n", p.pid, std::string(toString(p.arch)).c_str(), p.name.c_str());
    }
}

/// Resolve a target PID from either an explicit pid or a process name.
std::uint32_t resolvePid(std::uint32_t pid, const std::string& name) {
    if (pid != 0) {
        return pid;
    }
    if (name.empty()) {
        return 0;
    }
    auto matches = process::byName(name, /*exact=*/true);
    if (matches.empty()) {
        matches = process::byName(name, /*exact=*/false);
    }
    if (matches.empty()) {
        std::fprintf(stderr, "No process matches '%s'.\n", name.c_str());
        return 0;
    }
    if (matches.size() > 1) {
        std::fprintf(
            stderr, "'%s' is ambiguous (%zu matches). Use --pid:\n", name.c_str(), matches.size());
        for (const auto& m : matches) {
            std::fprintf(stderr, "  %u  %s\n", m.pid, m.name.c_str());
        }
        return 0;
    }
    return matches.front().pid;
}

bool confirmAuthorization() {
    std::printf("\nLotusHat is for authorized security testing only. Use it solely on systems you\n"
                "own or are explicitly authorized to test.\n"
                "Type 'I am authorized' to proceed (or pass --yes): ");
    std::string line;
    std::getline(std::cin, line);
    return line == "I am authorized";
}

} // namespace

int main(int argc, char** argv) {
    CLI::App app{"LotusHat CLI — authorized DLL injection for security research"};
    app.set_version_flag("--version", std::string(Version::kString));
    app.require_subcommand(1);

    bool verbose = false;
    app.add_flag("-v,--verbose", verbose, "Verbose logging");

    auto* listCmd = app.add_subcommand("list", "List running processes");
    std::string listFilter;
    listCmd->add_option("filter", listFilter, "Name or PID substring");

    app.add_subcommand("methods", "List available injection methods");

    auto* injectCmd = app.add_subcommand("inject", "Inject a DLL into a process");
    std::uint32_t pid = 0;
    std::string processName;
    std::string dllPath;
    std::string methodId = "create-remote-thread";
    int timeoutMs = 10000;
    bool noEntry = false;
    bool eraseHeaders = false;
    bool assumeYes = false;
    injectCmd->add_option("--pid", pid, "Target process id");
    injectCmd->add_option("-n,--process", processName, "Target process name (e.g. notepad.exe)");
    injectCmd->add_option("-d,--dll", dllPath, "Path to the DLL to inject")->required();
    injectCmd->add_option("-m,--method", methodId, "Injection method id (see 'methods')");
    injectCmd->add_option("--timeout", timeoutMs, "Remote-thread timeout in ms");
    injectCmd->add_flag("--no-entry", noEntry, "Do not call DllMain (manual map / reflective)");
    injectCmd->add_flag("--erase-headers", eraseHeaders, "Erase PE headers after mapping");
    injectCmd->add_flag("-y,--yes", assumeYes, "Assert authorization, skipping the prompt");

    CLI11_PARSE(app, argc, argv);

    Logger::init(config::defaultDirectory() / "logs", verbose);

    if (*listCmd) {
        printProcesses(listFilter);
        return 0;
    }
    if (app.got_subcommand("methods")) {
        printMethods();
        return 0;
    }
    if (*injectCmd) {
        if (!assumeYes && !confirmAuthorization()) {
            std::fprintf(stderr, "Authorization not confirmed. Aborting.\n");
            return 1;
        }

        const auto method = methodFromId(methodId);
        if (!method) {
            std::fprintf(
                stderr, "Unknown method '%s'. Run 'lotus-cli methods'.\n", methodId.c_str());
            return 1;
        }

        const std::uint32_t target = resolvePid(pid, processName);
        if (target == 0) {
            return 1;
        }

        InjectionRequest request;
        request.pid = target;
        request.dllPath = dllPath;
        request.method = *method;
        request.options.timeoutMs = static_cast<std::uint32_t>(timeoutMs);
        request.options.callEntryPoint = !noEntry;
        request.options.eraseHeaders = eraseHeaders;

        auto injector = makeInjector(*method);
        std::printf("Injecting '%s' into PID %u via %s...\n",
                    dllPath.c_str(),
                    target,
                    std::string(describe(*method).name).c_str());

        const InjectionResult result = injector->inject(request);
        if (result.success) {
            std::printf("OK: %s", result.message.c_str());
            if (result.remoteModuleBase) {
                std::printf(" @ 0x%llX", static_cast<unsigned long long>(result.remoteModuleBase));
            }
            std::printf("\n");
            return 0;
        }
        std::fprintf(stderr, "FAILED: %s\n", result.message.c_str());
        return 2;
    }

    return 0;
}
