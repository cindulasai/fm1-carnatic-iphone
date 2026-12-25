// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI

/// The FM-1's keys for fingers: the white ones as the raga's swaras, the black ones that play a phrase as a row of pads.
enum KeyMap {
  static let swaras = (0..<27).filter { [0, 2, 4, 6, 7, 9, 11].contains($0 % 12) }
  static let phrases = Array((0..<27).filter { ![0, 2, 4, 6, 7, 9, 11].contains($0 % 12) }.prefix(8))

  /// Each key's place: the phrases in a row on top, the swaras in `rows` rows, the higher ones above.
  static func frames(in size: CGSize, rows: Int) -> [Int: CGRect] {
    let gap: CGFloat = 5, top = max(38, size.height * 0.24), per = swaras.count / rows
    var out: [Int: CGRect] = [:]
    let w = (size.width - gap * CGFloat(phrases.count - 1)) / CGFloat(phrases.count)
    for (i, k) in phrases.enumerated() { out[k] = CGRect(x: CGFloat(i) * (w + gap), y: 0, width: w, height: top) }
    let kw = (size.width - gap * CGFloat(per - 1)) / CGFloat(per)
    let kh = (size.height - top - gap * CGFloat(rows)) / CGFloat(rows)
    for (i, k) in swaras.enumerated() {
      let row = rows - 1 - i / per
      out[k] = CGRect(x: CGFloat(i % per) * (kw + gap), y: top + gap + CGFloat(row) * (kh + gap), width: kw, height: kh)
    }
    return out
  }
}

struct KeyPad: View {
  let engine: Engine
  let panel: Panel
  let rows: Int
  var body: some View {
    GeometryReader { g in
      let at = KeyMap.frames(in: g.size, rows: rows)
      ZStack(alignment: .topLeading) {
        ForEach(KeyMap.phrases + KeyMap.swaras, id: \.self) { k in
          let r = at[k] ?? .zero
          Cap(cap: panel.keys[k], held: panel.heldKeys >> k & 1 == 1, sounding: panel.sounding == k)
            .frame(width: r.width, height: r.height).offset(x: r.minX, y: r.minY)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(panel.keys[k].text.capitalized + (panel.keys[k].octave == 1 ? " high" : panel.keys[k].octave == -1 ? " low" : ""))
            .accessibilityAddTraits(.isButton)
            .accessibilityAction { engine.key(k, true); engine.key(k, false) }
        }
        #if os(iOS)
        Touches(engine: engine, frames: at).accessibilityHidden(true)
        #endif
      }
    }
  }

  private struct Cap: View {
    let cap: KeyCap, held: Bool, sounding: Bool
    private var words: String {
      switch cap.text {
      case "UP": "Up"
      case "DOWN": "Down"
      default: cap.isPhrase ? cap.text.replacingOccurrences(of: "PHRASE ", with: "P") : cap.text
      }
    }
    var body: some View {
      VStack(spacing: 1) {
        dots(cap.isPhrase ? 0 : max(0, cap.octave))
        Text(words).font(cap.isPhrase ? .subheadline.weight(.semibold) : .headline).lineLimit(1).minimumScaleFactor(0.5)
        dots(cap.isPhrase ? 0 : max(0, -cap.octave))
      }
      .padding(.horizontal, 2)
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .foregroundStyle(held || sounding ? Look.ink : cap.isPhrase ? Look.mint : Look.ivory)
      .background(held ? Look.gold : sounding ? Look.mint : cap.isPhrase ? Look.tile : Look.plum, in: RoundedRectangle(cornerRadius: 10))
      .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(cap.text.hasPrefix("Sa") ? Look.gold : Look.edge))
      .opacity(cap.text.isEmpty ? 0.3 : 1)
    }
    private func dots(_ n: Int) -> some View {
      HStack(spacing: 3) { ForEach(0..<n, id: \.self) { _ in Circle().frame(width: 4, height: 4) } }.frame(height: 5)
    }
  }
}

#if os(iOS)
/// All the fingers at once, each sliding from swara to swara.
private struct Touches: UIViewRepresentable {
  let engine: Engine
  let frames: [Int: CGRect]
  func makeUIView(context: Context) -> Pad { Pad() }
  func updateUIView(_ v: Pad, context: Context) { v.engine = engine; v.frames = frames }
  static func dismantleUIView(_ v: Pad, coordinator: ()) { v.letGo() }

  final class Pad: UIView {
    var engine: Engine?
    var frames: [Int: CGRect] = [:]
    private var on: [ObjectIdentifier: Int] = [:]
    override init(frame: CGRect) {
      super.init(frame: frame)
      isMultipleTouchEnabled = true
      backgroundColor = .clear
    }
    required init?(coder: NSCoder) { nil }

    private func key(at p: CGPoint) -> Int? { frames.first { $0.value.insetBy(dx: -2.5, dy: -2.5).contains(p) }?.key }
    private func set(_ t: UITouch, _ k: Int?) {
      let id = ObjectIdentifier(t), was = on[id]
      guard was != k else { return }
      on[id] = k
      if let was, !on.values.contains(was) { engine?.key(was, false) }
      if let k, on.values.filter({ $0 == k }).count == 1 { engine?.key(k, true); Feel.click() }
    }
    func letGo() { for k in Set(on.values) { engine?.key(k, false) }; on = [:] }
    override func touchesBegan(_ ts: Set<UITouch>, with e: UIEvent?) { for t in ts { set(t, key(at: t.location(in: self))) } }
    override func touchesMoved(_ ts: Set<UITouch>, with e: UIEvent?) {
      for t in ts {
        guard let now = on[ObjectIdentifier(t)], KeyMap.swaras.contains(now),   // a phrase pad plays only its own
              let k = key(at: t.location(in: self)), KeyMap.swaras.contains(k) else { continue }
        set(t, k)
      }
    }
    override func touchesEnded(_ ts: Set<UITouch>, with e: UIEvent?) { for t in ts { set(t, nil) } }
    override func touchesCancelled(_ ts: Set<UITouch>, with e: UIEvent?) { for t in ts { set(t, nil) } }
  }
}
#endif
