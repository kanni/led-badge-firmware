import Foundation

/// The answer to the command "s".
struct Status: Equatable {
    var version = "", name = ""
    var numbers: [String: Int] = [:]

    init?(_ line: String) {
        let words = line.split(separator: " ")
        guard words.count > 3, words[0] == "pets" else { return nil }
        version = String(words[1])
        name = String(words[2])
        for word in words.dropFirst(3) {
            let pair = word.split(separator: "=")
            if pair.count == 2 { numbers[String(pair[0])] = Int(pair[1]) }
        }
    }

    subscript(_ key: String) -> Int { numbers[key] ?? 0 }
}

struct Ancestor: Identifiable, Equatable {
    let number: Int // 1 is the first one since the badge was reset
    let met: Int
    let creature: Creature
    var id: Int { number }

    /// From the answer to "h": h back number met genome
    init?(_ line: String) {
        let words = line.split(separator: " ")
        guard words.count == 5, words[0] == "h", let number = Int(words[2]), let met = Int(words[3]),
              let creature = Creature(hex: words[4]) else { return nil }
        self.number = number
        self.met = met
        self.creature = creature
    }
}

/// A badge that is connected.
@MainActor
final class Badge: ObservableObject, Identifiable {
    enum Health { case waiting, fine, silent, old }

    @Published private(set) var status: Status?
    @Published private(set) var health = Health.waiting
    @Published private(set) var history: [Ancestor] = [] // the newest first
    @Published private(set) var log: [String] = []
    nonisolated let id = UUID()
    let link: Link

    private var queue: [(command: String, show: Bool, done: (String?) -> Void)] = []
    private var waiting = false, turn = 0, unanswered = 0
    private var received = Data()
    private var clock: Timer?
    private var loading = false

    init(_ link: Link) {
        self.link = link
        link.onData = { [weak self] in self?.receive($0) }
        clock = Timer.scheduledTimer(withTimeInterval: 0.7, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.look() }
        }
        look()
    }

    func close() {
        clock?.invalidate()
        link.close()
    }

    var now: Ancestor? { history.first }
    var isBusy: Bool { status?["busy"] == 1 }
    var isLooking: Bool { status?["looking"] == 1 }
    var canChange: Bool { health == .fine && !isBusy && !isLooking }

    // MARK: What it can be told

    func testMate() { tell("t") }
    func newWild(from text: String) { tell(text.isEmpty ? "n" : "n " + Self.plain(text)) }
    func setGeneration(_ n: Int) { tell("a \(n)") }
    func search() { tell("m") }
    func nextView() { tell("v") }
    func bringBack(_ a: Ancestor) {
        guard let newest = history.first else { return }
        tell("b \(newest.number - a.number)")
    }
    func reset() { tell("reset") }

    /// For the console: any command
    func tell(_ command: String) {
        ask(Self.plain(command), show: true) { [weak self] _ in self?.look() }
    }

    /// The badge takes 63 bytes, and a line is a line
    private static func plain(_ text: String) -> String {
        var line = text.replacingOccurrences(of: "\n", with: " ").replacingOccurrences(of: "\r", with: " ")
        while line.utf8.count > 60 { line.removeLast() }
        return line
    }

    // MARK: Looking after it

    private func look() {
        guard !queue.contains(where: { $0.command == "s" }) else { return }
        ask("s") { [weak self] line in
            guard let self, let line else { return }
            guard let status = Status(line), status["proto"] == 2 else {
                self.health = .old
                return
            }
            self.health = .fine
            if status != self.status { self.status = status }
            if status["born"] == 0 { self.history = [] }
            if status["born"] != self.history.first?.number ?? 0 { self.load() }
        }
    }

    /// Fetches what is new, up to the first one that is known already.
    private func load() {
        guard !loading else { return }
        loading = true
        var fresh: [Ancestor] = []
        func next(_ back: Int) {
            ask("h \(back)") { [weak self] line in
                guard let self else { return }
                guard let line else { // no answer: again at the next look
                    self.loading = false
                    return
                }
                let a = Ancestor(line)
                if let a, !self.history.contains(a), back < 32 {
                    // Another birth in between shifts all of them by one
                    if fresh.last?.number != a.number { fresh.append(a) }
                    next(back + 1)
                    return
                }
                let joins = a.map { old in fresh.last.map { $0.number == old.number + 1 } ?? true } ?? false
                self.history = Array((fresh + (joins ? self.history.filter { $0.number <= a!.number } : [])).prefix(32))
                self.loading = false
            }
        }
        next(0)
    }

    // MARK: One question at a time, one line each

    private func ask(_ command: String, show: Bool = false, _ done: @escaping (String?) -> Void) {
        if show { // before the routine questions
            let i = queue.firstIndex { !$0.show } ?? queue.count
            queue.insert((command, show, done), at: waiting ? max(i, 1) : i)
        } else {
            queue.append((command, show, done))
        }
        pump()
    }

    private func pump() {
        guard !waiting, let first = queue.first else { return }
        waiting = true
        turn += 1
        received = Data()
        link.send(Data((first.command + "\n").utf8))
        let mine = turn
        DispatchQueue.main.asyncAfter(deadline: .now() + 2) { [weak self] in
            MainActor.assumeIsolated {
                guard let self, self.waiting, self.turn == mine else { return }
                self.unanswered += 1
                if self.unanswered >= 3 { self.health = .silent }
                self.answered(nil)
            }
        }
    }

    private func receive(_ data: Data) {
        for byte in data {
            if byte == 10 {
                let line = String(decoding: received, as: UTF8.self)
                received = Data()
                if waiting {
                    unanswered = 0
                    answered(line)
                }
            } else if byte != 0 && byte != 13 {
                received.append(byte)
            }
        }
    }

    private func answered(_ line: String?) {
        let first = queue.removeFirst()
        waiting = false
        if first.show {
            log.append("› " + first.command)
            log.append(line ?? "(no answer)")
            log = log.suffix(200)
        }
        first.done(line)
        pump()
    }
}

@MainActor
final class BadgeStore: ObservableObject {
    @Published private(set) var badges: [Badge] = []
    @Published var selected: Badge.ID?
    private(set) var bluetooth: BluetoothWatcher!
    #if os(macOS)
    private var usb: USBWatcher!
    #endif

    init() {
        bluetooth = BluetoothWatcher { [weak self] in self?.add($0) }
        #if os(macOS)
        usb = USBWatcher { [weak self] in self?.add($0) }
        #endif
    }

    func add(_ link: Link) {
        let badge = Badge(link)
        badges.append(badge)
        selected = selected ?? badge.id
        link.onClose = { [weak self, weak badge] in
            guard let self, let badge else { return }
            badge.close()
            self.badges.removeAll { $0.id == badge.id }
            if self.selected == badge.id { self.selected = self.badges.first?.id }
        }
    }
}
