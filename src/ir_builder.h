#pragma once

#include "ast.h"
#include "ir.h"
#include "semantic_analysis.h"

namespace rift::ir {

IrProgram buildIr(const Program& program, const AnalysisResult& analysis);

} // namespace rift::ir
