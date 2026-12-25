// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI

/// The colours of the FM-1 Carnatic's own screen.
enum Look {
  static let ink = Color(red: 0.075, green: 0.04, blue: 0.09), plum = Color(red: 0.17, green: 0.085, blue: 0.18)
  static let tile = Color(red: 0.14, green: 0.085, blue: 0.15), edge = Color(red: 0.30, green: 0.18, blue: 0.29)
  static let ivory = Color(red: 1, green: 0.95, blue: 0.82), gold = Color(red: 1, green: 0.71, blue: 0.18)
  static let sand = Color(red: 0.86, green: 0.66, blue: 0.46), mint = Color(red: 0.55, green: 0.87, blue: 0.70)
}

extension Button {
  /// What it opens or does, in plain words.
  var title: String {
    switch self {
    case .fx: "Sound"
    case .sel: "Mix"
    case .env: "Next letter"
    case .lfo: "Lessons"
    case .edit: "Raga guide"
    case .glo: "Phrases"
    case .home: "Home"
    case .save: "Save"
    case .arp: "Tanpura"
    case .seq: "Tala"
    case .play: "Play"
    case .rec: "Practice"
    case .octDown: "Lower"
    case .octUp: "Higher"
    }
  }
  /// As printed on the FM-1: the screen's hints use these.
  var printed: String {
    ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"][Int(rawValue)]
  }
  var symbol: String {
    switch self {
    case .fx: "waveform"
    case .sel: "slider.vertical.3"
    case .env: "textformat.abc"
    case .lfo: "book"
    case .edit: "info.circle"
    case .glo: "quote.bubble"
    case .home: "house"
    case .save: "square.and.arrow.down"
    case .arp: "guitars"
    case .seq: "metronome"
    case .play: "play.fill"
    case .rec: "graduationcap"
    case .octDown: "arrow.down"
    case .octUp: "arrow.up"
    }
  }
  static let pages: [Button] = [.edit, .fx, .sel, .env, .arp, .seq, .lfo, .glo, .rec]
}

@MainActor enum Feel {
  #if os(iOS)
  private static let step = UISelectionFeedbackGenerator(), hit = UIImpactFeedbackGenerator(style: .light)
  private static var on: Bool { UserDefaults.standard.object(forKey: "haptics") as? Bool ?? true }
  static func click() { if on { step.selectionChanged() } }
  static func press() { if on { hit.impactOccurred() } }
  #else
  static func click() {}
  static func press() {}
  #endif
}

/// Down when a finger lands, up when it leaves: the FM-1's buttons can be held.
struct Pressing: ViewModifier {
  let change: (Bool) -> Void
  @GestureState private var down = false
  func body(content: Content) -> some View {
    content
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 0).updating($down) { _, s, _ in s = true })
      .onChange(of: down) { _, now in change(now) }   // (also when the system takes the touch away)
  }
}
