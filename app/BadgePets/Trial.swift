#if DEBUG
import SwiftUI

/// Runs the app against test/badge_host.c, which is a badge on a computer:
///   BadgePets --pty /dev/ttys004               just connects
///   BadgePets --pty /dev/ttys004 --trial DIR   tries everything, leaves
///                                              pictures (Mac only) in DIR
@MainActor
enum Trial {
    static func run(_ store: BadgeStore) async {
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: "--pty"), i + 1 < args.count, let link = PtyLink(args[i + 1]) else { return }
        store.add(link)
        guard let t = args.firstIndex(of: "--trial"), t + 1 < args.count else { return }
        let dir = args[t + 1], badge = store.badges[0]

        await expect("the first pet") { badge.history.count == 1 && badge.canChange }
        for n in 2...4 {
            badge.testMate()
            await expect("birth \(n)") { badge.history.count == n && badge.canChange }
        }
        check(badge.status?["met"] == 3 && badge.status?["gen"] == 3, "three generations")
        badge.setGeneration(200)
        await expect("generation 200") { badge.now?.creature.generation == 200 && badge.history.count == 5 }
        check(badge.now?.creature.oddities.count == 5, "five oddities")
        badge.setGeneration(20)
        await expect("generation 20") { badge.now?.creature.generation == 20 }
        try? await Task.sleep(nanoseconds: 1_000_000_000)
        picture(dir + "/app.png")
        let first = badge.history.last!
        badge.bringBack(first)
        await expect("the first one is back") {
            badge.now?.creature == first.creature && badge.history.count == 7 && badge.canChange
        }
        badge.tell("s")
        await expect("the console") { badge.log.last?.hasPrefix("pets ") == true }
        badge.reset()
        await expect("a fresh start") {
            badge.history.count == 1 && badge.history[0].number == 1 && badge.status?["met"] == 0 && badge.canChange
        }
        check(badge.now?.creature == first.creature, "the same first pet as before")
        print("app: ok")
        fflush(stdout)
        exit(0)
    }

    private static func expect(_ what: String, _ condition: () -> Bool) async {
        for _ in 0..<300 {
            if condition() { return print("app: \(what)") }
            try? await Task.sleep(nanoseconds: 100_000_000)
        }
        check(false, what)
    }

    private static func check(_ ok: Bool, _ what: String) {
        if ok { return }
        print("app: FAILED: \(what)")
        fflush(stdout)
        exit(1)
    }

    private static func picture(_ path: String) {
        #if os(macOS)
        guard let view = NSApp.windows.first(where: { $0.isVisible })?.contentView,
              let bitmap = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return }
        view.cacheDisplay(in: view.bounds, to: bitmap)
        try? bitmap.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
        #endif
    }
}

@MainActor
private final class PtyLink: Link {
    let kind = "a test"
    var onData: ((Data) -> Void)?
    var onClose: (() -> Void)?
    private let file: Int32
    private var source: DispatchSourceRead?

    init?(_ path: String) {
        file = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK)
        guard file >= 0 else {
            print("app: cannot open \(path)")
            return nil
        }
        let source = DispatchSource.makeReadSource(fileDescriptor: file, queue: .main)
        source.setEventHandler { [weak self, file] in
            var bytes = [UInt8](repeating: 0, count: 512)
            let n = read(file, &bytes, bytes.count)
            MainActor.assumeIsolated {
                if n > 0 { self?.onData?(Data(bytes.prefix(n))) } else if n == 0 { self?.close() }
            }
        }
        source.resume()
        self.source = source
    }

    func send(_ data: Data) {
        _ = data.withUnsafeBytes { write(file, $0.baseAddress, $0.count) }
    }

    func close() {
        source?.cancel()
        source = nil
        onClose?()
    }
}
#endif
