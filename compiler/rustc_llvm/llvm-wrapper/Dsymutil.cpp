#include "llvm/ToolDrivers/dsymutil/DsymutilDriver.h"
#include <string>

extern "C" int LLVMRustDsymutil(const char *Executable) {
  char Tool[] = "dsymutil";
  std::string Input = Executable;
  if (!Input.empty() && Input.front() == '-')
    Input.insert(0, "./");
  char *Args[] = {Tool, Input.data(), nullptr};
  return llvm::dsymutil::dsymutilDriverMain(2, Args);
}
