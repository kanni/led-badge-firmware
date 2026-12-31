import SwiftUI

/// The 48 bytes a creature is made of.
struct Creature: Equatable {
    let genome: [UInt8]

    init?(hex: some StringProtocol) {
        let digits = hex.compactMap(\.hexDigitValue)
        guard digits.count == 96, hex.count == 96 else { return nil }
        genome = stride(from: 0, to: 96, by: 2).map { UInt8(digits[$0] * 16 + digits[$0 + 1]) }
    }

    var generation: Int { Int(genome[1]) }

    var name: String {
        var out = [CChar](repeating: 0, count: 8)
        petview_name(genome, &out)
        return String(cString: out)
    }

    var oddities: [String] {
        let names = ["eyes all over", "eyes on stalks", "six arms", "a second head",
                     "glitches", "see-through", "a moon", "a loose head"]
        return (0..<5).compactMap { i in
            let n = Int(petview_oddity(genome, Int32(i)))
            return names.indices.contains(n) ? names[n] : nil
        }
    }
}

/// One creature that lives on the screen.
@MainActor
private final class Player: ObservableObject {
    private let view: OpaquePointer
    private var levels = [UInt8](repeating: 0, count: 44 * 11)
    private var last = Date.distantPast

    init(_ creature: Creature) {
        view = petview_new(creature.genome, UInt32.random(in: 1...UInt32.max))
        for _ in 0..<40 { petview_frame(view, &levels) }
    }

    deinit { petview_free(view) }

    func levels(at date: Date) -> [UInt8] {
        if date.timeIntervalSince(last) > 0.04 {
            last = date
            petview_frame(view, &levels)
        }
        return levels
    }
}

/// The display of a badge with a creature on it.
struct PetScreen: View {
    let creature: Creature
    @StateObject private var player: Player

    init(_ creature: Creature) {
        self.creature = creature
        _player = StateObject(wrappedValue: Player(creature))
    }

    private static let shades: [Color] = (0..<16).map { v in
        let k = 0.08 + 0.92 * Double(v) / 15
        return v == 0 ? Color(red: 0.12, green: 0.09, blue: 0.11)
            : Color(red: 0.24 + 0.76 * k, green: 0.05 + 0.36 * k * k, blue: 0.05 + 0.2 * k * k)
    }

    var body: some View {
        TimelineView(.animation(minimumInterval: 0.05)) { time in
            Canvas { context, size in
                let levels = player.levels(at: time.date)
                let step = size.width / 44, dot = step * 0.84
                var paths = [Path](repeating: Path(), count: 16)
                for i in levels.indices {
                    let x = CGFloat(i % 44) * step, y = CGFloat(i / 44) * step
                    let spot = CGRect(x: x + (step - dot) / 2, y: y + (step - dot) / 2,
                                      width: dot, height: dot)
                    if step > 6 {
                        paths[Int(levels[i])].addEllipse(in: spot)
                    } else {
                        paths[Int(levels[i])].addRect(spot)
                    }
                }
                for v in paths.indices { context.fill(paths[v], with: .color(Self.shades[v])) }
            }
        }
        .aspectRatio(4, contentMode: .fit)
        .padding(6)
        .background(Color(red: 0.06, green: 0.045, blue: 0.065))
        .clipShape(RoundedRectangle(cornerRadius: 8))
        .accessibilityElement()
        .accessibilityLabel("\(creature.name), generation \(creature.generation)")
    }
}
