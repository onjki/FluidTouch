# FluidTouch OTA recovery and crash diagnostics

This change targets the existing two-slot firmware. It leaves the partition
table, pin map and prebuilt P4 SDK configuration alone. It does not install
a bootloader or enable secure boot. Test on a bench with motion disabled.

## First installation

For the 10.1-inch P4 with v1.3 silicon use the pre-rev3 target.

    python -m platformio run -e elecrow-crowpanel-101-p4

Keep a verified USB recovery set for this exact board, including bootloader,
partition table and application. Verify that the running bootloader and build
both support ESP-IDF app rollback. A dual-slot partition table alone is not
proof. An application upload cannot replace a bootloader without rollback
support. Use the matching rollback-enabled bootloader over USB if necessary.
Do not change the P4 SDK defaults just to turn on a flag.

The old updater cannot check a board tag. Independently verify the first
build and use its application firmware.bin only. A first fallback to old
firmware restores the old updater and has no new history viewer. Subsequent
web uploads require a tagged image built with these changes. Older untagged
images require deliberate USB recovery. Never use a merged or factory image
on the OTA page. Keep panel power stable during update and confirmation.

## Checks and limits

- The build embeds a versioned target string for the exact panel family,
  including P4 revision class. The active build defines the expected panel.
  Panel size and PCB revision cannot be probed automatically. The P4
  pre-rev3 and r3 builds must match the physical chip revision.
- The authenticated endpoint uses the existing web password policy. An empty
  password still means open access. Use a trusted network and set a password.
- One application is buffered in PSRAM, bounded by inactive slot capacity.
  An allocation failure rejects the update before flash writes.
- The server checks image format, segment lengths, chip ID, revision range,
  first-segment target marker and appended SHA-256 before beginning OTA.
  This catches corruption and accidental mismatches. It does not authenticate
  the publisher. Signed or padded images with extra trailers are unsupported.
- Run, Jog and Hold block updates. The active slot stays selected until IDF
  accepts the image and the final machine state check passes.
- With bootloader rollback enabled, a trial must initialize display and touch,
  read a touch product ID, flush a frame, and sustain at least 100 UI loop
  passes over 30 seconds with no gap over two seconds. Confirmation needs
  neither Wi-Fi nor a machine connection. The page reports a snapshot.
  Refresh it after startup. A pending trial blocks additional web updates.
- A detected initialization failure requests immediate rollback. A reset
  before confirmation lets the bootloader select a previous bootable slot.
  A 90-second timer from health initialization restarts an unresponsive
  trial if the timer task can run. Earlier hard hangs can require a manual
  reset. If no bootable fallback exists, USB recovery may be required.
  Crashes after confirmation are recorded and do not trigger rollback.
- /logs/history and the history diagnostic command report eight recent
  crash-class resets, explicit trial failures and detected slot fallbacks.
  History is a bounded NVS blob in ft_health. Clearing the live log leaves
  it intact. Events show sequence, recorder version, Git revision, slot and
  seconds into the recording boot. Boot-time resets refer to the prior run.
  The recorder may be the recovered image. No wall-clock time, stack dump,
  or pre-crash uptime is inferred. A trial that fails before writing its
  journal can leave no fallback entry. NVS failures appear in the live log.

## Bench acceptance

1. Back up settings and known-good firmware. Disconnect the panel from
   machine motion. Check the target, available slot and boot status on /update.
2. Test an empty file, a damaged copy, and a valid image for another target.
   Verify refusal without a reboot or slot change.
3. Install a known-good new build. Observe the testing state and then
   Trial confirmed in the panel log or on the refreshed update page.
4. With a known-good, confirmed fallback already installed, install another
   known-good build on the bench. Once the new image starts and before it
   confirms, use the panel reset button. Never interrupt flash writing.
   Verify the prior build boots and inspect /logs/history.
5. Test the next healthy update, reboot after confirmation, and verify
   persistence of the history and normal touch, UART and Wi-Fi operation.

Host tests from repository root, with an available C++17 compiler:

    c++ -std=c++17 -Iinclude tests/ota/policy.cpp -o policy
    ./policy

Optional argument: path to an old untagged pre-rev3 P4 application.
The host fixture modifies bytes in memory only. It tests structural policy,
clock wrap and history indexing. It does not execute an ESP32 bootloader.
