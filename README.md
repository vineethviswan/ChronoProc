---
goal: "Plan ChronoProc, an offline Linux process-tree and metrics engine with a C++ backend and browser dashboard"
version: "1.0"
date_created: "2026-11-24"
status: "Planned"
tags: [architecture, design, linux, cpp, process-tree, benchmarks]
---

# Introduction

![Status: Planned](https://img.shields.io/badge/status-Planned-blue)

**Status:** Planned. This document describes the intended implementation; the application and its dependencies are not yet provided.

ChronoProc is a planned, offline Linux process-tree and metrics engine with a read-only browser dashboard. The core is a bounded in-memory time-series store that turns `/proc` observations into a consistent sequence of system and process snapshots. It will track process identity across PID reuse, detect exits and starts, preserve process ancestry, and associate CPU, memory, command-line, and state changes with the correct process. This is the difficult part: under thousands of rapidly changing processes, it must remain coherent even when a process disappears or its PID is reused between reads.

C++17 will implement the Linux collectors, delta calculations, process-lifecycle tracking, snapshot store, and HTTP API. The implementation will run a one-second sampler and serve immutable snapshots plus process history over a plain HTTP server bound only to `127.0.0.1:8080`. Vendored cpp-httplib and nlohmann/json provide the HTTP and JSON layers; CMake, GCC or Clang, CTest, and standard Linux/POSIX libraries provide the offline build and test workflow.

The browser dashboard is a thin presentation layer over the ChronoProc engine. Plain HTML, CSS, JavaScript, and the Canvas API will display overview cards, per-core and total CPU usage, memory and swap details, a CPU graph, and a searchable, sortable process table. JavaScript will poll the snapshot API every two seconds, maintain a 60-sample session history, and support pause/resume and live, stale, paused, and disconnected states.

ChronoProc will keep a 60-second rolling store of complete snapshots, so a process's recent state and ancestry can be correlated rather than independently sampled by browser requests. It is intended to handle at least 5,000 live process records per sample and repeated PID/parent transitions. Correctness will be checked with deterministic parser fixtures, lifecycle and PID-reuse tests, a synthetic 5,000-process benchmark, and reference comparisons: aggregate CPU must remain within two percentage points and memory within 64 MiB of Linux tools such as `top` and `free` under matched workloads.

## Proposed architecture

```text
Linux machine
+-------------------------------------------------------------+
| Browser dashboard                                           |
| HTML + CSS + JavaScript                                     |
| Overview cards | CPU history | Searchable process table     |
+-----------------------------+-------------------------------+
                              | HTTP + JSON, polling every 2 sec
                              v
+-------------------------------------------------------------+
| C++17 application, listening on 127.0.0.1                  |
|                                                             |
| HTTP/API layer           ChronoProc snapshot store          |
| cpp-httplib              60 immutable rolling snapshots     |
| nlohmann/json           Lifecycle and process-tree state    |
|                               ^                             |
|                    +----------+----------+                  |
|                    | Background sampler   |                  |
|                    | /proc readers        |                  |
|                    | Delta calculations   |                  |
|                    | PID/start-time identity|                 |
|                    | ancestry transitions |                  |
|                    +----------------------+                  |
+-------------------------------------------------------------+
```

The sampler collects data independently of browser requests. Linux collections are normalized into complete immutable snapshots, and each snapshot is compared with the previous snapshot before publication. Process identity uses PID plus process start time; only the pair may establish that CPU and lifecycle data belong to the same process. The snapshot store retains a bounded 60-second history and synchronizes readers without holding locks during `/proc` collection.

## Suggested project structure

```text
ProcessMonitor/
  CMakeLists.txt
  src/
    main.cpp
    linux/          # /proc readers and metric calculations
    monitoring/     # sampler and snapshot
    server/         # HTTP routes and JSON
  web/
    index.html
    styles.css
    app.js
  tests/
  vendor/
    cpp-httplib/
    nlohmann-json/
  README.md
```

These are planned paths; the application and vendored libraries have not yet been created.

## 1. Requirements & Constraints

### Scope and user-visible behavior

- **REQ-001**: Show total CPU usage, usage for each logical CPU, total and available RAM, estimated used RAM, and used and total swap.
- **REQ-002**: Show a searchable process table containing PID, name, user, state, CPU usage, and resident memory. Support sorting by PID, name, CPU usage, and resident memory.
- **REQ-003**: Show a selected process's command line and other already-collected details when available. Clearly identify unavailable details and a process that has exited.
- **REQ-004**: Display a CPU history graph for the current browser session. Keep the latest 60 successful total-CPU samples in browser memory; do not persist history.
- **REQ-005**: Refresh the browser every two seconds by default. Provide pause and resume controls. The background sampler continues when the browser is paused.
- **REQ-006**: Show the last successful sample time and distinguish live, paused, stale, and disconnected states. Treat a snapshot as stale when it is more than five seconds old.
- **REQ-007**: Keep the application read-only. Process termination, priority changes, privilege escalation, disk and network metrics, CSV export, and configurable intervals are outside the first release.
- **REQ-008**: CPU values that cannot be calculated, including during the first sample, are unavailable rather than zero. Display unavailable values as `N/A`.
- **REQ-009**: Define process CPU usage so 100% represents one fully utilized logical CPU; a multithreaded process can exceed 100%.
- **REQ-010**: Calculate estimated used RAM as total RAM minus available RAM. Show swap as not configured when total swap is zero.
- **REQ-011**: Identify a process instance by the pair of PID and `/proc/<pid>/stat` start time. Never carry CPU, memory, command-line, or ancestry history to a different instance that reused the PID.
- **REQ-012**: Retain the latest 60 complete snapshots in memory and track starts, exits, and parent/child transitions only from consecutive observations of the same process population.
- **REQ-013**: Preserve process ancestry for all readable processes, where parent PID and process identity are available. Mark missing or unreadable ancestry as unavailable rather than inferring a relationship.

### Platform, security, and operational constraints

- **CON-001**: Use C++17, Linux `/proc`, and a browser-based interface. Do not depend on Windows APIs, a GPU, a native desktop GUI, Docker, or external network access.
- **CON-002**: Build and run using locally available tools and vendored source. Do not download dependencies during configuration, build, testing, or runtime.
- **CON-003**: The application must run as an ordinary user. Process information depends on the target machine's `/proc` permissions and configuration.
- **CON-004**: Use a one-second backend sampling interval and a two-second browser polling interval. The fixed default HTTP address is `127.0.0.1:8080`; report a startup error if it cannot be bound.
- **SEC-001**: Bind only to IPv4 loopback. Do not enable cross-origin access. Reject requests with unexpected host headers; accept the configured loopback address and port.
- **SEC-002**: Treat process names, usernames, and command lines as untrusted text. Render them as text, not HTML, and handle invalid UTF-8 safely before JSON serialization.
- **SEC-003**: Do not assume loopback binding alone authenticates local users or prevents all browser-origin attacks. Process data may be sensitive to other local users; do not expose this service as a network-facing or multi-user service.
- **GUD-001**: Keep dependencies minimal, retain their licenses, and record their exact release versions.
- **GUD-002**: Report fatal startup and server errors clearly. Preserve partial snapshots when individual process fields are unreadable, and report a sampling error instead of fabricating system values.

### Tech stack

| Component | Choice | Purpose |
|---|---|---|
| Language | C++17 | Backend and Linux data collection |
| Build | CMake, GCC or Clang, and an available CMake build tool | Offline compilation on the target machine |
| OS interfaces | Linux `/proc`, POSIX threads, user and system configuration APIs | Collect metrics and run the sampler |
| HTTP server | Vendored [cpp-httplib v0.67.0](https://github.com/yhirose/cpp-httplib/releases/tag/v0.67.0) | Serve local static files and the snapshot API |
| JSON | Vendored [nlohmann/json v3.12.0](https://github.com/nlohmann/json/releases/tag/v3.12.0) single header | Serialize snapshots |
| Frontend | HTML, CSS, browser JavaScript, and Canvas | Dashboard, interactions, and CPU graph without a frontend framework |
| Browser | Chrome | Display and manually test the dashboard |
| Tests | CTest and a small C++ test executable | Automated tests without another third-party framework |
| Optional UI test tool | Locally available Playwright | Browser automation where its local setup works; not required for the build |
| Packaging | ZIP or tar archive created before upload | Transfer source, web assets, headers, and license files |

The backend uses plain HTTP only on loopback; TLS, compression, and other optional cpp-httplib integrations are not required. The exact compiler version and availability of required system headers, threading support, and a build tool must be checked on the target machine. Release compatibility is not established until the offline smoke test passes.

### Architecture

The browser requests static assets and polls the latest JSON snapshot from the same local origin. The C++ ChronoProc engine has four responsibilities:

1. **Linux collectors** read system and process data from `/proc`, resolving user information through the operating system where possible.
2. **Sampler and lifecycle tracker** run in a background thread, compare consecutive samples, and create complete immutable snapshots. It treats PID/start-time identity and parent relationships as first-class state.
3. **Snapshot store** retains 60 complete snapshots, synchronizes publication and reads, and exposes a consistent latest view without holding a lock during Linux collection.
4. **HTTP server** serves the page and snapshot using cpp-httplib; nlohmann/json serializes the response.

The frontend draws the graph locally and applies search and sorting to the received snapshot. A selected process is identified by PID and process start time, so PID reuse does not silently select a different process.

### Data and API contract

- **PAT-001**: Serve the dashboard at `/` and its assets from the same origin. Serve the latest snapshot at `GET /api/snapshot`; use JSON and disable caching for that endpoint.
- **PAT-002**: A successful snapshot contains a schema version, sequence number, UTC sample time, system metrics, per-core metrics, and a process array. Values whose units are bytes use integer byte counts; CPU percentages use numeric percentages or null when unavailable.
- **PAT-003**: Each process entry contains PID, process start time, name, user or null, state, CPU percentage or null, resident memory bytes or null, and command line or null. Process start time identifies an instance together with PID; command lines may be truncated for display if the UI clearly indicates truncation.
- **PAT-004**: Before the first successful snapshot, return HTTP 503 with a JSON error. A failed subsequent system sample must not replace the last successful snapshot; log the error so the browser can mark that snapshot stale.
- **PAT-005**: Derive total and per-core CPU utilization from deltas in `/proc/stat`. Count idle and I/O-wait time as idle, and do not double-count guest time already included in user and nice time. Treat missing, reset, or invalid counters as unavailable for that interval.
- **PAT-006**: Derive per-process CPU from user and system tick deltas divided by elapsed monotonic time and the system clock-tick rate. Compare only matching PID/start-time pairs; the first observation, a counter reset, or a nonpositive interval yields an unavailable value.
- **PAT-007**: Use `/proc/meminfo` for RAM and swap; use per-process data and the system page size for resident memory. Missing or inaccessible values remain unavailable. A process disappearing during collection must not fail the whole snapshot.
- **PAT-008**: Do not serve arbitrary filesystem paths. Serve only the expected frontend assets; return appropriate HTTP errors for other paths.

## 2. Implementation Steps

Each phase depends on completion of the preceding phase unless a task explicitly says otherwise. The files listed are planned paths relative to the project root.

### Implementation Phase 1

- **GOAL-001**: Establish a reproducible offline source package and confirm the target can build and run the selected libraries.
- **Completion criterion**: An uploaded archive builds an offline smoke test on the target and serves a local page and JSON response.

| Task | Description | Completed | Date |
|------|-------------|-----------|------|
| TASK-001 | Place the pinned cpp-httplib header and license in `vendor/cpp-httplib/`, and the pinned nlohmann/json single header and license in `vendor/nlohmann-json/`. Record versions and upstream sources in the project documentation. | | |
| TASK-002 | Create `CMakeLists.txt` using local headers, C++17, and the platform thread library. Disable all dependency downloads and optional HTTP library integrations. | | |
| TASK-003 | Prepare an archive containing the project source, web assets, headers, and license files. Upload it and verify an offline smoke test using the target compiler, local browser, and loopback server. Record any missing target prerequisites before continuing. | | |

### Implementation Phase 2

- **GOAL-002**: Collect accurate system and process samples without requiring elevated permissions.
- **Completion criterion**: Automated collector tests pass; a target-machine sample handles missing process data; process identity, CPU data, and ancestry remain correct across PID reuse and process churn.

| Task | Description | Completed | Date |
|------|-------------|-----------|------|
| TASK-004 | Implement system readers and parsing in `src/linux/` for `/proc/stat` and `/proc/meminfo`, including per-core metrics and unavailable values. | | |
| TASK-005 | Implement process enumeration and parsing in `src/linux/`, including process identity, CPU ticks, state, user, resident memory, and command line. Handle process exit, permission failures, and names containing spaces or parentheses. | | |
| TASK-006 | Implement CPU delta calculations and the one-second sampler in `src/monitoring/`. Use monotonic elapsed time, detect process reuse and counter resets, track PID/start-time identity and parent relationships, and publish synchronized complete snapshots. | | |

### Implementation Phase 3

- **GOAL-003**: Serve the dashboard and coherent snapshots locally.
- **Completion criterion**: The server exposes the documented API, serves only its intended assets, handles startup errors, and runs without internet access.

| Task | Description | Completed | Date |
|------|-------------|-----------|------|
| TASK-007 | Implement the loopback HTTP server, asset routing, host validation, JSON serialization, and error responses in `src/server/` and `src/main.cpp`. Do not enable CORS or optional network-facing features. | | |
| TASK-008 | Ensure sampler startup, snapshot synchronization, fatal error reporting, and orderly shutdown are coordinated by `src/main.cpp`. | | |

### Implementation Phase 4

- **GOAL-004**: Deliver the system overview and interactive process dashboard.
- **Completion criterion**: A user can view the required metrics, graph, process table, selection details, search, sorting, and connection status in Chrome.

| Task | Description | Completed | Date |
|------|-------------|-----------|------|
| TASK-009 | Create `web/index.html` and `web/styles.css` for the system cards, graph, table, process detail area, controls, and status messages. | | |
| TASK-010 | Create `web/app.js` to poll the snapshot, render data safely, maintain the bounded CPU history, search and sort, pause and resume, and handle stale, disconnected, and exited-process states. | | |

### Implementation Phase 5

- **GOAL-005**: Verify the application, perform AI-assisted review, and document operation.
- **Completion criterion**: The success criteria and tests in Section 6 pass on the target machine, or any unresolved limitation is explicitly recorded.

| Task | Description | Completed | Date |
|------|-------------|-----------|------|
| TASK-011 | Add and run CTest-backed tests in `tests/` for parsers, calculations, snapshot behavior, and error cases described in Section 6. | | |
| TASK-012 | Perform the manual offline and browser checks in Section 6. Record failures, use AI-assisted review and follow-up prompts to resolve them, and rerun affected checks. | | |
| TASK-013 | Update `README.md` with actual build, launch, troubleshooting, and test instructions; verified prerequisites; data limitations; and third-party notices. Include the tested dependency versions. | | |

### Effort estimate

This is the estimate previously discussed. It includes manual testing and AI prompt/review cycles; it is not a guaranteed duration.

| Activity | Estimate |
|---|---:|
| Architecture, acceptance criteria, and AI prompt refinement | 45 min |
| Offline dependency and build smoke test | 45 min |
| System metrics and CPU calculations | 1 hr 15 min |
| Process collection and edge cases | 1 hr 45 min |
| Snapshot synchronization and HTTP API | 1 hr |
| Dashboard, table, and graph | 1 hr 30 min |
| Automated tests and fixes | 1 hr |
| Manual Linux testing | 1 hr 15 min |
| AI-assisted review and follow-up revisions | 1 hr |
| Documentation and final verification | 30 min |
| **Total** | **10 hr 45 min** |

## 3. Alternatives

- **ALT-001**: Dear ImGui, GLFW, and OpenGL were not selected because the target does not advertise native desktop toolkit or graphics support. Software rendering may exist, but has not been verified.
- **ALT-002**: Boost.Beast and Boost.Asio could serve HTTP, but are larger than necessary for this first version.
- **ALT-003**: WebSockets and server-sent events could push updates, but two-second HTTP polling is simpler for a read-only dashboard.
- **ALT-004**: A frontend framework and charting library would increase the offline dependency and packaging burden; plain browser APIs are sufficient for the initial scope.

## 4. Dependencies

- **DEP-001**: On an internet-connected machine, obtain the pinned release's `httplib.h` and its `LICENSE` from the official cpp-httplib repository.
- **DEP-002**: Obtain the pinned release's `single_include/nlohmann/json.hpp` and `LICENSE.MIT` from the official nlohmann/json repository. Preserve the `nlohmann` include directory under the vendor directory.
- **DEP-003**: Include the exact dependency files, license texts, application sources, frontend assets, and CMake configuration in the upload archive. Record version and source URLs; verify archive contents before uploading.
- **DEP-004**: The target must provide a C++17-capable compiler, CMake, an appropriate build tool, Linux/POSIX development headers, threading support, a readable `/proc`, and a browser that can reach the same loopback interface. Verify these in Phase 1.
- **DEP-005**: CTest is provided with CMake. No Google Test, JavaScript package manager, external CDN, or runtime download is required.

### Third-party licenses

| Library | License | Distribution requirement |
|---|---|---|
| cpp-httplib v0.67.0 | MIT | Include its copyright notice and full license text with copies or substantial portions of the library. |
| nlohmann/json v3.12.0 | MIT | Include its copyright notice and full license text with copies or substantial portions of the library. |

Keep the original license files from the exact pinned releases in their vendor directories, and list both libraries and their versions in the project documentation. Verify the notices when preparing the distribution. The project owner's own license is a separate decision and is not specified by this plan.

## 5. Files

These are planned files and directories, not a claim that implementation already exists.

- **FILE-001**: `CMakeLists.txt` - offline C++17 build, thread support, and CTest registration.
- **FILE-002**: `src/main.cpp` - application startup, shutdown, and error reporting.
- **FILE-003**: `src/linux/` - Linux system and process readers and parsers.
- **FILE-004**: `src/monitoring/` - metric calculations, sampler, snapshot data, and synchronization.
- **FILE-005**: `src/server/` - local HTTP routes and JSON serialization.
- **FILE-006**: `web/index.html`, `web/styles.css`, and `web/app.js` - browser dashboard and interaction.
- **FILE-007**: `tests/` - automated C++ tests and test fixtures.
- **FILE-008**: `vendor/cpp-httplib/` and `vendor/nlohmann-json/` - pinned headers and their original license texts.
- **FILE-009**: `README.md` - plan initially; verified usage, limitations, and third-party notices after implementation.

## 6. Testing

### Automated testing

- **TEST-001**: Test system metric parsing with representative, missing, and malformed `/proc/stat` and `/proc/meminfo` input. Cover zero swap and unavailable memory fields.
- **TEST-002**: Test total and per-core CPU deltas, first samples, zero or reset counters, and guest and I/O-wait accounting.
- **TEST-003**: Test process parsing with names containing spaces and parentheses, missing fields, inaccessible data, and process disappearance.
- **TEST-004**: Test process CPU calculations with first samples, multicore usage above 100%, PID reuse, counter reset, and nonpositive elapsed time.
- **TEST-005**: Test that snapshots remain coherent across concurrent publication and reads, and that failed samples do not overwrite a successful snapshot.
- **TEST-006**: Test API response shape, unavailable/null values, initial HTTP 503, asset restrictions, invalid hosts, and safe serialization of invalid text.
- **TEST-013**: Replay deterministic synthetic process populations containing at least 5,000 records, rapid PID reuse, process exits and starts, parent changes, and disappearing entries. Assert that no metric or lineage is transferred to a different PID/start-time instance.
- **TEST-014**: Benchmark snapshot generation and history publication with 5,000 synthetic process records at a one-second cadence. Record collection, normalization, store publication, and JSON serialization time; a sample generation cycle must fit within the one-second interval on the target.
- **TEST-015**: Compare 30 matched aggregate CPU and memory observations against `top -b -n2 -d1` and `free -b`. Aggregate CPU must differ by no more than two percentage points and memory by no more than 64 MiB; record the reference tool versions and target load.

### Manual testing on the target

- **TEST-007**: Extract the uploaded archive and build with network access unavailable. Confirm no step attempts to download dependencies.
- **TEST-008**: Open the dashboard in Chrome; verify refresh, CPU history, pause/resume, search, each sorting option, process selection, and unavailable values.
- **TEST-009**: Compare selected CPU, memory, and process values against available Linux system tools or `/proc`, allowing for different sample timing. Verify process CPU can exceed 100% for a suitable multithreaded workload if one is available.
- **TEST-010**: Start and stop a short-lived process while viewing the table. Confirm the application stays responsive and selection does not transfer to a reused PID.
- **TEST-011**: Stop the backend or interrupt collection and confirm the browser shows a disconnected or stale state. Verify an occupied port and an unreadable critical system source produce visible errors.
- **TEST-012**: Confirm the server listens only on `127.0.0.1`, is accessible from the target browser, and rejects unexpected host headers. Inspect the package for both license texts.

### Success criteria

1. The source archive builds and runs offline on the target without elevated privileges or downloaded dependencies.
2. The dashboard and API implement REQ-001 through REQ-010 and the documented data contract.
3. Automated tests pass, and manual tests TEST-007 through TEST-012 are completed with results recorded.
4. Missing permissions, exited processes, invalid data, and server failures are surfaced without crashes or fabricated readings.
5. Third-party licenses and verified build, run, test, and troubleshooting instructions are included.
6. The lifecycle tests TEST-013 through TEST-015 pass: no metric or lineage is transferred across process instances, 5,000-process samples stay within one second, aggregate CPU stays within two percentage points of `top`, and memory stays within 64 MiB of `free`.

## 7. Risks & Assumptions

- **RISK-001**: The available compiler or system headers may not support the pinned library releases; the Phase 1 smoke test is the decision gate, not a compatibility guarantee.
- **RISK-002**: `/proc` permissions, containerization, or host configuration may limit process visibility or change which system is observed.
- **RISK-003**: Process names and command lines may be sensitive or malformed. Loopback-only access limits exposure but does not authenticate other local users.
- **RISK-004**: The screenshot does not establish that the browser and backend share the same loopback network namespace; verify this before implementation.
- **RISK-005**: A process count of 5,000 or more may increase collection time, ancestry memory, and JSON response size. Validate the benchmark, bound history storage, and reduce work before HTTP publication if the one-second cadence is missed.
- **RISK-006**: The estimate may change if offline dependencies, browser access, AI-generated code, or review iterations need additional work.
- **ASSUMPTION-001**: A source archive can be uploaded to the Linux machine, and the user may run a local executable and open a browser page.
- **ASSUMPTION-002**: Default port 8080 is available; if not, the initial implementation reports the conflict rather than silently choosing another port.
- **ASSUMPTION-003**: Historical graphs are limited to the currently open browser session; no database or persistent storage is required.

## 8. Related Specifications / Further Reading

- [Linux proc filesystem documentation](https://man7.org/linux/man-pages/man5/proc.5.html)
- [Linux process statistics documentation](https://man7.org/linux/man-pages/man5/proc_pid_stat.5.html)
- [cpp-httplib repository](https://github.com/yhirose/cpp-httplib)
- [nlohmann/json repository](https://github.com/nlohmann/json)
- [CMake documentation](https://cmake.org/documentation/)
