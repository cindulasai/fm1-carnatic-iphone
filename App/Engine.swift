// SPDX-License-Identifier: GPL-3.0-only
// The instrument (core/fm1_host.h, C) as the views see it: polled once a frame, published only when something changed.
import SwiftUI

/// One of the seven encoders: what it does on the page now.
struct Control: Equatable, Identifiable {
  let id: Int
  var name = "", value = ""
  var options = 0, chosen = 0
}

struct KeyCap: Equatable {
  var text = ""
  /// dots under (-) or over (+) a swara; 9 a phrase
  var octave = 0
  var isPhrase: Bool { octave == 9 }
}

struct Panel: Equatable {
  var controls = (0..<7).map { Control(id: $0) }
  var keys = [KeyCap](repeating: KeyCap(), count: 27)
  var playing = false
  var lit: UInt32 = 0, held: UInt32 = 0, heldKeys: UInt32 = 0
  /// the key of the note the lead sings now, -1 none
  var sounding = -1

  func isLit(_ b: Button) -> Bool { lit >> b.rawValue & 1 == 1 }
  func isHeld(_ b: Button) -> Bool { held >> b.rawValue & 1 == 1 }
}

/// The FM-1's buttons, in the core's order.
enum Button: Int32, CaseIterable, Identifiable {
  case fx, sel, env, lfo, edit, glo, home, save, arp, seq, play, rec, octDown, octUp
  var id: Int32 { rawValue }
}

/// The encoders by the core's numbers.
enum Enc { static let stage = 0, tala = 1, raga = 2, k1 = 3, k2 = 4, k3 = 5, k4 = 6 }

/// The FM-1's screen, apart from the rest: it moves all the time and only one view shows it.
@MainActor final class ScreenModel: ObservableObject {
  @Published private(set) var image: CGImage?
  private var pixels = [UInt32](repeating: 0, count: 240 * 240)
  private var rev: UInt32 = 0

  func poll() {
    guard fm1h_screen(&pixels, &rev) != 0 else { return }
    let data = pixels.withUnsafeBytes { Data($0) } as CFData
    guard let from = CGDataProvider(data: data) else { return }
    image = CGImage(width: 240, height: 240, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: 240 * 4,
                    space: CGColorSpace(name: CGColorSpace.sRGB)!,
                    bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue),
                    provider: from, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
  }
}

@MainActor final class Engine: ObservableObject {
  @Published private(set) var panel = Panel()
  /// one line for the person, gone after a while
  @Published private(set) var notice: String?
  /// minutes left of the sleep timer; nil: off
  @Published private(set) var sleepLeft: Int?
  /// the sleep timer ran out: the screen may go dark until the app is opened again
  @Published private(set) var asleep = false
  @Published private(set) var favourites = Set(UserDefaults.standard.stringArray(forKey: "favourites") ?? [])
  /// called when the sleep timer has ended the music
  var slept: () -> Void = {}
  private var sleep: Task<Void, Never>?, noticeTask: Task<Void, Never>?
  /// the MASTER knob, 0...1
  @Published var volume: Double { didSet { fm1h_master(Int32(volume * 1023)); UserDefaults.standard.set(volume, forKey: "volume") } }
  let screen = ScreenModel()
  private let file: URL
  private var savedRev: UInt32 = 0, seenRev: UInt32 = 0, changedAt = Date.distantPast
  private var view = fm1h_view_t()

  init(folder: URL? = nil) {
    let dir = folder ?? (try? FileManager.default.url(for: .applicationSupportDirectory, in: .userDomainMask, appropriateFor: nil, create: true))
      ?? FileManager.default.temporaryDirectory
    file = dir.appendingPathComponent("fm1-carnatic.save")
    volume = UserDefaults.standard.object(forKey: "volume") as? Double ?? 0.85
    let saved = (try? Data(contentsOf: file)) ?? Data()
    _ = saved.withUnsafeBytes {
      fm1h_start($0.bindMemory(to: UInt8.self).baseAddress, saved.count, UInt32.random(in: 0...UInt32.max))
    }
    fm1h_master(Int32(volume * 1023))
    poll()
  }

  /// Once a frame.
  func poll() {
    screen.poll()
    fm1h_view(&view)
    var p = Panel()
    p.controls = Self.array(&view.enc, 7, of: fm1h_enc_t.self).enumerated().map { i, e in
      Control(id: i, name: Self.text(e.name), value: Self.text(e.value), options: Int(e.options), chosen: Int(e.chosen))
    }
    p.keys = Self.array(&view.key, 27, of: fm1h_key_t.self).map { KeyCap(text: Self.text($0.text), octave: Int($0.octave)) }
    p.playing = view.status.playing != 0
    p.sounding = Int(view.status.swara_key)
    (p.lit, p.held, p.heldKeys) = (view.lit_buttons, view.held_buttons, view.held_keys)
    if p != panel { panel = p }
    // the settings go to a file once they have been still for a moment
    if view.flash_rev != seenRev { (seenRev, changedAt) = (view.flash_rev, Date()) }
    if seenRev != savedRev, Date().timeIntervalSince(changedAt) > 0.5 { save() }
  }

  func save() {
    let rev = view.flash_rev
    guard let data = backup() else { return }
    do { try data.write(to: file, options: .atomic); savedRev = rev } catch { changedAt = Date() /* tried again */ }
  }

