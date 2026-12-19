// macOS helper process (renderer, GPU, utility, ...). CEF starts these from "SPS Browser Helper*.app" inside the main bundle (Contents/Frameworks).
// Same pattern as CEF's own cefsimple example: the CEF framework is loaded at run time (needed by the macOS sandbox).
#include <cstdio>
#include <cstring>

#include "include/cef_app.h"
#include "include/wrapper/cef_library_loader.h"

#if defined(CEF_USE_SANDBOX)
#include "include/cef_sandbox_mac.h"
#endif

static bool HasNoSandboxArg(int argc, char* argv[]) {
  for (int i = 1; i < argc; ++i) {
    if (argv[i] && std::strcmp(argv[i], "--no-sandbox") == 0) return true;
  }
  return false;
}

int main(int argc, char* argv[]) {
#if defined(CEF_USE_SANDBOX)
  CefScopedSandboxContext sandbox_context;
  if (!HasNoSandboxArg(argc, argv)) {
    if (!sandbox_context.Initialize(argc, argv)) {
      std::fprintf(stderr, "SPS helper: sandbox_context.Initialize failed\n");
      return 1;
    }
  }
#endif
  CefScopedLibraryLoader library_loader;
  if (!library_loader.LoadInHelper()) {
    std::fprintf(stderr, "SPS helper: LoadInHelper failed (argv0=%s)\n", (argc > 0 && argv[0]) ? argv[0] : "");
    return 1;
  }
  CefMainArgs main_args(argc, argv);
  return CefExecuteProcess(main_args, nullptr, nullptr);
}
