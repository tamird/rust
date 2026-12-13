#include "LLVMWrapper.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/IR/DebugInfo.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/DiagnosticPrinter.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Verifier.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Linker/Linker.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Object/Archive.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/ToolOutputFile.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/IPO/GlobalDCE.h"
#include "llvm/Transforms/IPO/Internalize.h"

using namespace llvm;

namespace {

Expected<std::unique_ptr<Module>> readModule(MemoryBufferRef Input,
                                             LLVMContext &Context) {
  SMDiagnostic Diag;
  std::unique_ptr<Module> M = parseIR(Input, Diag, Context);
  if (M)
    return M;
  std::string Message;
  raw_string_ostream OS(Message);
  Diag.print("llvm-bitcode-linker", OS);
  return createStringError(Message);
}

Error linkInput(Linker &L, MemoryBufferRef Input, LLVMContext &Context) {
  std::unique_ptr<Module> M;
  if (identify_magic(Input.getBuffer()) == file_magic::archive) {
    auto Ar = object::Archive::create(Input);
    if (!Ar)
      return Ar.takeError();
    M = std::make_unique<Module>("ArchiveModule", Context);
    Linker Members(*M);
    Error Err = Error::success();
    for (const object::Archive::Child &Child : (*Ar)->children(Err)) {
      auto Buf = Child.getMemoryBufferRef();
      if (!Buf)
        return Buf.takeError();
      auto Bytes = arrayRefFromStringRef(Buf->getBuffer());
      if (!isBitcode(Bytes.begin(), Bytes.end()))
        continue;
      auto Member = readModule(*Buf, Context);
      if (!Member)
        return Member.takeError();
      if (Members.linkInModule(std::move(*Member)))
        return createFileError(
            Buf->getBufferIdentifier(),
            createStringError("could not link bitcode archive member"));
    }
    if (Err)
      return Err;
  } else {
    auto Result = readModule(Input, Context);
    if (!Result)
      return Result.takeError();
    M = std::move(*Result);
  }

  std::string Message;
  raw_string_ostream OS(Message);
  if (verifyModule(*M, &OS))
    return createStringError(Message);
  if (L.linkInModule(std::move(M)))
    return createStringError("could not link bitcode");
  return Error::success();
}

Error linkBitcode(ArrayRef<const char *> Files, ArrayRef<const char *> Exports,
                  StringRef Output, StringRef CPU, StringRef Features,
                  StringRef Level, bool Debug, raw_ostream &Diagnostics) {
  LLVMContext Context;
  Context.enableDebugTypeODRUniquing();
  bool HadError = false;
  struct ContextDiagnostics {
    bool &HadError;
    raw_ostream &OS;
  } D{HadError, Diagnostics};
  Context.setDiagnosticHandlerCallBack(
      [](const DiagnosticInfo *DI, void *Arg) {
        if (DI->getSeverity() == DS_Error) {
          auto &D = *static_cast<ContextDiagnostics *>(Arg);
          D.HadError = true;
          DiagnosticPrinterRawOStream Printer(D.OS);
          DI->print(Printer);
          D.OS << '\n';
        }
      },
      &D);

  Module M("llvm-link", Context);
  Linker L(M);
  for (const char *Path : Files) {
    auto Buffer = MemoryBuffer::getFileOrSTDIN(Path);
    if (!Buffer)
      return createFileError(Path, Buffer.getError());
    if (Error E = linkInput(L, (*Buffer)->getMemBufferRef(), Context))
      return createFileError(Path, std::move(E));
  }
  if (verifyModule(M, &Diagnostics))
    return createStringError("linked module failed verification");
  if (!Debug)
    StripDebugInfo(M);

  Triple TT(M.getTargetTriple());
  if (TT.getArch() != Triple::nvptx64)
    return createStringError("expected nvptx64 bitcode, got '%s'",
                             TT.str().c_str());
  std::string TargetError;
  const Target *T = TargetRegistry::lookupTarget(TT, TargetError);
  if (!T)
    return createStringError(TargetError);
  // opt uses the module triple. Only llc receives --mcpu and --mattr.
  auto CreateMachine = [&](StringRef CPU, StringRef Features) {
    TargetOptions Options;
    Options.MCOptions.AsmVerbose = true;
    return std::unique_ptr<TargetMachine>(T->createTargetMachine(
        TT, CPU, Features, Options, std::nullopt));
  };
  auto OptMachine = CreateMachine("", "");
  if (!OptMachine)
    return createStringError("could not create optimizer target machine");
  PassBuilder PB(OptMachine.get());
  LoopAnalysisManager LAM;
  FunctionAnalysisManager FAM;
  CGSCCAnalysisManager CGAM;
  ModuleAnalysisManager MAM;
  PB.registerModuleAnalyses(MAM);
  PB.registerCGSCCAnalyses(CGAM);
  PB.registerFunctionAnalyses(FAM);
  PB.registerLoopAnalyses(LAM);
  PB.crossRegisterProxies(LAM, FAM, CGAM, MAM);

#if LLVM_VERSION_GE(23, 0)
  if (Level == "Os" || Level == "Oz") {
    for (Function &F : M) {
      if (F.isDeclaration() || F.hasFnAttribute(Attribute::OptimizeNone))
        continue;
      F.addFnAttr(Attribute::OptimizeForSize);
      if (Level == "Oz")
        F.addFnAttr(Attribute::MinSize);
    }
    Level = "O2";
  }
#endif
  ModulePassManager Optimize;
  if (Error E =
          PB.parsePassPipeline(Optimize, ("default<" + Level + ">").str()))
    return E;
  StringSet<> Public;
  for (const char *Name : Exports)
    Public.insert(Name);
  Optimize.addPass(InternalizePass(
      [&](const GlobalValue &GV) { return Public.contains(GV.getName()); }));
  Optimize.addPass(GlobalDCEPass());
  Optimize.run(M, MAM);

  auto Codegen = CreateMachine(CPU, Features);
  if (!Codegen)
    return createStringError("could not create codegen target machine");
  for (Function &F : M) {
    if (!CPU.empty() && !F.hasFnAttribute("target-cpu"))
      F.addFnAttr("target-cpu", CPU);
    if (!Features.empty()) {
      StringRef Old = F.getFnAttribute("target-features").getValueAsString();
      F.addFnAttr("target-features",
                  Old.empty() ? Features.str() : (Old + "," + Features).str());
    }
  }
  M.setDataLayout(Codegen->createDataLayout());
  std::error_code EC;
  ToolOutputFile Out(Output, EC, sys::fs::OF_None);
  if (EC)
    return createFileError(Output, EC);
  {
    // The assembly printer can flush output when the pass manager is destroyed.
    legacy::PassManager Emit;
    if (Codegen->addPassesToEmitFile(Emit, Out.os(), nullptr,
                                     CodeGenFileType::AssemblyFile))
      return createStringError("target does not support assembly emission");
    Emit.run(M);
  }
  if (Output == "-")
    Out.os().flush();
  else
    Out.os().close();
  if (std::error_code EC = Out.os().error()) {
    Out.os().clear_error();
    return createFileError(Output, EC);
  }
  if (HadError)
    return createStringError("failed to generate assembly");
  Out.keep();
  return Error::success();
}

} // namespace

extern "C" void LLVMRustLinkBitcode(const char *const *Files, size_t NumFiles,
                                    const char *const *Exports,
                                    size_t NumExports, const char *Output,
                                    const char *CPU, const char *Features,
                                    const char *Level, bool Debug,
                                    RustStringRef Message) {
  RawRustStringOstream OS(Message);
  if (Error E = linkBitcode({Files, NumFiles}, {Exports, NumExports}, Output,
                            CPU, Features, Level, Debug, OS))
    OS << toString(std::move(E));
}
