# Automatic reports

A small anonymized report that Cherimoya sends by itself when a game crashes or doesn't start, the graphics driver fails, or Cherimoya can't recover from a failed memory request. It is off until the player says yes. The Ctrl+F12 report is something else: see [bug-bundle.md](bug-bundle.md).

## What is reported

| What happened | How Cherimoya knows | Windows | Linux | macOS |
|---|---|---|---|---|
| Crash | The crash handler | Yes | Yes, with glibc | No |
| The graphics driver lost the device | `Device::ReportLoss` | Yes | Yes | Yes |
| Memory request failed | An uncaught `std::bad_alloc` or `vk::Exception` about memory | Yes | Yes, with glibc | No |
| The game didn't start, also because of an exception (`System::TryLoad`) | `MainWindow::LoadROM` | Yes | Yes | Yes |

On Windows `std::set_terminate` applies only to the calling thread, so Cherimoya installs its terminate handler where it names a thread. A vectored exception handler records whether the exception being thrown is `std::bad_alloc` (from its throw info, or for a bare `throw;` from the exception currently handled) and the single frame that called `RaiseException`; the terminate and abort handlers mark out of memory only while that throw is still being dispatched on the thread (`CrashRecord::NoteTerminatingException`). A `std::bad_alloc` that ends a Cherimoya thread is therefore recorded as out of memory, including on unnamed threads; a `std::bad_alloc` that is caught and recovered from, or a later terminate or crash after it, leaves no mark. A thread Cherimoya did not create can keep its own terminate handler, so its `std::bad_alloc` can stay a plain crash.

A lost device has the code `queries_missing` when no driver call returned the loss: the GPU passed the work that writes occlusion queries, but their results were still missing 1 s later (`SamplesQueryBank::Sync`).

A submit that the driver refuses ends Lichii through `Device::ReportRefusedSubmit`. Its code is the name of the `VkResult` in lower case, such as `vk_error_unknown`. It counts as out of memory when that is the reason, and as a crash otherwise.

