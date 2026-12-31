import SwiftUI

private let sun = Color(red: 1, green: 0.79, blue: 0.11)
private let blaze = Color(red: 0.85, green: 0.2, blue: 0.06)

struct ContentView: View {
    @ObservedObject var store: BadgeStore

    var body: some View {
        NavigationStack {
            Group {
                if let badge = store.badges.first(where: { $0.id == store.selected }) ?? store.badges.first {
                    VStack(spacing: 0) {
                        if store.badges.count > 1 {
                            Picker("Badge", selection: Binding(get: { badge.id }, set: { store.selected = $0 })) {
                                ForEach(store.badges) { BadgeLabel(badge: $0).tag($0.id) }
                            }
                            .pickerStyle(.segmented)
                            .labelsHidden()
                            .padding([.horizontal, .top])
                        }
                        BadgeView(badge: badge, store: store).id(badge.id)
                    }
                } else {
                    ScrollView { ConnectView(bluetooth: store.bluetooth).padding(24).frame(maxWidth: 560) }
                        .frame(maxWidth: .infinity)
                }
            }
            .navigationTitle("Badge Pets")
        }
        .tint(blaze)
    }
}

private struct BadgeLabel: View {
    @ObservedObject var badge: Badge
    var body: some View { Text("\(badge.status?.name ?? "Badge") (\(badge.link.kind))") }
}

struct ConnectView: View {
    @ObservedObject var bluetooth: BluetoothWatcher

