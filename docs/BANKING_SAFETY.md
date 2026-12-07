# Is SPS Browser safe for banking? (honest assessment)

## What protects a bank session (all checked in the code, none of it tested inside a real window yet)
| Risk | Protection | Where |
|---|---|---|
| Fake bank site (phishing, look-alike address) | Look-alike and brand check on every address (punycode, typos, extra words), phishing and malware lists, full-page warning before the page loads, a green chip "Bank site: checks passed" only for the real address | Rust core `PageCheck`, omnibox chip |
| Plain http or a broken padlock | HTTPS-only upgrade; **on bank pages a certificate error can never be bypassed** (Banking shield) | `CertificateDecision` |
| Bad extension or user script stealing the login | **No extension or user-script code runs on bank pages** (Banking shield, switch `banking_block_extensions`) | `InjectExtensions` |
| The AI assistant reading account data | **The AI gets an error instead of a bank page** (`banking_block_ai_read`) | page-text command |
| A hole in the web engine used by attackers (zero-day) | **Daily threat watch**: reads the public Chrome release notes; if an attack "in the wild" is announced and your engine is older than the fix, you are told and risky features (WebAssembly, new extension installs, JIT) are switched off until you update | `sps://threat-watch` |
| Old browser version | Signed automatic updates, downloaded in the background and installed silently when you close the browser | `auto_update_install` |
| Other sites spying or stealing in the same session | Site isolation, per-site permissions, tracker blocking, fingerprint protection, sandbox, optional lockdown mode | existing |
| Fake "your computer is infected, call us" pages | Scareware blocker | `block_scareware` |

Your own small bank or co-operative: add its address in Controls > Banking shield > "My own bank sites".

## What no browser can protect against
- A virus or keylogger already on the computer. Keep Windows Defender (or another antivirus) on.
- Giving away the OTP, PIN or CVV on the phone, in chat or on a page. No bank asks for them.
- Clicking a bank link from SMS, e-mail or chat. Type the address or use your own bookmark.
- A new, unknown attack on the same day it appears. The threat watch only knows what Google has published.

## What is not done
- The banking rules rely on a bank being recognised by address (built-in list and rules, plus your list). A bank that is neither will get normal, not banking, protection.
- No independent security audit; the code has never run in a real CEF window.
