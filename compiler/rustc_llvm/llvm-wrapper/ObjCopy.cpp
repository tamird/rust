#include "llvm/ObjCopy/ObjCopy.h"
#include "LLVMWrapper.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ObjCopy/ConfigManager.h"
#include "llvm/Object/Binary.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"

using namespace llvm;

static Error stripMachO(StringRef Executable, StringRef Option) {
  objcopy::ConfigManager Config;
  Config.Common.InputFilename = Executable;
  // The Mach-O writer uses the output basename for the code signing identifier.
  Config.Common.OutputFilename = Executable;
  if (Option == "--strip-debug")
    Config.Common.StripDebug = true;
  else if (Option == "--discard-all") {
    Config.Common.DiscardMode = objcopy::DiscardType::All;
    Config.Common.StripDebug = true;
  } else if (Option == "--strip-all")
    Config.Common.StripAll = true;
  else
    return createStringError("unsupported Mach-O strip option: %s",
                             Option.str().c_str());

  // Replace the referent if the linker wrote through an output symlink.
  SmallString<256> Destination;
  if (auto EC = sys::fs::real_path(Executable, Destination))
    return errorCodeToError(EC);
  sys::fs::file_status Original;
  if (auto EC = sys::fs::status(Destination, Original))
    return errorCodeToError(EC);

  SmallString<256> Temporary;
  int FD;
  if (auto EC = sys::fs::createUniqueFile(Destination + ".strip-%%%%%%", FD,
                                          Temporary, sys::fs::OF_None, 0600))
    return errorCodeToError(EC);
  FileRemover Remove(Temporary);
  raw_fd_ostream Out(FD, true);
  Error Result = [&]() -> Error {
    auto Binary = object::createBinary(Destination);
    if (!Binary)
      return Binary.takeError();
    return objcopy::executeObjcopyOnBinary(Config, *Binary->getBinary(), Out);
  }();
  Out.flush();
  if (auto EC = Out.error()) {
    Out.clear_error();
    Result = joinErrors(std::move(Result), errorCodeToError(EC));
  }
  if (Result)
    return Result;
  auto Permissions = Original.permissions();
#ifndef _WIN32
  sys::fs::file_status Staged;
  if (auto EC = sys::fs::status(FD, Staged))
    return errorCodeToError(EC);
  if (Staged.getUser() != Original.getUser() ||
      Staged.getGroup() != Original.getGroup()) {
    if (Staged.getUser() == 0) {
      if (auto EC = sys::fs::changeFileOwnership(FD, Original.getUser(),
                                                 Original.getGroup()))
        return errorCodeToError(EC);
    } else {
      Permissions = static_cast<sys::fs::perms>(
          Permissions & ~(sys::fs::set_uid_on_exe | sys::fs::set_gid_on_exe));
    }
  }
  if (auto EC = sys::fs::setPermissions(FD, Permissions))
#else
  if (auto EC = sys::fs::setPermissions(Temporary, Permissions))
#endif
    return errorCodeToError(EC);
  Out.close();
  if (auto EC = Out.error()) {
    Out.clear_error();
    return errorCodeToError(EC);
  }
  if (auto EC = sys::fs::rename(Temporary, Destination))
    return errorCodeToError(EC);
  Remove.releaseFile();
  return Error::success();
}

extern "C" void LLVMRustStripMachO(const char *Executable, const char *Option,
                                   RustStringRef Message) {
  if (Error E = stripMachO(Executable, Option))
    RawRustStringOstream(Message) << toString(std::move(E));
}
