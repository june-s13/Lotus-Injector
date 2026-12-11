# Security Policy & Acceptable Use

## Intended purpose

Lotus Injector is a **defensive-security research and training tool**. DLL
injection is a dual-use technique: the same primitives that load a legitimate
overlay, accessibility shim, or instrumentation library into a process are also
used by malware. Understanding them first-hand is a core skill for:

- **Red teams & penetration testers** validating EDR/AV detection coverage during
  authorized engagements.
- **Blue teams & detection engineers** generating known-good telemetry to tune
  and test their sensors.
- **Malware analysts & reverse engineers** studying loader behaviour in a lab.
- **Developers** of debuggers, profilers, overlays, and game-modding tools.

Every technique implemented here is publicly documented (Microsoft Learn,
*Windows Internals*, and standard malware-analysis curricula). Lotus ships **no
exploit, no payload, and no self-propagation** — it is a loader that uses
documented Win32 APIs with privileges the operator already holds on the machine.

## Acceptable use

You may use Lotus Injector only on:

1. Systems you **own**, or
2. Systems you have **explicit, written authorization** to test.

Running it against software or systems you do not own or are not authorized to
test may violate the Computer Fraud and Abuse Act (US), the Computer Misuse Act
(UK), and equivalent laws elsewhere, as well as the terms of service of the
target software. **You are solely responsible for how you use this tool.**

The application enforces a one-time authorization acknowledgement on first run
and records every injection to a local audit log (see `docs/ARCHITECTURE.md`).

## Out of scope — intentionally

To keep Lotus firmly a *loader* and not an offensive framework, the following
are deliberately **not** implemented and PRs adding them will be declined:

- Process hollowing / `RunPE` / process doppelgänging (these masquerade a whole
  executable rather than load a DLL, and exist primarily to disguise malware).
- Bypasses targeting a specific named security product or anti-cheat.
- Any bundled payload, persistence, credential theft, or network capability.

## Reporting a vulnerability

If you find a defect that could cause Lotus to behave unsafely (e.g. memory
corruption in the PE loader), open a private security advisory on GitHub or
email the maintainer. Please do not file public issues for security defects.
