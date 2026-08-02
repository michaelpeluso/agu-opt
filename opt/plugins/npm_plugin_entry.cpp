// opt/plugins/npm_plugin_entry.cpp — New Pass Manager plugin entry point.
//
// Registers the two IR-level optimization passes with LLVM's NPM pipeline.
// Load via:
//   opt-17 --load-pass-plugin=./libNPMPassesPlugin.so \
//          --passes="alg-opt,stack-layout" input.ll -S -o output.ll

#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"

#include "opt/plugins/su_pass.h"
#include "opt/plugins/stack_layout_pass.h"

using namespace llvm;

static bool parsePipelineElement(
    StringRef Name, 
    FunctionPassManager &FPM,
    ArrayRef<PassBuilder::PipelineElement>
) {
    if (Name == "alg-opt") {
        FPM.addPass(AlgOptPass());
        return true;
    }
    if (Name == "stack-layout") {
        FPM.addPass(StackLayoutPass());
        return true;
    }
    return false;
}

static void registerCallbacks(PassBuilder &PB) {
    PB.registerPipelineParsingCallback(parsePipelineElement);
}

extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {LLVM_PLUGIN_API_VERSION, "NPMPassesPlugin", LLVM_VERSION_STRING,
           registerCallbacks};
}
