// SPDX-License-Identifier: GPL-3.0-only
// One interface for every iPhone and iPad: the arrangement follows the space there is, not the model.
import SwiftUI

struct ScreenView: View {
  @ObservedObject var screen: ScreenModel
  let panel: Panel
  var body: some View {
    Group {
      if let i = screen.image { Image(decorative: i, scale: 1).resizable().interpolation(.medium) } else { Color.black }
    }
    .aspectRatio(1, contentMode: .fit)
    .clipShape(RoundedRectangle(cornerRadius: 14))
    .overlay(RoundedRectangle(cornerRadius: 14).strokeBorder(Look.edge, lineWidth: 2))
    .accessibilityElement()
    .accessibilityLabel("FM-1 screen")
    .accessibilityValue(panel.controls.filter { !$0.value.isEmpty }.map { "\($0.name) \($0.value)".capitalized }.joined(separator: ", "))
  }
}

struct RootView: View {
  @ObservedObject var engine: Engine
  @State private var picking: Control?
  @State var tab = Tab.controls
  @State var more = false
  enum Tab: String, CaseIterable { case controls = "Controls", keys = "Keys", pages = "Pages" }
  private let gap: CGFloat = 8
  private var panel: Panel { engine.panel }

  var body: some View {
    GeometryReader { g in
      let s = CGSize(width: g.size.width - 2 * gap, height: g.size.height - 2 * gap)
      Group {
        if s.width > s.height { s.height < 520 ? AnyView(phoneAcross(s)) : AnyView(tabletAcross(s)) }
        else { s.width < 600 ? AnyView(phoneUpright(s)) : AnyView(tabletUpright(s)) }
      }
      .padding(gap)
    }
    .background(Look.ink.ignoresSafeArea())
    .sheet(item: $picking) { PickList(engine: engine, control: $0) }
    .sheet(isPresented: $more) { MoreView(engine: engine) { picking = $0 } }
    .overlay(alignment: .bottom) {
      if let n = engine.notice {
        Text(n).font(.subheadline.weight(.semibold)).foregroundStyle(Look.ink).padding(.horizontal, 16).padding(.vertical, 10)
          .background(Look.gold, in: Capsule()).padding(.bottom, 24).allowsHitTesting(false)
          .transition(.opacity)
      }
    }
    .animation(.easeOut(duration: 0.2), value: engine.notice)
  }

  // MARK: arrangements

  private func phoneUpright(_ s: CGSize) -> some View {
    VStack(spacing: gap) {
      ScreenView(screen: engine.screen, panel: panel).frame(maxHeight: min(s.width, s.height * 0.44))
      HStack(spacing: gap) {
        PageKey(engine: engine, button: .home, panel: panel).frame(width: 72)
        PlayKey(engine: engine, playing: panel.playing)
        PageKey(engine: engine, button: .save, panel: panel).frame(width: 72)
      }
      .frame(height: 56)
      tabs(Tab.allCases)
      Group {
        switch tab {
        case .controls:
          VStack(spacing: gap) {
            tile(Enc.raga)
            pair(Enc.tala, Enc.stage)
            pair(Enc.k4, Enc.k1)
            pair(Enc.k2, Enc.k3)
            VolumeTile(engine: engine)
          }
        case .keys: keys(rows: 2)
        case .pages: pages(columns: 3, more: false)
        }
      }
      .frame(maxHeight: .infinity)
    }
  }