  func press(_ b: Button, _ down: Bool) { fm1h_button(b.rawValue, down ? 1 : 0) }
  func tap(_ b: Button) { press(b, true); press(b, false) }
  func key(_ k: Int, _ down: Bool) { fm1h_key(Int32(k), down ? 1 : 0) }
  func turn(_ i: Int, _ clicks: Int) { fm1h_turn(Int32(i), Int32(clicks)) }
  func choose(_ i: Int, _ option: Int) { fm1h_choose(Int32(i), Int32(option)) }
  func options(_ i: Int) -> [String] {
    var raw = [CChar](repeating: 0, count: 256 * 32)
    let n = raw.withUnsafeMutableBytes { fm1h_options(Int32(i), $0.bindMemory(to: (Text32).self).baseAddress, 256) }
    return (0..<Int(n)).map { j in String(decoding: raw[j * 32..<j * 32 + 32].prefix { $0 != 0 }.map { UInt8(bitPattern: $0) }, as: UTF8.self) }
  }

  // MARK: what the menu does

  /// The instrument itself, not the last picture of it: right in the background too.
  var isPlaying: Bool { fm1h_view(&view); return view.status.playing != 0 }

  /// The list of ragas, from any page: the concert page has it.
  func ragas() async -> Control? {
    func now() -> Control? { let c = panel.controls[Enc.raga]; return c.name == "RAGA" && c.options > 0 ? c : nil }
    poll()
    if let c = now() { return c }
    tap(.home)
    for _ in 0..<25 {
      try? await Task.sleep(nanoseconds: 20_000_000)
      poll()
      if let c = now() { return c }
    }
    return nil
  }

  func surprise() async {
    guard let c = await ragas() else { return }
    let names = options(c.id)
    guard let i = names.indices.filter({ $0 != c.chosen }).randomElement() else { return }
    choose(c.id, i)
    say(names[i].capitalized)
  }

  func star(_ raga: String) {
    if favourites.remove(raga) == nil { favourites.insert(raga) }
    UserDefaults.standard.set(favourites.sorted(), forKey: "favourites")
  }

  /// Let go of everything and end the music.
  func quiet() {
    fm1h_release_all()
    if isPlaying { tap(.play) }
  }

  func say(_ text: String) {
    notice = text
    noticeTask?.cancel()
    noticeTask = Task { [weak self] in
      try? await Task.sleep(nanoseconds: 4_000_000_000)
      if !Task.isCancelled { self?.notice = nil }
    }
  }

  func wake() { asleep = false }

  /// The music fades out and stops after so many minutes; nil: never.
  func sleepAfter(_ minutes: Int?) {
    sleep?.cancel()
    fm1h_master(Int32(volume * 1023))   // (it may have been fading)
    (sleepLeft, asleep) = (minutes, false)
    guard let minutes else { return }
    let end = Date().addingTimeInterval(Double(minutes) * 60)
    sleep = Task { [weak self] in
      while true {
        let left = end.timeIntervalSinceNow
        if left <= 0 { break }
        self?.sleepLeft = Int((left / 60).rounded(.up))
        try? await Task.sleep(nanoseconds: UInt64(min(left, 5) * 1e9))
        if Task.isCancelled { return }
      }
      for step in stride(from: 80, through: 0, by: -1) {
        guard let self else { return }
        fm1h_master(Int32(self.volume * 1023 * Double(step) / 80))
        try? await Task.sleep(nanoseconds: 100_000_000)
        if Task.isCancelled { return }
      }
      guard let self else { return }
      self.quiet()
      try? await Task.sleep(nanoseconds: 500_000_000)
      if Task.isCancelled { return }
      fm1h_master(Int32(self.volume * 1023))
      (self.sleepLeft, self.asleep) = (nil, true)
      self.slept()
    }
  }

  // MARK: backups: the same file on every device

  nonisolated static let backupBytes = 4 + 56 * 4096

  func backup() -> Data? {
    var data = Data(count: Self.backupBytes)
    let n = data.withUnsafeMutableBytes { fm1h_save($0.bindMemory(to: UInt8.self).baseAddress, $0.count) }
    return n == data.count ? data : nil
  }

  /// False, and nothing changed, when it is not a backup.
  func restore(_ data: Data) -> Bool {
    data.withUnsafeBytes { fm1h_restore($0.bindMemory(to: UInt8.self).baseAddress, data.count, UInt32.random(in: 0...UInt32.max)) } != 0
  }

  func restore(from url: URL) {
    let mine = url.startAccessingSecurityScopedResource()
    defer { if mine { url.stopAccessingSecurityScopedResource() } }
    // never more than a backup's length is read, whatever the file is
    guard let file = try? FileHandle(forReadingFrom: url), let data = try? file.read(upToCount: Self.backupBytes + 1) else {
      return say("The file could not be read")
    }
    try? file.close()
    say(restore(data) ? "Backup restored" : "This is not a FM1 Carnatic backup. Nothing was changed.")
  }

  typealias Text32 = (CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar,
                      CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar, CChar)

  private static func array<T, E>(_ tuple: inout T, _ n: Int, of: E.Type) -> [E] {
    withUnsafeBytes(of: &tuple) { Array($0.bindMemory(to: E.self).prefix(n)) }
  }
  private static func text<T>(_ chars: T) -> String {
    withUnsafeBytes(of: chars) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
  }
}
