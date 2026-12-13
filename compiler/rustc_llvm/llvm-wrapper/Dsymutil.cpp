#include "llvm/Support/LLVMDriver.h"
#include <string>

int dsymutil_main(int argc, char **argv, const llvm::ToolContext &);

extern "C" int LLVMRustDsymutil(const char *Executable) {
  char Tool[] = "dsymutil";
  std::string Input = Executable;
  if (!Input.empty() && Input.front() == '-')
    Input.insert(0, "./");
  char *Args[] = {Tool, Input.data(), nullptr};
  return dsymutil_main(2, Args, {Tool, nullptr, false});
}
