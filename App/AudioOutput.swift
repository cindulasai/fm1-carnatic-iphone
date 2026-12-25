// SPDX-License-Identifier: GPL-3.0-only
// The instrument's sound to the speaker, the headphones or whatever is plugged in, and back again after a phone call.
#if os(iOS)
import AVFoundation
import CoreAudio
import MediaPlayer
import UIKit

/// The audio thread calls this: it only reads the ring (fm1h_audio never locks or allocates).
private func makeSource(_ format: AVAudioFormat) -> AVAudioSourceNode {
  AVAudioSourceNode(format: format) { _, _, frames, list in
    let b = UnsafeMutableAudioBufferListPointer(list)
    guard b.count == 2, let l = b[0].mData?.assumingMemoryBound(to: Float.self),
          let r = b[1].mData?.assumingMemoryBound(to: Float.self) else { return kAudioUnitErr_FormatNotSupported }
    fm1h_audio(l, r, Int32(frames))
    return noErr
  }
}

@MainActor final class AudioOutput {
  private var engine = AVAudioEngine()
  private var wanted = false
  private var watching: [NSObjectProtocol] = []

  init() {
    let on = NotificationCenter.default
    let watch = { (name: Notification.Name, act: @escaping @MainActor (AudioOutput, Notification) -> Void) in
      self.watching.append(on.addObserver(forName: name, object: nil, queue: .main) { [weak self] note in
        MainActor.assumeIsolated { if let self { act(self, note) } }
      })
    }
    watch(AVAudioSession.interruptionNotification) { me, note in
      let kind = (note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt).flatMap(AVAudioSession.InterruptionType.init)
      if kind == .began { fm1h_pause(1) } else { me.restart() }
    }
    watch(.AVAudioEngineConfigurationChange) { me, note in   // headphones in or out, another sample rate
      if note.object as? AVAudioEngine === me.engine { me.restart() }
    }
    watch(AVAudioSession.mediaServicesWereResetNotification) { me, _ in me.restart() }
  }

  /// Play and stop from the lock screen, the headphones and the Control Centre.
  func remote(_ toggle: @escaping @MainActor (_ play: Bool?) -> Void) {
    let c = MPRemoteCommandCenter.shared()
    for (command, play) in [(c.playCommand, true as Bool?), (c.pauseCommand, false), (c.stopCommand, false), (c.togglePlayPauseCommand, nil)] {
      command.addTarget { _ in
        MainActor.assumeIsolated { toggle(play) }
        return .success
      }
    }
    for c in [c.nextTrackCommand, c.previousTrackCommand, c.changePlaybackPositionCommand] { c.isEnabled = false }
  }

  func nowPlaying(_ raga: String, _ playing: Bool) {
    MPNowPlayingInfoCenter.default().nowPlayingInfo = [
      MPMediaItemPropertyTitle: raga.capitalized, MPMediaItemPropertyArtist: "FM1 Carnatic",
      MPNowPlayingInfoPropertyIsLiveStream: true, MPNowPlayingInfoPropertyPlaybackRate: playing ? 1.0 : 0.0]
    MPNowPlayingInfoCenter.default().playbackState = playing ? .playing : .stopped
  }

  func start() { wanted = true; if !engine.isRunning { restart() } else { fm1h_pause(0) } }
  func stop() { wanted = false; fm1h_pause(1); engine.stop() }

  /// Everything afresh: the way back that works from every state.
  private func restart() {
    guard wanted else { return }
    engine.stop()
    engine = AVAudioEngine()
    let session = AVAudioSession.sharedInstance()
    do {
      try session.setCategory(.playback)
      try session.setPreferredIOBufferDuration(0.005)
      try session.setActive(true)
      let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2)!
      let source = makeSource(format)
      engine.attach(source)
      engine.connect(source, to: engine.mainMixerNode, format: format)
      // sound kept ready: two of the output's own blocks, at least 512 frames
      fm1h_lead(Int32(max(512, 2 * session.ioBufferDuration * 44_100)))
      fm1h_pause(0)
      try engine.start()
    } catch {
      // another app holds the sound (a call): tried again, and when it lets go
      DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in
        MainActor.assumeIsolated { if let self, self.wanted, !self.engine.isRunning { self.restart() } }
      }
    }
  }
}
#endif
