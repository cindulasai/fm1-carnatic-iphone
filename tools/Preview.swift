// SPDX-License-Identifier: GPL-3.0-only
#if os(macOS)
import AppKit
import SwiftUI

@main struct Preview {
  @MainActor static func run(_ e: Engine, _ seconds: Double) {
    var l = [Float](repeating: 0, count: 441), r = l
    for _ in 0..<Int(seconds * 100) { fm1h_audio(&l, &r, 441); usleep(2000) }
    e.poll()
  }
  @MainActor static func main() {
    let out = URL(fileURLWithPath: CommandLine.arguments[1])
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("fm1-preview-\(getpid())")
    try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    defer { try? FileManager.default.removeItem(at: folder) }
    for b in Button.allCases where NSImage(systemSymbolName: b.symbol, accessibilityDescription: nil) == nil { fatalError("no symbol \(b.symbol)") }
    fm1h_lead(4096)
    let e = Engine(folder: folder)
    run(e, 0.5)
    precondition(e.panel.controls[Enc.raga].name == "RAGA" && e.panel.controls[Enc.raga].options == 154)
    let ragas = e.options(Enc.raga)
    e.choose(Enc.raga, ragas.firstIndex(of: "MOHANAM")!)
    run(e, 0.3)
    precondition(e.panel.controls[Enc.raga].value == "MOHANAM")
    e.tap(.play)
    run(e, 9)
    precondition(e.panel.playing)
    // a phone in each hand, a small and a large one, and tablets: the space inside the safe areas
    let sizes: [(String, CGFloat, CGFloat, RootView.Tab)] = [
      ("iphone-se", 375, 647, .controls), ("iphone", 393, 759, .controls), ("iphone-keys", 393, 759, .keys), ("iphone-pages", 393, 759, .pages),
      ("iphone-max", 440, 860, .controls), ("iphone-across", 734, 372, .keys), ("iphone-se-across", 667, 375, .pages),
      ("ipad-across", 1180, 776, .keys), ("ipad-upright", 820, 1136, .keys), ("ipad-mini", 744, 1089, .keys), ("ipad-13", 1376, 988, .keys)]
    for (name, w, h, tab) in sizes {
      let r = ImageRenderer(content: RootView(engine: e, tab: tab).frame(width: w, height: h).environment(\.colorScheme, .dark))
      r.scale = 2
      guard let i = r.cgImage, let d = NSBitmapImageRep(cgImage: i).representation(using: .png, properties: [:]) else { fatalError(name) }
      try! d.write(to: out.appendingPathComponent(name + ".png"))
    }
    // the menu's own work
    e.star("MOHANAM"); e.star("KALYANI"); e.star("KALYANI")
    precondition(e.favourites == ["MOHANAM"]); e.star("MOHANAM"); precondition(e.favourites.isEmpty)
    let kept = e.panel.controls.map(\.value)
    e.tap(.save); run(e, 0.3)
    let backup = e.backup()!
    e.turn(Enc.k1, 9); e.turn(Enc.tala, 1); run(e, 0.5)
    precondition(e.panel.controls.map(\.value) != kept)
    precondition(!e.restore(Data()) && !e.restore(Data(count: 57348)) && !e.restore(backup.dropLast()))
    precondition(e.restore(backup)); run(e, 0.5)
    precondition(e.panel.controls.map(\.value) == kept, "restored other settings")
    e.quiet(); run(e, 0.5); precondition(!e.isPlaying)
    // SAVE reaches the file
    e.tap(.save)
    run(e, 0.3)
    usleep(600_000)
    e.poll()
    let size = (try? Data(contentsOf: folder.appendingPathComponent("fm1-carnatic.save")).count) ?? 0
    precondition(size == 4 + 56 * 4096, "not saved")
    print("preview: \(sizes.count) screens drawn, a raga picked, music played, settings saved")
  }
}
#endif
