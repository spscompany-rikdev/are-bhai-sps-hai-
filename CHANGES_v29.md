# v29
- Fix: browser closing (AV in Client::OnBeforeClose after window teardown): router null-guards, `gone_` guard in PushState, `OpenTab("sps://...")` routed to internal pages.
- Windows: install folder gets read access for AppContainer (GPU helper) at install and at first run (icacls) - targets the first-run crash.
- Fix compile: cef_parser.h in shell_downloads.cc.
- AI assistant: Models (download) section with Download/Cancel/Use/Remove + progress (official Hugging Face https addresses, saved in the data folder, .part file until complete);
  AI settings: context window, messages remembered, automatic trimming, temperature, max answer length, CPU threads, reset, apply & reload.