A missing key and a bad game file are not reported. Freezes are only measured for now: see [Freezes](#freezes).

Players who said yes before reports had these see a notice once, `AutomaticReportsNotice` or the same text on the card. It waits while a game runs. Until they close it, `BugReports::Sendable` leaves the numbers out (`automatic_reports_numbers_told`).

Only published builds report (`BugReports::CanReportAutomatically`): the addresses of another build can't be read.

### Memory and graphics numbers

A report has these when they are known (`Common::MemoryNumbers`):

- **PC memory, RAM and page file together:** the limit, what is left, and what Cherimoya uses, with the game's memory. On macOS it is only RAM, because macOS makes swap as it needs it.
- **Guest memory committed:** the part of what Cherimoya uses that is the game's memory, committed in its shared section on Windows and its blocks in use on Linux. Not known on macOS, where guest memory has no shared section.
- **Graphics memory:** what is used and what Cherimoya may use, as the renderer last read them from the driver. Not known without `VK_EXT_memory_budget`.
- **The refused request:** its size, and whether it was PC or graphics memory. On an integrated graphics chip it counts as PC memory. The size of an ordinary `new` or `malloc` that failed isn't known. The report viewer and sent list name the type of memory only when exactly one type of refusal was recorded.
- **Graphics that don't start:** the name of the `VkResult` and the number of graphics cards.

A crash reads them while it writes its record. A failed start gives its memory back before it is reported, so `NoteRefused` keeps the numbers of the moment of the refusal. When Windows refuses the game's own memory, the size stays for a later crash in the same game.

## How it goes

1. `Common::CrashRecord` keeps one line about the session in memory: the report without its failure, plus the game file for recovery. This happens whenever a game loads or runs, even when automatic reports are off, so that the next start can offer recovery. The game file stays on this PC and is never put in a report.
2. A failing process writes that line and the failure to `bug-reports/crashes/crash-<process>.txt`. It allocates nothing and takes no lock of Cherimoya's. On Linux it is written from a signal handler, which is installed at every start and before the CPU backends install theirs, on Windows by `Common::Windows::InstallCrashHandler`.
3. The next start turns each record into a card (`BugReports::ReadCrashRecord`), one at a time. With automatic reports on, the card gives the player 8 seconds to stop the report; if Cherimoya closes before that, the record stays for the next start. The card always offers **Launch in safe mode** and, when no game is running, **Reset game settings**, even when automatic reports are off or automatic reporting is unavailable.
4. With automatic reports on and the time not stopped, the record is deleted and the report goes through the queue that also sends Ctrl+F12 reports to `POST /v1/auto-reports` ([UPLOAD-API.md](../../tools/bug-reports-server/UPLOAD-API.md)). When the first try fails, the card says that the report is saved for later. The queue goes on trying, also at the next start. With automatic reports off, the record is deleted when its recovery card is shown.

A failed launch leaves no record: its recovery card appears when the player closes the error message, and with automatic reports on it gives the same 8 seconds to stop the report. If Cherimoya closes within the 8 seconds, it isn't reported. The card offers safe mode and, because no game is running, Reset game settings.

The same failure in the same build and game is sent once a day. Deleting its report allows it again. A no in Settings stops automatic sending and drops what is still waiting, but keeps local crash records and recovery cards; they are removed when shown or acted on.

## Keeping it anonymous

`src/frontend_common/automatic_report.cpp` builds the report from a fixed list of fields, and the server refuses any other.

- Never add a field or a setting that holds text a player, a folder or another program could have written. Names of modules, threads and Linux systems come from fixed lists. Anything else becomes `other`.
- There is no ID of the player or the install. Each report has a new random key, and a date without a time.
- The PC's memory size is rounded to the sizes PCs are sold with, the limit with the page file to 1 GiB and the available graphics memory to 128 MiB. These can stay the same on a PC, so exact ones would tell its reports from others.
- A new field also needs [bug-report-privacy.md](bug-report-privacy.md), the question in `src/lichii/automatic_reports_dialog.cpp` and `tools/bug-reports-server/automatic.go`.

The `[privacy]` tests put a fake name in every setting that holds text and in every fact about the PC, and fail if it is in a report.

## Freezes

`Core::Nx2Debug::FreezeWatch` (`src/core/debugger/nx2_freeze_watch.cpp`) notices a game that stops. **Nothing about a freeze is sent.** The watch only writes to the log what it would have reported, so that the logs of nightlies show how often it is wrong. It runs in nightlies and test builds, not in stable ones (`BugReports::WatchesForFreezes`).

A thread reads the counters of `Common::Nx2Activity` once a second, without any lock of the emulator's.

| Kind | Nothing moves | Something moves |
|---|---|---|
| `freeze`: no new frame from the game | 20 s | 120 s |
| `no_first_frame`: none since the last loading step | 60 s | 180 s |
| `ui_freeze`: Cherimoya's window doesn't react | 15 s | |

What can move: guest cores that run the game's code, bytes the game reads, GPU ticks and GPU commands.

These start the wait again:

- A step of the loading screen, a finished pipeline, or one that builds for less than 5 minutes.
- A pause, a full-screen applet that waits for the player, a frame capture, or a hidden window.
- A game that the GDB stub holds at its start until a debugger lets it run. The loading screen says so.
- A reading that comes over 6 s late, since the PC slept.

The log lines start with `Freeze check:`

- `would report` says what stopped and for how long, what still moved and what the driver was asked for. The stacks of all threads follow, twice in 5 s. A stack that is the same both times belongs to a thread that is stuck. The stacks come at most twice in a session.
- `then it went on by itself` after it means that the report would have been wrong.
- `then the game was paused or closed` after it means that the player gave up.
- `then it went on` alone is a wait of over 5 s that was not long enough. These show how much room the limits leave.

The player sees a card once in a session: the game looks stuck, with a button for the Ctrl+F12 report and **Launch in safe mode**. It is replaced when the game goes on.

Not told apart yet: a debugger that stops the game later, and a game that shows a still picture without presenting it again. Android has no watch.

## Safe mode recovery

**Launch in safe mode** in a game's context menu starts the game without mods, per-game overrides, custom shaders and GPU layer settings. It does not save those temporary changes: per-game configuration is not loaded or written, the global configuration is not written while safe mode is active, mods/cheats and LayeredFS are skipped, post-processing is cleared for the session and implicit Vulkan layers are disabled through a process-local `VK_LOADER_LAYERS_DISABLE` token. Official updates and DLC still load. The temporary state is restored when emulation stops or the launch fails.

**Reset game settings** removes the game's `custom/<title>.ini` (or the file-named configuration for homebrew) after confirmation, returning it to global settings.

## Trying it

Configure with `-DLICHII_BUG_REPORT_URL=http://127.0.0.1:8770 -DLICHII_BUILD_TAG=build-999` and run `tools/bug-reports-server`. `build/bin/crash_helper <folder> segv` crashes on purpose and leaves its record in the folder.
