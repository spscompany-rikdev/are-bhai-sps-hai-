// Windows sandbox layers for the browser process.  Chromium's own sandbox still confines the renderers; this adds an outer ring.
#include <windows.h>

#include <cstdlib>
#include <filesystem>

#include "safety.h"
#include "sandbox.h"

namespace sps::sandbox {
namespace {
HANDLE g_job = nullptr;  // kept open for the life of the process: when we die the job closes and Windows kills every child

void HardenProcess(EnterResult* r) {
  // libraries load from system32, the app folder and AddDllDirectory() paths only (never the current directory)
  using SetDefaultDllDirectoriesFn = BOOL(WINAPI*)(DWORD);
  if (auto fn = reinterpret_cast<SetDefaultDllDirectoriesFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetDefaultDllDirectories"))) {
    if (fn(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)) r->layers.push_back("dll-search-hardening");
  }
  SetDllDirectoryW(L"");
  using SetPolicyFn = BOOL(WINAPI*)(PROCESS_MITIGATION_POLICY, PVOID, SIZE_T);
  auto set_policy = reinterpret_cast<SetPolicyFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessMitigationPolicy"));
  if (!set_policy) { r->notes.push_back("Process mitigation policies are not available on this Windows version."); return; }
  PROCESS_MITIGATION_IMAGE_LOAD_POLICY img = {};
  img.NoRemoteImages = 1;
  img.NoLowMandatoryLabelImages = 1;
  img.PreferSystem32Images = 1;
  const bool a = set_policy(ProcessImageLoadPolicy, &img, sizeof(img)) != 0;
  PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY ext = {};
  ext.DisableExtensionPoints = 1;
  const bool b = set_policy(ProcessExtensionPointDisablePolicy, &ext, sizeof(ext)) != 0;
  // (Strict handle checks are NOT switched on for the browser process: Chromium/CEF itself closes and duplicates handles in ways that raise
  //  STATUS_INVALID_HANDLE under that policy, which made the whole browser crash at start-up. Chromium turns it on for its own child processes.)
  if (a || b) r->layers.push_back("process-mitigations");
}

void MakeJob(const Options& o, EnterResult* r) {
  g_job = CreateJobObjectW(nullptr, nullptr);
  if (!g_job) { r->notes.push_back("Could not create the Job Object."); return; }
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
  li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
  if (o.block_child) {
    // CEF needs its own helper processes (GPU, network, renderers, crashpad), so a hard "no children" is impossible; a cap stops fork bombs and runaway spawners.
    li.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
    li.BasicLimitInformation.ActiveProcessLimit = o.level == "paranoid" ? 64 : 160;
  }
  if (!SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof(li))) r->notes.push_back("Job limits were refused by Windows.");
  JOBOBJECT_BASIC_UI_RESTRICTIONS ui = {};
  // Only limits that cannot hurt a browser: Chromium's own sandbox creates alternate desktops for its renderers and uses global atoms and system
  // parameters, so JOB_OBJECT_UILIMIT_DESKTOP / GLOBALATOMS / SYSTEMPARAMETERS (which this job passes on to every child) made it crash.
  ui.UIRestrictionsClass = JOB_OBJECT_UILIMIT_DISPLAYSETTINGS | JOB_OBJECT_UILIMIT_EXITWINDOWS;
  SetInformationJobObject(g_job, JobObjectBasicUIRestrictions, &ui, sizeof(ui));
  if (AssignProcessToJobObject(g_job, GetCurrentProcess())) r->layers.push_back("job-object");
  else r->notes.push_back("This process is already inside a job that does not allow nesting; the Job Object layer is off.");
}
}  // namespace

EnterResult Enter(const Options& o, int, char**) {
  EnterResult r;
  if (o.scrub_env) {
    const auto gone = ScrubEnvironment();
    r.layers.push_back("env-scrub");
    if (!gone.empty()) r.notes.push_back(std::to_string(gone.size()) + " secret environment variable(s) removed from the browser.");
  }
  if (o.temp_jail) {
    std::error_code ec;
    const std::string tmp = o.data_dir + "/sandbox_tmp";
    std::filesystem::create_directories(tmp, ec);
    std::string w = tmp;
    for (char& c : w) if (c == '/') c = '\\';
    if (!ec) {
      SetEnvironmentVariableA("TEMP", w.c_str());
      SetEnvironmentVariableA("TMP", w.c_str());
      r.layers.push_back("temp-jail");
    }
  }
  if (CurrentStage() >= 1) {   // an earlier start crashed: layers that act on Chromium's child processes stay off (see StartupBegin)
    r.notes.push_back("Reduced mode after a failed start: process hardening, Job Object and temp jail are off. Delete startup_stage.txt in the data folder to try them again.");
    return r;
  }
  HardenProcess(&r);
  if (o.job_limits) MakeJob(o, &r);
  return r;
}

}  // namespace sps::sandbox
