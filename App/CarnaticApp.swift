// SPDX-License-Identifier: GPL-3.0-only
#if os(iOS)
import SwiftUI

@main struct CarnaticApp: App {
  @StateObject private var engine = Engine()
  @State private var audio = AudioOutput()
  @State private var clock: FrameClock?
  @State private var raga = ""
  @AppStorage("awake") private var awake = true
  @Environment(\.scenePhase) private var phase

  var body: some Scene {
    WindowGroup {
      RootView(engine: engine)
        .preferredColorScheme(.dark)
        .statusBarHidden()
        .persistentSystemOverlays(.hidden)
        .defersSystemGestures(on: .all)   // a key at the edge is a key first
        .onAppear {
          audio.start()
          audio.remote { play in
            if play == nil || play != engine.isPlaying { engine.tap(.play) }
            settle()
          }
          engine.slept = { settle() }
          if clock == nil { clock = FrameClock { [weak engine] in engine?.poll() } }
        }
    }
    .onChange(of: awake && !engine.asleep, initial: true) { _, on in UIApplication.shared.isIdleTimerDisabled = on }
    .onChange(of: NowPlaying(raga: engine.panel.controls[Enc.raga].value, playing: engine.panel.playing)) { _, now in
      if !now.raga.isEmpty { raga = now.raga }
      audio.nowPlaying(raga, now.playing)
    }
    .onChange(of: phase) { _, now in
      switch now {
      case .active:
        engine.wake()
        audio.start()
        clock?.paused = false
      case .background:
        fm1h_release_all()
        engine.poll()
        engine.save()
        clock?.paused = true
        if !engine.panel.playing { audio.stop() }   // a concert goes on with the screen locked
      default:
        fm1h_release_all()
      }
    }
  }

  /// In the background with the music over: the sound is let go, so the phone can rest.
  private func settle() {
    Task {
      try? await Task.sleep(nanoseconds: 1_000_000_000)
      engine.poll()
      audio.nowPlaying(raga, engine.panel.playing)
      if UIApplication.shared.applicationState == .background, !engine.panel.playing { audio.stop() }
    }
  }
}

private struct NowPlaying: Equatable { let raga: String, playing: Bool }

/// Calls back before each picture, 60 times a second at most.
@MainActor final class FrameClock: NSObject {
  private let act: () -> Void
  private var link: CADisplayLink?
  var paused: Bool { get { link?.isPaused ?? true } set { link?.isPaused = newValue } }
  init(_ act: @escaping () -> Void) {
    self.act = act
    super.init()
    let l = CADisplayLink(target: self, selector: #selector(tick))
    l.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
    l.add(to: .main, forMode: .common)
    link = l
  }
  @objc private func tick() { act() }
}
#endif
