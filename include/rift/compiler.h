#pragma once

#include "ast.h"
#include "semantic_analysis.h"

#include <string>

namespace rift {

struct CompileOptions {
    std::string outputPath;
    std::string emitCppPath;
    std::string cxxCompiler;
    bool optimize = true;
    bool keepTempFiles = false;
};

std::string generateNativeCpp(const Program& program, const AnalysisResult& analysis);
void compileToNative(const Program& program, const CompileOptions& options);

}
