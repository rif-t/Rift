#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "compiler.h"
#include "interpreter.h"
#include "ir.h"
#include "ir_builder.h"
#include "module_loader.h"

using namespace rift;

namespace {
void printUsage()
{
    std::cerr << "Usage:\n"
              << "  rift <file>                         Run using interpreter\n"
              << "  rift build <file> -o <output>       Compile to native executable\n"
              << "  rift --compile <file> -o <output>   Compile to native executable\n"
              << "  rift --emit-cpp <file> [-o <out>]   Emit generated C++23 source\n"
              << "  rift --emit-ir <file> [--no-opt]    Emit Rift IR (and validate it)\n"
              << "  rift --run-native <file>            Compile to native executable and run\n";
}

std::string defaultOutputPath(const std::filesystem::path& source)
{
    std::filesystem::path out = source;
#ifdef _WIN32
    out.replace_extension(".exe");
#else
    out.replace_extension("");
#endif
    return out.string();
}
}

int main(int argc, char* argv[])
{
    if (argc < 2) {
        printUsage();
        return 1;
    }

    const std::string first = argv[1];
    const bool buildMode = first == "build" || first == "--compile";
    const bool emitCppMode = first == "--emit-cpp";
    const bool emitIrMode = first == "--emit-ir";
    const bool runNativeMode = first == "--run-native";

    try {
        if (!buildMode && !emitCppMode && !emitIrMode && !runNativeMode) {
            Program program = loadProgram(first);
            Interpreter interpreter;
            interpreter.run(program);
            return 0;
        }

        if (argc < 3) {
            printUsage();
            return 1;
        }

        if (emitIrMode) {
            std::string sourcePath;
            bool optimize = true;
            for (int i = 2; i < argc; ++i) {
                const std::string arg = argv[i];
                if (arg == "--no-opt" || arg == "-O0") optimize = false;
                else if (sourcePath.empty()) sourcePath = arg;
                else throw std::runtime_error("Unexpected argument: " + arg);
            }
            if (sourcePath.empty()) {
                printUsage();
                return 1;
            }
            Program program = loadProgram(sourcePath);
            const AnalysisResult analysis = validateProgram(program);
            ir::IrProgram irProgram = ir::buildIr(program, analysis);
            ir::validateIr(irProgram);
            if (optimize) {
                ir::optimizeIr(irProgram);
                ir::validateIr(irProgram);
            }
            std::cout << ir::dumpIr(irProgram);
            return 0;
        }

        std::string sourcePath;
        CompileOptions options;
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "-o" && i + 1 < argc) {
                if (emitCppMode) options.emitCppPath = argv[++i];
                else options.outputPath = argv[++i];
            } else if (arg == "--emit-cpp" && i + 1 < argc) {
                options.emitCppPath = argv[++i];
            } else if (arg == "--cxx" && i + 1 < argc) {
                options.cxxCompiler = argv[++i];
            } else if (arg == "-O0") {
                options.optimize = false;
            } else if (arg == "--keep-temp") {
                options.keepTempFiles = true;
            } else if (sourcePath.empty()) {
                sourcePath = arg;
            } else {
                throw std::runtime_error("Unexpected argument: " + arg);
            }
        }

        if (sourcePath.empty()) {
            printUsage();
            return 1;
        }

        Program program = loadProgram(sourcePath);

        if (emitCppMode) {
            if (options.emitCppPath.empty()) {
                const AnalysisResult analysis = validateProgram(program);
                std::cout << generateNativeCpp(program, analysis);
            } else {
                compileToNative(program, options);
            }
            return 0;
        }

        if (runNativeMode) {
            const std::filesystem::path src(sourcePath);
            std::filesystem::path tempExe = std::filesystem::temp_directory_path() / ("rift_run_" + src.stem().string()
#ifdef _WIN32
                + ".exe"
#endif
            );
            options.outputPath = tempExe.string();
            compileToNative(program, options);
#ifdef _WIN32
            const std::string runCmd = "\"" + tempExe.string() + "\"";
#else
            const std::string runCmd = "\"" + tempExe.string() + "\"";
#endif
            const int rc = std::system(runCmd.c_str());
            if (!options.keepTempFiles) {
                std::error_code ec;
                std::filesystem::remove(tempExe, ec);
            }
            return rc == 0 ? 0 : 1;
        }

        if (options.outputPath.empty()) {
            options.outputPath = defaultOutputPath(sourcePath);
        }
        compileToNative(program, options);
        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }
}
