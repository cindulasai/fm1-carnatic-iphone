// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI
import UniformTypeIdentifiers

/// A backup as a file for the Files app.
struct BackupFile: FileDocument {
  static let readableContentTypes = [UTType.data]
  var data: Data
  init(data: Data) { self.data = data }
  init(configuration: ReadConfiguration) throws { data = configuration.file.regularFileContents ?? Data() }
  func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper { FileWrapper(regularFileWithContents: data) }
}

/// What the ... button opens.
struct MoreView: View {
  @ObservedObject var engine: Engine
  let pick: (Control) -> Void
  @AppStorage("awake") private var awake = true
  @AppStorage("haptics") private var haptics = true
  @State private var backup: BackupFile?
  @State private var saving = false
  @State private var asking = false
  @State private var opening = false
  @Environment(\.dismiss) private var dismiss

  var body: some View {
    NavigationStack {
      Form {
        Section {
          row("Ragas", "music.note.list", "All 151, search and favourites") {
            Task {
              guard let c = await engine.ragas() else { return }
              dismiss()
              try? await Task.sleep(nanoseconds: 450_000_000)   // one sheet goes before the next comes
              pick(c)
            }
          }
          row("Surprise me", "dice", "Any raga, by chance") { Task { await engine.surprise() }; dismiss() }
          row("Stop all sound", "speaker.slash", "Ends the music and every note") { engine.quiet(); dismiss() }
        }
        Section {
          Menu {
            SwiftUI.Button("Off") { engine.sleepAfter(nil) }
            ForEach([15, 30, 45, 60, 90], id: \.self) { m in SwiftUI.Button("\(m) minutes") { engine.sleepAfter(m) } }
          } label: {
            HStack {
              Label("Sleep timer", systemImage: "moon.zzz")
              Spacer()
              Text(engine.sleepLeft.map { "\($0) min left" } ?? "Off").foregroundStyle(Look.sand)
            }
          }
          Toggle(isOn: $awake) { Label("Keep the screen on", systemImage: "sun.max") }
          Toggle(isOn: $haptics) { Label("Touch feedback", systemImage: "hand.tap") }
        } footer: { Text("The music fades out and stops when the timer ends. It goes on when the screen locks.") }
        Section {
          row("Back up", "square.and.arrow.up", "All settings into a file") {
            guard let d = engine.backup() else { return }
            backup = BackupFile(data: d)
            saving = true
          }
          row("Restore", "square.and.arrow.down", "Settings from a backup file") { asking = true }
        } footer: { Text("A backup works on every device with FM1 Carnatic: iPhone, iPad and Android.") }
        Section {
          NavigationLink { Pages(title: "Help", parts: Self.help) } label: { Label("Help", systemImage: "questionmark.circle") }
          NavigationLink { Pages(title: "Privacy and about", parts: Self.privacy + Self.licences) } label: { Label("Privacy and about", systemImage: "lock.shield") }
        }
      }
      .navigationTitle("FM1 Carnatic")
      .toolbar { ToolbarItem(placement: .confirmationAction) { SwiftUI.Button("Done") { dismiss() } } }
      .fileExporter(isPresented: $saving, document: backup, contentType: .data, defaultFilename: Self.fileName) { r in
        if case .success = r { engine.say("Backup saved") } else { engine.say("The backup could not be written") }
      }
      .fileImporter(isPresented: $opening, allowedContentTypes: [.data]) { r in
        if case .success(let url) = r { engine.restore(from: url); dismiss() }
      }
      .confirmationDialog("Restore a backup?", isPresented: $asking, titleVisibility: .visible) {
        SwiftUI.Button("Choose the file") { opening = true }
      } message: { Text("The settings and ragas saved in the app now are replaced by the backup's.") }
    }
    .tint(Look.gold)
    .preferredColorScheme(.dark)
  }

  private func row(_ title: String, _ symbol: String, _ about: String, _ act: @escaping () -> Void) -> some View {
    SwiftUI.Button(action: act) {
      Label {
        VStack(alignment: .leading) {
          Text(title).foregroundStyle(Look.ivory)
          Text(about).font(.caption).foregroundStyle(Look.sand)
        }
      } icon: { Image(systemName: symbol) }
    }
  }

  private static var fileName: String {
    let f = DateFormatter()
    f.locale = Locale(identifier: "en_US_POSIX")
    f.dateFormat = "yyyy-MM-dd"
    return "fm1-carnatic-\(f.string(from: Date())).fm1backup"
  }

  struct Part: Identifiable { let head: String, text: String; var id: String { head } }

  static let help = [
    Part(head: "Play", text: "Starts the concert, and stops it."),
    Part(head: "Choose a raga", text: "Tap RAGA for the whole list, with search. A star keeps a raga at the top."),
    Part(head: "Controls", text: "Tap the name for the list, slide across it to run through the values, or use − and +; hold them to go on."),
    Part(head: "Keys", text: "They sing the raga's swaras; dots above or below mark the octave. P1 to P6 play its phrases, Up and Down its scale. Higher and Lower move the keys. Slide a finger to run from swara to swara."),
    Part(head: "Sound, Mix", text: "The sound of the lead and the accompanists, and how loud each is."),
    Part(head: "Next letter", text: "Jumps to the next letter in the list of ragas."),
    Part(head: "Raga guide, Phrases, Lessons, Practice", text: "Learn the raga: its scale, its phrases, exercises and tests."),
    Part(head: "Tanpura, Tala", text: "The drone and the beat by themselves."),
    Part(head: "Home", text: "Back to the concert."),
    Part(head: "Save", text: "Keeps this raga's setup: its controls, mix, sound and octave come back with it."),
    Part(head: "Small names", text: "The words under the buttons (FX, SEL, ENV...) are the FM-1's own: its screen uses them."),
  ]
  static let privacy = [
    Part(head: "Nothing leaves this device", text: "The app has no network code: no accounts, no ads, no tracking."),
    Part(head: "What it asks for", text: "Nothing. It never uses the camera, the microphone, your photos, contacts or location. Back up and Restore see only the one file you pick."),
    Part(head: "What is kept", text: "Your settings, in the app's own storage. They go when you delete it. They are part of your own device backup, as with any app."),
    Part(head: "Free software", text: "GPL-3.0-only, with no warranty. FM1 Carnatic is built on Felucca (Leo Kuroshita, Hügelton Instruments) and the works named below. FM-1 and M-VAVE are trademarks of their owners; this app is not affiliated with them."),
  ]
  static var licences: [Part] {
    [("Built from", "SOURCE"), ("Licence notes", "LICENSING.md"), ("GPL-3.0", "LICENSE"),
     ("The screen's font, Barlow", "Barlow-OFL.txt"), ("Second font, Uncial Antiqua", "UncialAntiqua-OFL.txt"),
     ("Drive effect, Niagara", "NIAGARA-LICENSING.md"), ("LIRA-8", "LIRA-8-BSD.txt")].compactMap { head, name in
      Bundle.main.url(forResource: name, withExtension: nil).flatMap { try? String(contentsOf: $0, encoding: .utf8) }.map { Part(head: head, text: $0) }
    }
  }
}

private struct Pages: View {
  let title: String, parts: [MoreView.Part]
  var body: some View {
    List(parts) { p in
      VStack(alignment: .leading, spacing: 4) {
        Text(p.head).font(.headline).foregroundStyle(Look.gold)
        Text(p.text).font(.body).textSelection(.enabled)
      }
    }
    .navigationTitle(title)
  }
}
