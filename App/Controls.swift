// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI

/// A control: its name and value in the middle, - and + at the ends. Tap the middle for the whole list, slide across it to
/// run through the values, hold - or + to repeat.
struct ControlTile: View {
  let engine: Engine
  let control: Control
  let pick: (Control) -> Void
  @State private var drag = Drag()

  /// A slow slide is exact, a fast one covers ground (as in the Android app).
  struct Drag {
    var x: CGFloat = 0, at = Date.distantPast, rest: CGFloat = 0, speed: CGFloat = 0
    mutating func clicks(to x: CGFloat, at now: Date) -> Int {
      let d = x - self.x, dt = CGFloat(min(0.1, max(0.001, now.timeIntervalSince(at)))) * 1000
      (self.x, at) = (x, now)
      speed += (abs(d) / dt - speed) * 0.4
      if d * rest < 0 { rest = 0 }
      let t = min(1, max(0, (speed - 0.1) / 0.9))
      rest += d / (20 - 12 * t)
      let n = Int(rest)
      rest -= CGFloat(n)
      return n
    }
  }

  private var idle: Bool { control.name.isEmpty }
  private func turn(_ n: Int) { engine.turn(control.id, n); Feel.click() }

  var body: some View {
    HStack(spacing: 0) {
      StepKey(symbol: "minus") { turn(-1) }
      VStack(spacing: 1) {
        HStack(spacing: 4) {
          Text(control.name).font(.caption.weight(.semibold)).foregroundStyle(Look.gold)
          if control.options > 0 { Image(systemName: "chevron.down").font(.system(size: 9, weight: .bold)).foregroundStyle(Look.sand) }
        }
        Text(control.value.isEmpty ? (idle ? "" : "on screen") : control.value)
          .font(control.value.isEmpty ? .caption : .headline)
          .foregroundStyle(control.value.isEmpty ? Look.sand.opacity(0.7) : Look.ivory)
      }
      .lineLimit(1).minimumScaleFactor(0.55)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .contentShape(Rectangle())
      .onTapGesture { if control.options > 0 { pick(control) } }
      .gesture(DragGesture(minimumDistance: 6)
        .onChanged { g in
          if drag.at == .distantPast { drag.x = g.startLocation.x; drag.at = g.time }
          let n = drag.clicks(to: g.location.x, at: g.time)
          if n != 0 { turn(n) }
        }
        .onEnded { _ in drag = Drag() })
      StepKey(symbol: "plus") { turn(1) }
    }
    .frame(minHeight: 44)
    .background(Look.tile, in: RoundedRectangle(cornerRadius: 12))
    .overlay(RoundedRectangle(cornerRadius: 12).strokeBorder(Look.edge))
    .opacity(idle ? 0.35 : 1)
    .allowsHitTesting(!idle)
    .accessibilityElement(children: .ignore)
    .accessibilityHidden(idle)
    .accessibilityLabel(control.name.capitalized)
    .accessibilityValue(control.value.capitalized)
    .accessibilityHint(control.options > 0 ? "Double tap for the list" : "")
    .accessibilityAdjustableAction { turn($0 == .increment ? 1 : -1) }
    .accessibilityAction { if control.options > 0 { pick(control) } }
  }
}

/// One click at once, then again and again while held, faster after two seconds.
private struct StepKey: View {
  let symbol: String
  let act: () -> Void
  @State private var holding: Task<Void, Never>?
  var body: some View {
    Image(systemName: symbol).font(.body.weight(.bold)).foregroundStyle(Look.ivory)
      .frame(width: 44).frame(maxHeight: .infinity)
      .background(holding == nil ? Look.plum : Look.gold.opacity(0.5))
      .modifier(Pressing { down in
        holding?.cancel()
        holding = nil
        guard down else { return }
        act()
        holding = Task { @MainActor in
          var wait: UInt64 = 400, held: UInt64 = 0
          while true {
            try? await Task.sleep(nanoseconds: wait * 1_000_000)
            if Task.isCancelled { return }
            act()
            held += wait
            wait = held < 2000 ? 120 : 45
          }
        }
      })
      .onDisappear { holding?.cancel() }
      .clipShape(RoundedRectangle(cornerRadius: 12))
  }
}

/// The volume: it moves with the finger and never jumps to it.
struct VolumeTile: View {
  @ObservedObject var engine: Engine
  @State private var from: Double?
  var body: some View {
    GeometryReader { g in
      ZStack(alignment: .leading) {
        RoundedRectangle(cornerRadius: 12).fill(Look.tile)
        Rectangle().fill(Look.gold.opacity(0.42)).frame(width: g.size.width * engine.volume)
        HStack {
          Image(systemName: engine.volume == 0 ? "speaker.slash.fill" : "speaker.wave.2.fill")
          Text("Volume").font(.subheadline.weight(.semibold))
          Spacer()
          Text("\(Int((engine.volume * 100).rounded()))%").font(.headline).monospacedDigit()
        }
        .foregroundStyle(Look.ivory).lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, 12)
      }
      .clipShape(RoundedRectangle(cornerRadius: 12))
      .overlay(RoundedRectangle(cornerRadius: 12).strokeBorder(Look.edge))
      .contentShape(Rectangle())
      .gesture(DragGesture(minimumDistance: 2)
        .onChanged { d in
          let start = from ?? engine.volume
          from = start
          engine.volume = min(1, max(0, start + d.translation.width / g.size.width))
        }
        .onEnded { _ in from = nil })
    }
    .frame(minHeight: 44)
    .accessibilityElement()
    .accessibilityLabel("Volume")
    .accessibilityValue("\(Int(engine.volume * 100)) percent")
    .accessibilityAdjustableAction { engine.volume = min(1, max(0, engine.volume + ($0 == .increment ? 0.05 : -0.05))) }
  }
}

