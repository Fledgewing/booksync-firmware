#pragma once

#include <atomic>
#include <cstdint>

// Screen-switch latency ledger: one numeric line per user input that leads to
// a frame. The main loop records the input and the time spent in activity
// exit/enter; the render task records lock wait, paint and blocking panel
// time. Everything else before the frame (a busy loop, network admission
// teardown) is queue time. Clock values are millis() from the caller, so the
// logic is host-testable. No identities or text are ever recorded.
// Relaxed 32-bit loads and stores only: a racing input can only skew or drop
// one diagnostic line, and fences, bool atomics and read-modify-write libcalls
// cost flash on the atomic-less C3.
class SwitchClock {
  static constexpr auto relaxed = std::memory_order_relaxed;

 public:
  struct Panel {
    uint32_t calls = 0;
    uint32_t ms = 0;
    // Storage HAL counters (calls, inclusive microseconds); zero when the
    // build has no transfer metrics. Deltas run from the input, not the frame.
    uint32_t storageCalls = 0;
    uint32_t storageUs = 0;
  };
  struct Report {
    uint32_t totalMs = 0;  // input -> end of the first frame after it
    uint32_t navMs = 0;    // activity exit + onEnter on the main loop
    uint32_t queueMs = 0;  // remaining input -> render-start time (loop, admission)
    uint32_t lockMs = 0;   // render task waiting for RenderLock
    uint32_t paintMs = 0;  // render() time excluding blocking panel calls
    uint32_t panelMs = 0;  // blocking panel calls (refresh waits)
    uint32_t passes = 0;   // panel calls in the frame
    uint32_t sdMs = 0;     // storage HAL time since the input (overlaps nav/paint)
    uint32_t sdOps = 0;    // storage HAL calls since the input
  };
  // Inputs older than this without a frame are dropped, never reported.
  static constexpr uint32_t staleMs = 30000;

  void input(uint32_t now) { input(now, Panel()); }
  void input(uint32_t now, const Panel& counters) {
    if (armed.load(relaxed) && now - inputMs.load(relaxed) < staleMs) return;
    storageCallsAtInput.store(counters.storageCalls, relaxed);
    storageUsAtInput.store(counters.storageUs, relaxed);
    navMs.store(0, relaxed);
    inputMs.store(now, relaxed);
    rendering.store(0, relaxed);
    armed.store(1, relaxed);
  }
  // Navigation belongs to the latest input while it is fresh, even after its
  // first (feedback) frame was reported.
  // A completed navigation re-arms the input, so the new screen's first frame
  // is reported too: input -> feedback frame, then input -> destination frame.
  void navigation(uint32_t ms, uint32_t now) {
    if (now - inputMs.load(relaxed) >= staleMs) return;
    navMs.store(navMs.load(relaxed) + ms, relaxed);
    armed.store(1, relaxed);
  }
  // Render task only.
  void renderBegin(uint32_t requested, uint32_t now, const Panel& panel) {
    if (!armed.load(relaxed) || now - inputMs.load(relaxed) >= staleMs) {
      armed.store(0, relaxed);
      return;
    }
    lockRequested = requested;
    renderStarted = now;
    panelBefore = panel;
    rendering.store(1, relaxed);
  }
  // A render that drove no panel call (a deferred or skipped frame) is not
  // what the user sees: keep the input armed for the next frame.
  bool renderEnd(uint32_t now, const Panel& panel, Report& out) {
    if (!rendering.load(relaxed)) return false;
    rendering.store(0, relaxed);
    if (panel.calls == panelBefore.calls) return false;
    if (!armed.load(relaxed)) return false;
    armed.store(0, relaxed);
    const uint32_t began = inputMs.load(relaxed);
    out.totalMs = now - began;
    out.navMs = navMs.load(relaxed);
    out.lockMs = renderStarted - lockRequested;
    out.passes = panel.calls - panelBefore.calls;
    out.panelMs = panel.ms - panelBefore.ms;
    out.sdOps = panel.storageCalls - storageCallsAtInput.load(relaxed);
    out.sdMs = (panel.storageUs - storageUsAtInput.load(relaxed)) / 1000;
    const uint32_t render = now - renderStarted;
    out.paintMs = render > out.panelMs ? render - out.panelMs : 0;
    const uint32_t beforeRender = renderStarted - began;
    const uint32_t accounted = out.navMs + out.lockMs;
    out.queueMs = beforeRender > accounted ? beforeRender - accounted : 0;
    return true;
  }

 private:
  std::atomic<uint32_t> armed{0};
  std::atomic<uint32_t> rendering{0};
  std::atomic<uint32_t> inputMs{0};
  std::atomic<uint32_t> navMs{0};
  std::atomic<uint32_t> storageCallsAtInput{0};
  std::atomic<uint32_t> storageUsAtInput{0};
  uint32_t lockRequested = 0;
  uint32_t renderStarted = 0;
  Panel panelBefore;
};