    var body: some View {
        VStack(alignment: .leading, spacing: 20) {
            #if os(macOS)
            VStack(alignment: .leading, spacing: 4) {
                Text("With a cable").font(.title2.bold())
                Text("Plug the badge into this Mac. It shows up here by itself.")
            }
            #endif
            VStack(alignment: .leading, spacing: 4) {
                Text("Over Bluetooth").font(.title2.bold())
                Text("Press KEY1 on the badge until it shows its stats, GEN and MET. Only then can it be reached.")
            }
            if let problem = bluetooth.problem {
                Label(problem, systemImage: "exclamationmark.triangle").foregroundStyle(blaze)
            } else if bluetooth.nearby.isEmpty {
                HStack(spacing: 10) {
                    ProgressView().controlSize(.small)
                    Text("Looking for badges").foregroundStyle(.secondary)
                }
            }
            ForEach(bluetooth.nearby.sorted { $0.name < $1.name }) { badge in
                Button { bluetooth.connect(badge) } label: {
                    HStack {
                        Text(badge.name).font(.headline)
                        Spacer()
                        if bluetooth.connecting == badge.id {
                            ProgressView().controlSize(.small)
                        } else {
                            Text(badge.signal > -55 ? "right here" : badge.signal > -75 ? "nearby" : "far away")
                                .foregroundStyle(.secondary)
                        }
                    }
                    .padding(6)
                }
                .buttonStyle(.bordered)
                .disabled(bluetooth.connecting != nil)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct BadgeView: View {
    @ObservedObject var badge: Badge
    @ObservedObject var store: BadgeStore
    @State private var asksReset = false
    @State private var asksText = false
    @State private var asksBadge = false
    @State private var text = ""

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 24) {
                switch badge.health {
                case .waiting:
                    HStack(spacing: 10) { ProgressView().controlSize(.small); Text("Asking the badge") }
                case .silent:
                    Problem("The badge does not answer",
                            "Is it running the newest Badge Pets firmware? Older builds do not know this app.")
                case .old:
                    Problem("This badge needs newer firmware",
                            "Flash the build that came with this app. Its pets survive that.")
                case .fine:
                    top
                    actions
                    generations
                    Details(badge: badge)
                }
            }
            .padding(20)
            .frame(maxWidth: 900, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
        .toolbar {
            Button("Add badge", systemImage: "plus") { asksBadge = true }
            if badge.link.kind == "Bluetooth" {
                Button("Disconnect", systemImage: "xmark.circle") { badge.link.close() }
            }
        }
        .sheet(isPresented: $asksBadge) {
            VStack(spacing: 20) {
                ConnectView(bluetooth: store.bluetooth)
                Button("Done") { asksBadge = false }.keyboardShortcut(.defaultAction)
            }
            .padding(24)
            .frame(minWidth: 320, idealWidth: 440)
            .onChange(of: store.badges.count) { _ in asksBadge = false }
        }
        .alert("Start this badge from scratch?", isPresented: $asksReset) {
            Button("Reset the badge", role: .destructive) { badge.reset() }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("All its generations are deleted and MET goes back to 0. Then its very first pet hatches again. This cannot be undone.")
        }
        .alert("Hatch a wild pet", isPresented: $asksText) {
            TextField("Any word or name", text: $text)
            Button("Hatch") { badge.newWild(from: text); text = "" }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("The same text always gives the same pet. Leave it empty for a random one.")
        }
    }

    @ViewBuilder private var top: some View {
        if let status = badge.status {
            VStack(alignment: .leading, spacing: 12) {
                if let now = badge.now {
                    PetScreen(now.creature).id(now.number).frame(maxWidth: 640)
                } else {
                    PetPlaceholder().frame(maxWidth: 640)
                }
                HStack(alignment: .firstTextBaseline, spacing: 12) {
                    Text(badge.isBusy ? "Hatching" : status.name).font(.largeTitle.bold())
                    if badge.isBusy {
                        ProgressView().controlSize(.small)
                    } else if badge.isLooking {
                        Text("looking for a mate").foregroundStyle(blaze)
                    }
                }
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 28) { facts(status) }
                    Grid(alignment: .leading, horizontalSpacing: 28, verticalSpacing: 10) {
                        GridRow { generation(status); children(status) }
                        GridRow { births(status); oddities }
                    }
                }
            }
        }
    }

    @ViewBuilder private func facts(_ s: Status) -> some View {
        generation(s); children(s); births(s); oddities
    }
    private func generation(_ s: Status) -> some View { Fact("Generation", s["gen"] == 255 ? "255+" : "\(s["gen"])") }
    private func children(_ s: Status) -> some View { Fact("Children (MET)", "\(s["met"])") }
    private func births(_ s: Status) -> some View { Fact("Pets so far", "\(s["born"])") }
    private var oddities: some View {
        let list = badge.now?.creature.oddities ?? []
        return Fact("Oddities", list.isEmpty ? "none yet" : list.joined(separator: ", "))
    }

    private var actions: some View {
        VStack(alignment: .leading, spacing: 10) {
            Flow(spacing: 8) {
                Button("Test mating") { badge.testMate() }
                    .buttonStyle(.borderedProminent)
                    .disabled(!badge.canChange)
                Button("New wild pet…") { asksText = true }.disabled(!badge.canChange)
                Menu("Set generation") {
                    ForEach([0, 6, 10, 20, 50, 100, 200], id: \.self) { n in
                        Button("Generation \(n)") { badge.setGeneration(n) }
                    }
                }
                .fixedSize()
                .disabled(!badge.canChange)
                Button("Next view") { badge.nextView() }.disabled(!badge.canChange)
                Button(badge.isLooking ? "Stop looking" : "Look for a mate") { badge.search() }
                    .disabled(badge.isBusy || badge.link.kind == "Bluetooth")
                Button("Reset badge…", role: .destructive) { asksReset = true }
                    .disabled(!badge.canChange)
            }
            .buttonStyle(.bordered)
            Text("Test mating has a child with a made-up stranger, so one badge is enough to climb generations.")
                .font(.callout).foregroundStyle(.secondary)
        }
    }

    private var generations: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Generations").font(.title2.bold())
            Text("The newest first. The badge keeps the last 32.").foregroundStyle(.secondary)
            LazyVGrid(columns: [GridItem(.adaptive(minimum: 150), spacing: 12)], spacing: 12) {
                ForEach(badge.history) { a in
                    VStack(alignment: .leading, spacing: 6) {
                        PetScreen(a.creature)
                        HStack(alignment: .firstTextBaseline) {
                            Text(a.creature.name).font(.headline)
                            Spacer()
                            if a.number == badge.now?.number {
                                Text("now").foregroundStyle(blaze)
                            } else {
                                Button("Bring back") { badge.bringBack(a) }
                                    .buttonStyle(.borderless)
                                    .disabled(!badge.canChange)
                            }
                        }
                        Text(a.creature.generation == 0 ? "No. \(a.number), wild"
                             : "No. \(a.number), gen. \(a.creature.generation)")
                            .foregroundStyle(.secondary)
                    }
                    .font(.callout)
                }
            }
        }
    }
}

