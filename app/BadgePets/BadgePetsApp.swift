import SwiftUI

@main
struct BadgePetsApp: App {
    @StateObject private var store = BadgeStore()

    var body: some Scene {
        WindowGroup {
            ContentView(store: store)
                #if os(macOS)
                .frame(minWidth: 460, minHeight: 480)
                #endif
                #if DEBUG
                .task { await Trial.run(store) }
                #endif
        }
        #if os(macOS)
        .defaultSize(width: 860, height: 900)
        #endif
    }
}
