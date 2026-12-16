# 0032. Testing macOS and iOS without a Mac

Status: Accepted, 2026-12-16 (owner request: free Apple testing that misses nothing).

## Context

nacar targets macOS and iOS (ADR 0004), but development happens on Linux and
the project owns no Mac. Every Apple build and test must still run on real
Apple software, and the route must cost nothing today.

The options found:

- **A macOS virtual machine on Linux** (OSX-KVM, Docker-OSX, quickemu,
  sickcodes images). The macOS licence allows macOS in a virtual machine only
  on an Apple-branded computer that already runs macOS, two copies at most
  (macOS software licence agreement, section 2B(iii)). The Xcode and Apple
  SDKs agreement limits Xcode to Apple-branded products. On Linux these
  machines run the Intel build of macOS only, and without Metal unless a
  supported AMD graphics card is passed through, so the iOS simulator and the
  GPU renderer cannot run in them.
- **Darling**, a macOS translation layer for Linux. It runs command-line
  programs only, with no Metal, no Xcode and no simulator.
- **GitHub-hosted macOS runners.** They are free for public repositories:
  `macos-15` and `macos-26` (arm64, 3 M1 cores, 7 GB) and `macos-15-intel`
  and `macos-26-intel` (x86_64, 4 cores, 14 GB), each with Xcode 26 and the
  iOS simulator runtimes. The runners are virtual machines with a paravirtual
  GPU and no nested virtualization. `.github/workflows/platforms.yml` already builds and tests
  `macos-debug` and `macos-release` on both architectures, runs the
  `ios-simulator-debug` tests in an iOS 26 simulator and builds the iOS device
  preset.
- **A rented Mac** (Scaleway Mac mini M4 or AWS EC2 Mac, each billed for 24
  hours at least). It is the only route with a physical GPU and display, but
  it is not free.
- **Firebase Test Lab**, which runs XCTest bundles on physical iPhones, five
  runs a day at no cost. It needs a Firebase project and signed test bundles.

The GPU of each hosted runner and of the iOS simulator was measured on
2026-12-16 with `apple-probe.yml` (runs 49862862496 and 49862871475), by
asking `MTLCreateSystemDefaultDevice()` which `MTLGPUFamily` values it
supports:

| Host | Metal device | Families reported |
|---|---|---|
| `macos-26` (arm64, macOS 26.7, Xcode 26.6) | Apple Paravirtual device | Apple3, Apple4, Mac1, Mac2, Common2, Common3; not Apple7 |
| `macos-15-intel` (x86_64, macOS 15.8, Xcode 26.3) | Apple Paravirtual device | Mac1, Common2 |
| iOS 26.5 and 26.2 simulators on both hosts | Apple iOS simulator GPU | none of the above |

SDL_GPU's Metal backend (ADR 0009) creates a device on macOS only with
`MTLGPUFamilyMac2`, unless the application opts in to Mac1, and on iOS only
with `MTLGPUFamilyApple3` (`src/gpu/metal/SDL_gpu_metal.m`, SDL 3). SDL
documents that the iOS simulator is not supported (libsdl-org/SDL #11692;
the opt-in request is #16930).

## Decision

- Apple builds and tests run only on Apple hardware: GitHub's hosted macOS
  runners now, a rented Mac when one is needed. A macOS virtual machine on
  non-Apple hardware is never used, by people or agents.
- The CI jobs in `.github/workflows/platforms.yml` are the gate for macOS and
  the iOS simulator on every pull request.
- `.github/workflows/apple-probe.yml` gives an on-demand Mac for anything CI
  does not cover. A user with write access dispatches it with a runner
  (`macos-15`, `macos-26`, `macos-15-intel` or `macos-26-intel`) and a bash
  script. The script
  runs from the repository root with Xcode 26 selected and Conan on the path,
  and the job uploads the output and every file written to `$PROBE_OUT`. With
  `tmate` set, the job also opens an SSH session that accepts only the public
  SSH keys of the user who dispatched it (`mxschmitt/action-tmate`, MIT,
  `limit-access-to-actor`). The session stays open until that user exits it or
  the job's 180-minute limit ends it. The workflow reads the repository only,
  holds no secrets and does not persist the checkout credentials.
- `.github/workflows/rerun-unassigned.yml` re-runs a CI run whose only failed
  jobs were never acquired by a hosted runner, which happens on the arm64
  macOS runners when GitHub is short of capacity.
- GPU tests run in CI on the arm64 macOS runners, where SDL_GPU creates a
  Metal device, and they must fail there when no device is created. On
  `macos-15-intel` and in the iOS simulator no SDL_GPU device exists, so those
  jobs test the CPU renderer only. nacar does not opt in to Mac1 to make the
  Intel runner pass.
- The GPU path on iOS is verified on a physical iPhone, through Firebase Test
  Lab, once nacar has an iOS renderer to ship. The owner creates the Firebase
  project and the Apple signing identity.
- Measurements that need a physical GPU or display, such as the F1 budgets in
  proposal §22, wait for a rented Mac. The owner opens that account and pays
  for it.

## Consequences

- Every Apple failure can be reproduced on the same image CI uses, by script or
  by hand over SSH, at no cost.
- The macOS and iOS simulator results come from virtual machines. Frame times
  and memory use measured there are not the budgets of proposal §22, and no
  document may present them as such.
- The tmate session goes through tmate's public relay. Nothing on the runner is
  secret, so the relay sees only the build.
- GitHub dispatches a workflow only once it is registered: from the default
  branch, or after a push run on another branch. A push that edits
  `apple-probe.yml` runs its self-check on `macos-15`, which registers it, and
  `gh workflow run <workflow id> --ref <branch>` then dispatches it on that
  branch.

## Alternatives

- **OSX-KVM, Docker-OSX or quickemu on the Linux machine.** Rejected: the macOS
  licence forbids it on non-Apple hardware, it has no Metal for the simulator
  or the renderer, and Docker is not allowed on the development machine.
- **Darling.** Rejected: no Xcode, no simulator and no Metal.
- **Larger GitHub runners** (`macos-15-xlarge` and others). Rejected for now:
  they need a GitHub Team or Enterprise Cloud plan and are billed per minute.
- **A rented Mac now.** Deferred: it costs money, and the hosted runners cover
  every check until the §22 measurements.

## Sources

- Apple software licence agreements, macOS (section 2B(iii)) and Xcode and
  Apple SDKs: https://www.apple.com/legal/sla/
- GitHub-hosted runners, macOS labels and limits:
  https://docs.github.com/en/actions/reference/runners/github-hosted-runners
- Runner images and their labels: https://github.com/actions/runner-images
- action-tmate: https://github.com/mxschmitt/action-tmate
- SDL 3 GPU requirements and the iOS simulator:
  https://github.com/libsdl-org/SDL/issues/11692 and
  https://github.com/libsdl-org/SDL/issues/16930
- Firebase Test Lab for iOS:
  https://firebase.google.com/docs/test-lab/ios/run-xctest and
  https://firebase.google.com/docs/test-lab/usage-quotas-pricing
- Darling: https://www.darlinghq.org/
- OSX-KVM: https://github.com/kholia/OSX-KVM