private struct Details: View {
    @ObservedObject var badge: Badge
    @State private var open = false
    @State private var command = ""

    var body: some View {
        DisclosureGroup("Debugging", isExpanded: $open) {
            VStack(alignment: .leading, spacing: 12) {
                if let s = badge.status {
                    Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 6) {
                        row("Firmware", s.version)
                        row("Connected by", badge.link.kind)
                        row("Strongest badge heard", s["nearest"] == 0 ? "none" : "\(s["nearest"]) dBm")
                        row("Advertisements heard", "\(s["heard"])")
                        row("Radio errors", "\(s["errors"])")
                        row("Late frames", "\(s["late"])")
                        row("Memory never used", "\(s["ramfree"]) bytes")
                        row("Battery reading", "\(s["batt"])")
                    }
                }
                HStack {
                    TextField("Command, for example s", text: $command)
                        .textFieldStyle(.roundedBorder)
                        .autocorrectionDisabled()
                        #if os(iOS)
                        .textInputAutocapitalization(.never)
                        #endif
                        .onSubmit(send)
                    Button("Send", action: send).buttonStyle(.bordered).disabled(command.isEmpty)
                }
                if !badge.log.isEmpty {
                    Text(badge.log.suffix(40).joined(separator: "\n"))
                        .font(.system(.callout, design: .monospaced))
                        .textSelection(.enabled)
                        .frame(maxWidth: .infinity, alignment: .leading)
                }
            }
            .padding(.top, 10)
        }
        .font(.body)
    }

    private func row(_ name: String, _ value: String) -> some View {
        GridRow {
            Text(name).foregroundStyle(.secondary)
            Text(value).monospacedDigit()
        }
    }

    private func send() {
        guard !command.isEmpty else { return }
        badge.tell(command)
        command = ""
    }
}

private struct Fact: View {
    let name: String, value: String
    init(_ name: String, _ value: String) { self.name = name; self.value = value }
    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(name).font(.callout).foregroundStyle(.secondary)
            Text(value).font(.title3.weight(.semibold)).monospacedDigit()
        }
    }
}

private struct Problem: View {
    let title: String, text: String
    init(_ title: String, _ text: String) { self.title = title; self.text = text }
    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.title2.bold())
            Text(text)
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(sun.opacity(0.25), in: RoundedRectangle(cornerRadius: 12))
    }
}

private struct PetPlaceholder: View {
    var body: some View {
        RoundedRectangle(cornerRadius: 8)
            .fill(Color(red: 0.06, green: 0.045, blue: 0.065))
            .aspectRatio(4, contentMode: .fit)
            .overlay(Text("An egg").foregroundStyle(.white.opacity(0.6)))
    }
}

/// Buttons one after the other, in as many rows as it takes.
private struct Flow: Layout {
    var spacing: CGFloat

    private func place(_ views: Subviews, _ width: CGFloat) -> (points: [CGPoint], size: CGSize) {
        var points: [CGPoint] = [], x: CGFloat = 0, y: CGFloat = 0, row: CGFloat = 0, widest: CGFloat = 0
        for view in views {
            let size = view.sizeThatFits(.unspecified)
            if x > 0 && x + size.width > width {
                x = 0
                y += row + spacing
                row = 0
            }
            points.append(CGPoint(x: x, y: y))
            x += size.width + spacing
            row = max(row, size.height)
            widest = max(widest, x - spacing)
        }
        return (points, CGSize(width: widest, height: y + row))
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        place(subviews, proposal.width ?? .infinity).size
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (view, p) in zip(subviews, place(subviews, bounds.width).points) {
            view.place(at: CGPoint(x: bounds.minX + p.x, y: bounds.minY + p.y), proposal: .unspecified)
        }
    }
}