/// A page of the FM-1, by what it is for; lit while it is open.
struct PageKey: View {
  let engine: Engine
  let button: Button
  let panel: Panel
  var body: some View {
    let lit = panel.isLit(button), held = panel.isHeld(button)
    VStack(spacing: 2) {
      Image(systemName: button.symbol).font(.body)
      Text(button.title).font(.caption.weight(.semibold))
      Text(button.printed).font(.system(size: 9)).opacity(0.6)
    }
    .lineLimit(1).minimumScaleFactor(0.6).padding(.horizontal, 3)
    .frame(maxWidth: .infinity, maxHeight: .infinity).frame(minHeight: 44)
    .foregroundStyle(lit ? Look.ink : Look.ivory)
    .background(lit ? Look.gold : held ? Look.edge : Look.plum, in: RoundedRectangle(cornerRadius: 12))
    .modifier(Pressing { down in engine.press(button, down); if down { Feel.press() } })
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(button.title)
    .accessibilityAddTraits(lit ? [.isButton, .isSelected] : .isButton)
    .accessibilityAction { engine.tap(button) }
  }
}

struct PlayKey: View {
  let engine: Engine
  let playing: Bool
  var body: some View {
    HStack(spacing: 8) {
      Image(systemName: playing ? "stop.fill" : "play.fill").font(.title2)
      Text(playing ? "Stop" : "Play").font(.title3.weight(.bold))
    }
    .lineLimit(1).minimumScaleFactor(0.6)
    .frame(maxWidth: .infinity, maxHeight: .infinity).frame(minHeight: 44)
    .foregroundStyle(Look.ink)
    .background(playing ? Look.sand : Look.mint, in: RoundedRectangle(cornerRadius: 14))
    .modifier(Pressing { down in engine.press(.play, down); if down { Feel.press() } })
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(playing ? "Stop" : "Play")
    .accessibilityAddTraits(.isButton)
    .accessibilityAction { engine.tap(.play) }
  }
}

/// Every choice of a control; a long list can be searched, and ragas can have a star.
struct PickList: View {
  @ObservedObject var engine: Engine
  let control: Control
  @State private var all: [(offset: Int, element: String)] = []
  @State private var search = ""
  @Environment(\.dismiss) private var dismiss
  var body: some View {
    let ragas = control.name == "RAGA"
    let found = search.isEmpty ? all : all.filter { $0.element.localizedCaseInsensitiveContains(search) }
    let stars = ragas ? found.filter { engine.favourites.contains($0.element) } : []
    NavigationStack {
      ScrollViewReader { to in
        List {
          if !stars.isEmpty { Section("Favourites") { ForEach(stars, id: \.offset) { row($0, ragas) } } }
          Section(stars.isEmpty ? "" : "All") { ForEach(found, id: \.offset) { row($0, ragas).id($0.offset) } }
        }
        .onAppear {
          all = Array(engine.options(control.id).enumerated())
          if engine.favourites.isEmpty || !ragas { DispatchQueue.main.async { to.scrollTo(control.chosen, anchor: .center) } }
        }
      }
      .searchable(text: $search, prompt: "Search")
      .navigationTitle(control.name.capitalized)
      .toolbar { ToolbarItem(placement: .cancellationAction) { SwiftUI.Button("Close") { dismiss() } } }
    }
    .preferredColorScheme(.dark)
  }
  private func row(_ r: (offset: Int, element: String), _ ragas: Bool) -> some View {
    let star = engine.favourites.contains(r.element)
    return HStack {
      SwiftUI.Button {
        // the page may have turned meanwhile (a concert goes on): only the same choice in the same place
        let now = engine.options(control.id)
        if now.indices.contains(r.offset), now[r.offset] == r.element { engine.choose(control.id, r.offset) }
        dismiss()
      } label: {
        HStack {
          Text(r.element).foregroundStyle(Look.ivory)
          Spacer()
          if r.offset == control.chosen { Image(systemName: "checkmark").foregroundStyle(Look.gold) }
        }
        .contentShape(Rectangle())
      }
      .buttonStyle(.plain)
      .accessibilityAddTraits(r.offset == control.chosen ? .isSelected : [])
      if ragas {
        SwiftUI.Button { engine.star(r.element) } label: {
          Image(systemName: star ? "star.fill" : "star").foregroundStyle(star ? Look.gold : Look.sand).frame(width: 44, height: 36)
        }
        .buttonStyle(.plain)
        .accessibilityLabel(star ? "Remove \(r.element.capitalized) from favourites" : "Add \(r.element.capitalized) to favourites")
      }
    }
  }
}
