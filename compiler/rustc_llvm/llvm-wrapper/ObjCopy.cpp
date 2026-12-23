#include "llvm/ObjCopy/ObjCopy.h"
#include "LLVMWrapper.h"
#include "llvm/ObjCopy/ConfigManager.h"
#include "llvm/Object/Binary.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"

using namespace llvm;

// Keep these discriminants in sync with ObjectStripMode in rustc_codegen_ssa.
enum class ObjectStripMode : uint8_t {
  Debug = 0,  // --strip-debug
  Locals = 1, // --discard-all
  All = 2,    // --strip-all
};

static Error stripObject(StringRef Executable, ObjectStripMode Mode) {
  objcopy::ConfigManager Config;
  Config.Common.InputFilename = Executable;
  // The Mach-O writer uses the output basename for the code signing identifier.
  Config.Common.OutputFilename = Executable;
  Config.Common.StripAll = Mode == ObjectStripMode::All;
  Config.Common.StripDebug = !Config.Common.StripAll;
  if (Mode == ObjectStripMode::Locals)
    Config.Common.DiscardMode = objcopy::DiscardType::All;

  auto Permissions = FilePermissionsApplier::create(Executable);
  if (!Permissions)
    return Permissions.takeError();

  // Use the same temporary file as llvm-objcopy's writeToOutput, but
  // handle write errors before raw_fd_ostream's destructor aborts rustc.
  auto Temp = sys::fs::TempFile::create(
      Executable + ".strip-%%%%%%", sys::fs::owner_read | sys::fs::owner_write);
  if (!Temp)
    return Temp.takeError();

  // Release the input mapping before replacing the file on Windows.
  Error Result = [&]() -> Error {
    auto Binary = object::createBinary(Executable);
    if (!Binary)
      return Binary.takeError();
    raw_fd_ostream Out(Temp->FD, /*shouldClose=*/false);
    Error E =
        objcopy::executeObjcopyOnBinary(Config, *Binary->getBinary(), Out);
    Out.flush();
    if (auto EC = Out.error()) {
      Out.clear_error();
      return joinErrors(std::move(E), errorCodeToError(EC));
    }
    return E;
  }();
  if (Result)
    return joinErrors(std::move(Result), Temp->discard());
  if (Error E = Temp->keep(Executable))
    return E;
  return Permissions->apply(Executable);
}

extern "C" void LLVMRustStripObject(const char *Executable, uint8_t Mode,
                                    RustStringRef Message) {
  if (Error E = stripObject(Executable, static_cast<ObjectStripMode>(Mode)))
    RawRustStringOstream(Message) << toString(std::move(E));
}
