#pragma once

#include <atomic>
#include <cstdint>

// Screen-switch latency ledger: one numeric line per user input that leads to
// a frame. The main loop records the input and the time spent in admission
// waits and activity exit/enter; the render task records lock wait, paint and
// blocking panel time. Clock values are millis() from the caller, so the
// logic is host-testable. No identities or text are ever recorded.
class SwitchClock {
 public:
  struct Panel {
    uint32_t calls = 0;
    uint32_t ms = 0;
    uint32_t busWaitMs = 0;
    // Storage HAL counters (calls, inclusive microseconds); zero when the
    // build has no transfer metrics. Deltas run from the input, not the frame.
    uint32_t storageCalls = 0;
    uint32_t storageUs = 0;
  };
  struct Report {
    uint32_t totalMs = 0;  // input -> end of the first frame after it
    uint32_t admitMs = 0;  // navigation held for network admission teardown
    uint32_t navMs = 0;    // activity exit + onEnter on the main loop
    uint32_t queueMs = 0;  // remaining input -> render-start time (loop, polling)
    uint32_t lockMs = 0;   // render task waiting for RenderLock
    uint32_t paintMs = 0;  // render() time excluding blocking panel calls
    uint32_t panelMs = 0;  // blocking panel calls (refresh waits)
    uint32_t busMs = 0;    // of panelMs: waiting for the shared SPI bus
    uint32_t passes = 0;   // panel calls in the frame
    uint32_t sdMs = 0;     // storage HAL time since the input (overlaps nav/paint)
    uint32_t sdOps = 0;    // storage HAL calls since the input
  };
  // Inputs older than this without a frame are dropped, never reported.
  static constexpr uint32_t staleMs = 30000;

  void input(uint32_t now) { input(now, Panel()); }
  void input(uint32_t now, const Panel& counters) {
    if (armed.load() && now - inputMs.load() < staleMs) return;
    storageCallsAtInput.store(counters.storageCalls);
    storageUsAtInput.store(counters.storageUs);
    admitMs.store(0);
    navMs.store(0);
    inputMs.store(now);
    rendering.store(false);
    armed.store(true);
  }
  // Admission and navigation belong to the latest input while it is fresh,
  // even after its first (feedback) frame was reported.
  void admissionWait(uint32_t ms, uint32_t now) {
    if (now - inputMs.load() < staleMs) admitMs.fetch_add(ms);
  }
  // A completed navigation re-arms the input, so the new screen's first frame
  // is reported too: input -> feedback frame, then input -> destination frame.
  void navigation(uint32_t ms, uint32_t now) {
    if (now - inputMs.load() >= staleMs) return;
    navMs.fetch_add(ms);
    armed.store(true);
  }
  // Render task only.
  void renderBegin(uint32_t requested, uint32_t now, const Panel& panel) {
    if (!armed.load() || now - inputMs.load() >= staleMs) {
      armed.store(false);
      return;
    }
    lockRequested = requested;
    renderStarted = now;
    panelBefore = panel;
    rendering.store(true);
  }
  // A render that drove no panel call (a deferred or skipped frame) is not
  // what the user sees: keep the input armed for the next frame.
  bool renderEnd(uint32_t now, const Panel& panel, Report& out) {
    if (!rendering.exchange(false)) return false;
    if (panel.calls == panelBefore.calls) return false;
    if (!armed.exchange(false)) return false;
    const uint32_t began = inputMs.load();
    out.totalMs = now - began;
    out.admitMs = admitMs.load();
    out.navMs = navMs.load();
    out.lockMs = renderStarted - lockRequested;
    out.passes = panel.calls - panelBefore.calls;
    out.panelMs = panel.ms - panelBefore.ms;
    out.busMs = panel.busWaitMs - panelBefore.busWaitMs;
    out.sdOps = panel.storageCalls - storageCallsAtInput.load();
    out.sdMs = (panel.storageUs - storageUsAtInput.load()) / 1000;
    const uint32_t render = now - renderStarted;
    out.paintMs = render > out.panelMs ? render - out.panelMs : 0;
    const uint32_t beforeRender = renderStarted - began;
    const uint32_t accounted = out.admitMs + out.navMs + out.lockMs;
    out.queueMs = beforeRender > accounted ? beforeRender - accounted : 0;
    return true;
  }

 private:
  std::atomic<bool> armed{false};
  std::atomic<bool> rendering{false};
  std::atomic<uint32_t> inputMs{0};
  std::atomic<uint32_t> admitMs{0};
  std::atomic<uint32_t> navMs{0};
  std::atomic<uint32_t> storageCallsAtInput{0};
  std::atomic<uint32_t> storageUsAtInput{0};
  uint32_t lockRequested = 0;
  uint32_t renderStarted = 0;
  Panel panelBefore;
};
