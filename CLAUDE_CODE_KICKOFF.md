# CLAUDE_CODE_KICKOFF.md

Your launch pad. Part A is what you run on your laptop. Part B and Part C are prompts you paste into Claude Code. Do them in order. Do not skip ahead of a phase.

You already flashed CrossPoint 1.4.1 once, so the USB drivers and the toolchain are mostly in place. This just builds your own copy from source.

---

## Part A, one-time laptop setup (you do this)

1. Install the tools if you do not have them:
   - VS Code.
   - The PlatformIO IDE extension inside VS Code.
   - Git.

2. Fork CrossPoint to your own GitHub account. On the repo page for `crosspoint-reader/crosspoint-reader`, click Fork.

3. Clone your fork and make the working branch. Replace `YOUR_USERNAME`.

   ```bash
   git clone https://github.com/YOUR_USERNAME/crosspoint-reader.git
   cd crosspoint-reader
   git checkout -b feature/prayer
   ```

4. Copy these three documents into the root of the cloned folder:
   - `CLAUDE.md`
   - `PRAYER_FEATURE_SPEC.md`
   - `CLAUDE_CODE_KICKOFF.md`

   Then commit them:

   ```bash
   git add CLAUDE.md PRAYER_FEATURE_SPEC.md CLAUDE_CODE_KICKOFF.md
   git commit -m "Add project docs for prayer feature"
   ```

5. Open the folder in VS Code. Open the built-in terminal. Start Claude Code in that terminal, inside the repo folder.

6. Plug in the X4 with a USB-C cable that carries data, not a charge-only cable.

---

## Part B, Phase 0 prompt (paste into Claude Code)

Copy everything in this block into Claude Code as your first message.

```text
You are helping me build a custom feature on the CrossPoint firmware for my Xteink X4 e-ink reader. Before doing anything, read CLAUDE.md and PRAYER_FEATURE_SPEC.md in the repo root and follow them.

Today we do Phase 0 only, nothing else. The goal is to build stock CrossPoint unchanged and get my own build running on the device.

Please:
1. Confirm PlatformIO is installed and working, and tell me how you checked.
2. Confirm we are on the branch feature/prayer. If not, create and switch to it.
3. Open platformio.ini and tell me, in plain language, the environment name and the board it targets for the Xteink X4.
4. Build the firmware with no code changes at all, using the correct PlatformIO build command. Show me the result. If it fails, diagnose and fix only what is needed to build, and explain each fix.
5. Give me the exact command to flash this build to the device over USB, including how to pick the right serial port. Do not flash yet, just give me the command and wait.
6. Do not modify any feature code in this phase.

When the build succeeds, summarize what you did and stop.
```

After Claude Code gives you the flash command, run it yourself, then confirm the device boots into your build. That completes Phase 0.

---

## Part C, Phase 1 prompt (paste into Claude Code after Phase 0 works)

```text
Phase 0 is done, my own build boots on the device. Now do Phase 1 only, which is mapping the codebase. Do not change any behavior yet.

Please explore the repo and find where each of these lives, then fill in the "build map" section of CLAUDE.md with the real file paths and function names:
1. Where the sleep screen or standby cover is drawn.
2. Where WiFi connects and where network or web config is handled.
3. Where physical button presses are read and dispatched.
4. Where fonts are loaded and where text is drawn to the screen.
5. Where the SD card is read and written.
6. Where settings or config values are stored and loaded.
7. The main loop, and how the device sleeps and wakes.

For each item, show me the key file and a short quote of the relevant code, and explain in plain language how it works. Then update CLAUDE.md's build map and commit that change on the feature/prayer branch with a clear message.

Do not add the prayer feature yet. When the map is filled in and committed, summarize and stop.
```

When the build map is filled in, Phase 1 is done, and we move to Phase 2, the data phase, in the next session.

---

## A few habits that will save you pain

- One phase per session. If Claude Code starts racing ahead, tell it to stop and stick to the current phase.
- Keep your stock CrossPoint 1.4.1 backup file safe. It is your parachute if a build ever misbehaves.
- Commit often on the feature branch. Small commits are easy to undo.
- If a flash ever fails, the User Guide reset trick is: press the Reset button, then quickly press and hold Power for a few seconds.
