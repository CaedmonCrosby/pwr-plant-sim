# Building the Native macOS Version (Cloud Mac Guide)

Unreal Engine 5.8 cannot cross-compile a native macOS `.app` from Windows — Apple's Xcode, Metal shader compiler, and `codesign` require macOS. Because UE 5.8 (~35 GB) exceeds free GitHub-hosted runner disk space, the fastest way to publish the Mac build is running our 1-command script on a cloud Mac (or any Apple Silicon Mac with UE 5.8).

Everything in the C++ codebase (`PWRControlRoom`), Metal RHI config (`DefaultEngine.ini`), cross-play multiplayer relay, and macOS auto-updater (`Play-PWRSim.command`) is **already macOS-ready**.

## Option 1: Rent a Cloud Apple Silicon Mac (~$1–$3 total)

Good providers with hourly Apple Silicon Macs (M1/M2/M4):
- **Scaleway Apple Silicon** (Mac mini M2 / M4, billed per hour after 24h minimum, ~$3–$4)
- **MacStadium Orka / MacinCloud** (dedicated pay-as-you-go Mac)
- **AWS EC2 `mac2-m2.metal`**

Once connected to the Mac (VNC or SSH):

1. Install **Xcode** (from App Store) and **Unreal Engine 5.8** (via Epic Games Launcher -> `/Users/Shared/Epic Games/UE_5.8`).
2. Clone the repo and run the 1-command publisher:

```bash
git clone https://github.com/CaedmonCrosby/pwr-plant-sim.git
cd pwr-plant-sim
GITHUB_TOKEN=<your_github_token> ./tools/publish-macos.sh
```

What `./tools/publish-macos.sh` automatically does:
1. Runs `RunUAT.sh BuildCookRun -platform=Mac -clientconfig=Development -cook -allmaps -build -stage -pak -archive`.
2. Ad-hoc signs `PWRControlRoom.app` for Apple Silicon.
3. Creates `PWRSim-macOS.dmg` (drag-to-Applications installer) and `PWRSim-macOS-App.zip` (for auto-updates).
4. Uploads both + `Play-PWRSim.command` to the `standalone-latest` GitHub Release and merges the `macos` block into `standalone-manifest.json` (preserving Windows packages).
5. The **Download for macOS** button on the download website automatically lights up!

## Option 2: Self-Hosted Mac Runner (Automatic CI)

Register any Apple Silicon Mac with UE 5.8 as a GitHub Actions self-hosted runner (labels `self-hosted, macOS, ARM64`), then click **Actions -> Build & Publish macOS Standalone -> Run workflow** whenever you want a new Mac release.
