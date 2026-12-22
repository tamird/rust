#include "llvm/ToolDrivers/dsymutil/Dsymutil.h"
#include "LLVMWrapper.h"

using namespace llvm;

extern "C" void LLVMRustLinkDsymBundle(const char *Executable,
                                       RustStringRef Failure) {
  // As with the external tool, discard warnings when the link succeeds.
  std::string Messages;
  raw_string_ostream Diagnostics(Messages);
  if (Error E =
          dsymutil::linkDsymBundle(Executable, /*Bundle=*/{}, Diagnostics)) {
    RawRustStringOstream Output(Failure);
    Output << Messages;
    logAllUnhandledErrors(std::move(E), Output);
  }
}