  private func phoneAcross(_ s: CGSize) -> some View {
    let low = max(104, s.height * 0.30), side = s.height - low - gap
    return VStack(spacing: gap) {
      HStack(spacing: gap) {
        column([Enc.raga, Enc.tala, Enc.stage, Enc.k4])
        ScreenView(screen: engine.screen, panel: panel).frame(width: side, height: side)
        VStack(spacing: gap) {
          tile(Enc.k1)
          tile(Enc.k2)
          tile(Enc.k3)
          VolumeTile(engine: engine)
        }
      }
      HStack(spacing: gap) {
        VStack(spacing: 4) {
          SwiftUI.Button { tab = tab == .pages ? .keys : .pages } label: {
            VStack(spacing: 2) {
              Image(systemName: tab == .pages ? "pianokeys" : "square.grid.2x2")
              Text(tab == .pages ? "Keys" : "Pages").font(.caption.weight(.semibold))
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .foregroundStyle(Look.ivory).background(Look.plum, in: RoundedRectangle(cornerRadius: 12))
          }
          .buttonStyle(.plain)
          PageKey(engine: engine, button: .home, panel: panel)
        }
        .frame(width: 64)
        if tab == .pages { pages(columns: 6, Button.pages + [.save]) } else { keys(rows: 1) }
        PlayKey(engine: engine, playing: panel.playing).frame(width: 92)
      }
      .frame(height: low)
    }
  }

  private func tabletAcross(_ s: CGSize) -> some View {
    let side = min(s.height * 0.56, s.width * 0.44)
    return VStack(spacing: gap) {
      HStack(spacing: gap) {
        column([Enc.raga, Enc.tala, Enc.stage, Enc.k4])
        ScreenView(screen: engine.screen, panel: panel).frame(width: side, height: side)
        VStack(spacing: gap) {
          tile(Enc.k1)
          tile(Enc.k2)
          tile(Enc.k3)
          VolumeTile(engine: engine)
        }
      }
      .frame(height: side)
      HStack(spacing: gap) {
        PlayKey(engine: engine, playing: panel.playing).frame(width: 150)
        PageKey(engine: engine, button: .home, panel: panel)
        PageKey(engine: engine, button: .save, panel: panel)
        ForEach(Button.pages) { PageKey(engine: engine, button: $0, panel: panel) }
        moreKey
      }
      .frame(height: 68)
      keys(rows: 1)
    }
  }

  private func tabletUpright(_ s: CGSize) -> some View {
    let side = min(s.width * 0.58, s.height * 0.42)
    return VStack(spacing: gap) {
      HStack(spacing: gap) {
        ScreenView(screen: engine.screen, panel: panel).frame(width: side, height: side)
        VStack(spacing: gap) {
          column([Enc.raga, Enc.tala, Enc.stage, Enc.k4])
          PlayKey(engine: engine, playing: panel.playing)
        }
      }
      .frame(height: side)
      HStack(spacing: gap) { tile(Enc.k1); tile(Enc.k2); tile(Enc.k3) }.frame(height: 72)
      HStack(spacing: gap) {
        PageKey(engine: engine, button: .home, panel: panel).frame(width: 96)
        VolumeTile(engine: engine)
        PageKey(engine: engine, button: .save, panel: panel).frame(width: 96)
      }
      .frame(height: 68)
      pages(columns: 5).frame(height: 144)
      keys(rows: 2)
    }
  }

  // MARK: pieces

  private func tile(_ i: Int) -> some View { ControlTile(engine: engine, control: panel.controls[i]) { picking = $0 } }
  private func pair(_ a: Int, _ b: Int) -> some View { HStack(spacing: gap) { tile(a); tile(b) } }
  private func column(_ list: [Int]) -> some View { VStack(spacing: gap) { ForEach(list, id: \.self) { tile($0) } } }

  private func tabs(_ all: [Tab]) -> some View {
    HStack(spacing: 4) {
      ForEach(all, id: \.self) { t in
        SwiftUI.Button { tab = t } label: {
          Text(t.rawValue).font(.subheadline.weight(.semibold)).frame(maxWidth: .infinity, minHeight: 40)
            .foregroundStyle(tab == t ? Look.ink : Look.ivory)
            .background(tab == t ? Look.gold : .clear, in: RoundedRectangle(cornerRadius: 10))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(tab == t ? .isSelected : [])
      }
      SwiftUI.Button { more = true } label: {
        Image(systemName: "ellipsis").font(.headline).foregroundStyle(Look.sand).frame(width: 48).frame(minHeight: 40).contentShape(Rectangle())
      }
      .buttonStyle(.plain)
      .accessibilityLabel("More")
    }
    .padding(3).background(Look.tile, in: RoundedRectangle(cornerRadius: 13))
  }

  private var moreKey: some View {
    SwiftUI.Button { more = true } label: {
      VStack(spacing: 2) {
        Image(systemName: "ellipsis")
        Text("More").font(.caption.weight(.semibold)).lineLimit(1).minimumScaleFactor(0.6)
      }
      .frame(maxWidth: .infinity, maxHeight: .infinity)
      .foregroundStyle(Look.sand).background(Look.tile, in: RoundedRectangle(cornerRadius: 12))
    }
    .buttonStyle(.plain)
  }

  private func pages(columns n: Int, _ all: [Button] = Button.pages, more: Bool = true) -> some View {
    let count = all.count + (more ? 1 : 0), rows = (count + n - 1) / n
    return VStack(spacing: gap) {
      ForEach(0..<rows, id: \.self) { r in
        HStack(spacing: gap) {
          ForEach(0..<n, id: \.self) { c in
            let i = r * n + c
            if i < all.count { PageKey(engine: engine, button: all[i], panel: panel) }
            else if more, i == all.count { moreKey }
            else { Color.clear }
          }
        }
      }
    }
  }

  private func keys(rows: Int) -> some View {
    HStack(spacing: gap) {
      VStack(spacing: gap) {
        PageKey(engine: engine, button: .octUp, panel: panel)
        PageKey(engine: engine, button: .octDown, panel: panel)
      }
      .frame(width: 58)
      KeyPad(engine: engine, panel: panel, rows: rows)
    }
  }
}
