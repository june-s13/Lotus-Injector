# Injection methods

Every method here loads a DLL into a **running** process using documented Win32
/ NT calls and the privileges the operator already holds. None of them exploits
a vulnerability to gain that access. This document explains how each works, what
access it needs, its trade-offs, and roughly what it looks like to a defender —
the reason a detection engineer would want to generate each one.

A recurring constraint: **the injector and the target must share an
architecture** (x64↔x64 or x86↔x86). Lotus checks this before doing any work.

---

## 1. CreateRemoteThread → LoadLibraryW  (`create-remote-thread`)

The canonical technique, and the only one the original Lotus had.

1. `VirtualAllocEx` a buffer in the target and `WriteProcessMemory` the DLL path.
2. `CreateRemoteThread` with the start routine set to `kernel32!LoadLibraryW` and
   the path buffer as its argument.
3. The OS loader runs `DllMain`; the thread's exit code carries the `HMODULE`.

*Why `LoadLibraryW`'s address works across processes:* kernel32 is mapped at the
same base in every process of a session, so the pointer resolved locally is valid
in the target.

**Access:** `PROCESS_CREATE_THREAD | VM_OPERATION | VM_WRITE | VM_READ | QUERY_INFORMATION`.
**Pros:** simple, reliable, the module is a normal loaded library.
**Cons / detection:** the loudest option — a brand-new thread whose start address
is `LoadLibraryW`, plus a remote allocation and write, is the textbook signature
every EDR watches for.

---

## 2. NtCreateThreadEx → LoadLibraryW  (`nt-create-thread-ex`)

Identical in spirit, but the thread is created with `ntdll!NtCreateThreadEx`
(resolved dynamically) instead of `CreateRemoteThread`.

**Why it exists:** `CreateRemoteThread` is a thin kernel32 wrapper over this NT
call. Products that only instrument the kernel32 layer miss it. A good example of
"same effect, different syscall path," which is exactly what detection engineers
want to compare.
**Cons / detection:** still creates a remote thread and still calls
`LoadLibraryW`; thread-creation and image-load kernel callbacks still fire.

---

## 3. QueueUserAPC  (`queue-user-apc`)

Instead of creating a thread, enqueue work onto existing ones.

1. Write the DLL path into the target.
2. For every thread in the target, `QueueUserAPC(LoadLibraryW, thread, path)`.
3. An APC runs when its thread next enters an **alertable** wait (`SleepEx`,
   `WaitForSingleObjectEx`, `GetMessage`, …).

Lotus queues to all threads to maximise the chance one is alertable, then polls
the module list to confirm the DLL actually loaded.

**Access:** standard, plus `THREAD_SET_CONTEXT` per thread.
**Pros:** no new thread; quieter than methods 1–2.
**Cons / detection:** opportunistic — a target whose threads never wait
alertably may never run the APC. The "early-bird" variant (queueing onto a
process you created suspended, before it runs) is the classic reliable form;
Lotus targets already-running processes, so it depends on their behaviour.

---

## 4. SetWindowsHookEx  (`set-windows-hook`)

Let the OS do the mapping.

1. `LoadLibrary` the DLL in the *injector* to get its module handle and an
   exported hook procedure (`LotusHookProc`).
2. Find a GUI thread of the target (`EnumWindows` → `GetWindowThreadProcessId`).
3. `SetWindowsHookExW(WH_GETMESSAGE, proc, module, threadId)`; post a message so
   the hook fires. Windows maps the DLL into the target to call the hook.

**Requires:** the target must own a window (have a message queue), and the DLL
must export a hook procedure.
**Pros:** no remote thread, no `WriteProcessMemory`; the OS performs the load.
**Cons / detection:** only works for GUI processes; the DLL stays mapped **only
while the hook lives** — Lotus keeps the hook for its own lifetime, so closing
Lotus unmaps it from the target.

---

## 5. Thread Hijacking  (`thread-hijack`)

Borrow a thread instead of making one.

1. Pick a thread; `SuspendThread`; `GetThreadContext`.
2. Write a small stub that saves all registers + flags, calls
   `LoadLibraryW(path)`, restores state, and jumps back to the original
   instruction pointer via an RIP-relative indirect jump (so nothing is
   clobbered).
3. Point the thread's `Rip`/`Eip` at the stub with `SetThreadContext`; `ResumeThread`.

The stub is hand-assembled for both x64 (align the stack, reserve shadow space)
and x86. The victim thread takes a brief detour and continues unaware.

**Access:** standard, plus `THREAD_SUSPEND_RESUME | GET_CONTEXT | SET_CONTEXT`.
**Pros:** no new thread created.
**Cons / detection:** manipulating another thread's context is itself suspicious;
hijacking a thread that's blocked deep in a syscall can be unreliable (retrying
tends to pick a livelier thread).

---

## 6. Manual Mapping  (`manual-map`)

Be the loader. No `LoadLibrary`, so the module never appears in the target's
module list.

1. Parse the PE (`pe::PeImage`).
2. `VirtualAllocEx` `SizeOfImage` (preferring the DLL's preferred base), and write
   headers + sections laid out at their RVAs.
3. Write a small **loader stub** plus a parameter block into the target and run
   it on a remote thread. Inside the target the stub:
   - applies base relocations,
   - resolves imports via `LoadLibraryA`/`GetProcAddress` (pointers passed in),
   - runs TLS callbacks,
   - calls `DllMain`.
4. Optionally erase the PE header afterwards.

The stub is copied code: compiled with optimizations/`/GS` off, no CRT, no
globals or string literals — everything reaches the outside world through the
parameter block.

**Pros:** no loader module entry; the image is private memory, not a file
mapping — the point of the technique for research.
**Cons / detection:** executable private memory with PE-shaped contents and no
backing file is itself a strong hunting signal; no OS loader bookkeeping means
some things (module-based `GetModuleHandle`, SEH on older setups) need care.

---

## 7. Reflective DLL Injection  (`reflective`)

Push the loader *into the DLL*. The DLL exports a `ReflectiveLoader`; Lotus
writes the raw file into the target and starts a thread at that export's file
offset. The loader, running from the raw buffer, maps the image from within —
locating `kernel32` through the PEB, resolving the handful of functions it needs,
then doing the same relocation/import/TLS/`DllMain` work as manual mapping.

Lotus's bundled `lotus_demo.dll` ships a complete reflective loader
(`payloads/demo_dll/ReflectiveLoader.cpp`) you can read and reuse.

**Pros:** self-contained — the capability travels with the DLL, so the injector
stays tiny.
**Cons / detection:** requires a specially-built DLL; like manual mapping, the
result is unbacked executable memory.

---

## Choosing one

- **Learning / baseline telemetry:** CreateRemoteThread, then NtCreateThreadEx.
- **GUI target, minimal footprint:** SetWindowsHookEx.
- **No new thread:** QueueUserAPC or Thread Hijacking.
- **No module entry / studying stealthy loaders:** Manual Mapping or Reflective.

If a method reports success but the DLL doesn't behave, check architecture match,
the DLL's own dependencies, and (for APC/hook) whether the target is actually
pumping messages or waiting alertably.
