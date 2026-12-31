@preconcurrency import CoreBluetooth
import Foundation

/// A way to a badge. Commands and answers are lines, see src/console.c.
/// Everything happens on the main thread.
@MainActor
protocol Link: AnyObject {
    var kind: String { get }
    var onData: ((Data) -> Void)? { get set }
    var onClose: (() -> Void)? { get set }
    func send(_ data: Data)
    func close()
}

// MARK: - USB, on the Mac only: iPhones do not let apps talk to USB devices

#if os(macOS)
import IOKit.hid

@MainActor
final class USBLink: Link {
    let kind = "USB"
    var onData: ((Data) -> Void)?
    var onClose: (() -> Void)?
    private let device: IOHIDDevice
    private let buffer = UnsafeMutablePointer<UInt8>.allocate(capacity: 64)

    init?(_ device: IOHIDDevice) {
        self.device = device
        guard IOHIDDeviceOpen(device, IOOptionBits(kIOHIDOptionsTypeNone)) == kIOReturnSuccess else {
            buffer.deallocate()
            return nil
        }
        let me = Unmanaged.passUnretained(self).toOpaque()
        IOHIDDeviceRegisterInputReportCallback(device, buffer, 64, { me, _, _, _, _, bytes, length in
            guard let me else { return }
            let data = Data(bytes: bytes, count: length)
            MainActor.assumeIsolated {
                Unmanaged<USBLink>.fromOpaque(me).takeUnretainedValue().onData?(data)
            }
        }, me)
    }

    /// Reports have 64 bytes, filled up with zeros. A command fits into one.
    func send(_ data: Data) {
        var report = [UInt8](data.prefix(64))
        report += [UInt8](repeating: 0, count: 64 - report.count)
        IOHIDDeviceSetReport(device, kIOHIDReportTypeOutput, 0, report, 64)
    }

    func close() {
        // The buffer stays: a last report may still be on its way into it
        IOHIDDeviceRegisterInputReportCallback(device, buffer, 64, nil, nil)
        IOHIDDeviceClose(device, IOOptionBits(kIOHIDOptionsTypeNone))
    }
}

/// Tells when badges with this firmware are plugged in and out.
@MainActor
final class USBWatcher {
    private let manager = IOHIDManagerCreate(kCFAllocatorDefault, IOOptionBits(kIOHIDOptionsTypeNone))
    private var links: [(device: IOHIDDevice, link: USBLink)] = []
    private let found: (Link) -> Void

    init(found: @escaping (Link) -> Void) {
        self.found = found
        // The numbers are those of any badge of this kind, the name is ours
        IOHIDManagerSetDeviceMatching(manager, [
            kIOHIDVendorIDKey: 0x0416, kIOHIDProductIDKey: 0x5020,
            kIOHIDProductKey: "LED Badge Pets",
        ] as CFDictionary)
        let me = Unmanaged.passUnretained(self).toOpaque()
        IOHIDManagerRegisterDeviceMatchingCallback(manager, { me, _, _, device in
            guard let me else { return }
            MainActor.assumeIsolated {
                Unmanaged<USBWatcher>.fromOpaque(me).takeUnretainedValue().plugged(device)
            }
        }, me)
        IOHIDManagerRegisterDeviceRemovalCallback(manager, { me, _, _, device in
            guard let me else { return }
            MainActor.assumeIsolated {
                Unmanaged<USBWatcher>.fromOpaque(me).takeUnretainedValue().unplugged(device)
            }
        }, me)
        IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetMain(), CFRunLoopMode.commonModes.rawValue)
        IOHIDManagerOpen(manager, IOOptionBits(kIOHIDOptionsTypeNone))
    }

    private func plugged(_ device: IOHIDDevice) {
        guard !links.contains(where: { $0.device === device }), let link = USBLink(device) else { return }
        links.append((device, link))
        found(link)
    }

    private func unplugged(_ device: IOHIDDevice) {
        guard let i = links.firstIndex(where: { $0.device === device }) else { return }
        let link = links.remove(at: i).link
        link.close()
        link.onClose?()
    }
}
#endif

// MARK: - Bluetooth, while the badge shows its stats

/// The console as a serial port in the manner of Nordic's UART service.
private let uart = CBUUID(string: "6E400001-B5A3-F393-E0A9-E50E24DCCA9E")
private let toBadge = CBUUID(string: "6E400002-B5A3-F393-E0A9-E50E24DCCA9E")
private let fromBadge = CBUUID(string: "6E400003-B5A3-F393-E0A9-E50E24DCCA9E")

@MainActor
final class BluetoothLink: Link {
    let kind = "Bluetooth"
    var onData: ((Data) -> Void)?
    var onClose: (() -> Void)?
    fileprivate let peripheral: CBPeripheral
    fileprivate var writer: CBCharacteristic?
    private let hangUp: () -> Void

    fileprivate init(_ peripheral: CBPeripheral, hangUp: @escaping () -> Void) {
        self.peripheral = peripheral
        self.hangUp = hangUp
    }

    func send(_ data: Data) {
        guard let writer else { return }
        var rest = data[...]
        while !rest.isEmpty { // 20 bytes fit without asking for more
            peripheral.writeValue(Data(rest.prefix(20)), for: writer, type: .withResponse)
            rest = rest.dropFirst(20)
        }
    }

    func close() { hangUp() }
}

struct Nearby: Identifiable {
    let id: UUID
    var name: String
    var signal: Int
    var seen: Date
    fileprivate let peripheral: CBPeripheral
}

@MainActor
final class BluetoothWatcher: NSObject, ObservableObject {
    @Published private(set) var nearby: [Nearby] = []
    @Published private(set) var problem: String?
    @Published private(set) var connecting: UUID?
    private var central: CBCentralManager!
    private var links: [UUID: BluetoothLink] = [:]
    private var patience: Timer?
    private let found: (Link) -> Void

    init(found: @escaping (Link) -> Void) {
        self.found = found
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
        Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.forget() }
        }
    }

    func connect(_ badge: Nearby) {
        guard connecting == nil else { return }
        connecting = badge.id
        let peripheral = badge.peripheral
        links[badge.id] = BluetoothLink(peripheral) { [weak self] in
            self?.central.cancelPeripheralConnection(peripheral)
        }
        central.connect(peripheral)
        // CoreBluetooth itself would wait forever
        patience = Timer.scheduledTimer(withTimeInterval: 10, repeats: false) { [weak self] _ in
            MainActor.assumeIsolated { self?.central.cancelPeripheralConnection(peripheral) }
        }
    }

    private func forget() {
        nearby.removeAll { $0.seen.timeIntervalSinceNow < -5 && $0.id != connecting }
    }

    private func ended(_ peripheral: CBPeripheral) {
        if connecting == peripheral.identifier { done() }
        if let link = links.removeValue(forKey: peripheral.identifier) { link.onClose?() }
    }

    private func done() {
        connecting = nil
        patience?.invalidate()
    }
}

// The manager was told to call on the main queue
extension BluetoothWatcher: CBCentralManagerDelegate, CBPeripheralDelegate {
    nonisolated func centralManagerDidUpdateState(_ central: CBCentralManager) {
        MainActor.assumeIsolated {
            switch central.state {
            case .poweredOn:
                problem = nil
                central.scanForPeripherals(withServices: [uart],
                                           options: [CBCentralManagerScanOptionAllowDuplicatesKey: true])
            case .poweredOff: problem = "Bluetooth is switched off."
            case .unauthorized: problem = "Allow Bluetooth for this app in the settings."
            case .unsupported: problem = "There is no Bluetooth here."
            default: break
            }
        }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                                    advertisementData: [String: Any], rssi: NSNumber) {
        let name = advertisementData[CBAdvertisementDataLocalNameKey] as? String
        MainActor.assumeIsolated {
            // Other things speak this protocol as well. Ours are called "Pet ..."
            guard let name, name.hasPrefix("Pet ") else {
                if let i = nearby.firstIndex(where: { $0.id == peripheral.identifier }) {
                    nearby[i].seen = Date()
                }
                return
            }
            let badge = Nearby(id: peripheral.identifier, name: String(name.dropFirst(4)),
                               signal: rssi.intValue, seen: Date(), peripheral: peripheral)
            if let i = nearby.firstIndex(where: { $0.id == badge.id }) {
                nearby[i] = badge
            } else {
                nearby.append(badge)
            }
        }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        MainActor.assumeIsolated {
            peripheral.delegate = self
            peripheral.discoverServices([uart])
        }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral,
                                    error: Error?) {
        MainActor.assumeIsolated { ended(peripheral) }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral,
                                    error: Error?) {
        MainActor.assumeIsolated { ended(peripheral) }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        for service in peripheral.services ?? [] where service.uuid == uart {
            peripheral.discoverCharacteristics([toBadge, fromBadge], for: service)
        }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService,
                                error: Error?) {
        MainActor.assumeIsolated {
            for c in service.characteristics ?? [] {
                if c.uuid == toBadge { links[peripheral.identifier]?.writer = c }
                if c.uuid == fromBadge { peripheral.setNotifyValue(true, for: c) }
            }
        }
    }

    /// The badge can answer from now on
    nonisolated func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor c: CBCharacteristic,
                                error: Error?) {
        MainActor.assumeIsolated {
            guard error == nil, let link = links[peripheral.identifier], link.writer != nil else {
                central.cancelPeripheralConnection(peripheral)
                return
            }
            done()
            nearby.removeAll { $0.id == peripheral.identifier }
            found(link)
        }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor c: CBCharacteristic, error: Error?) {
        guard let data = c.value else { return }
        MainActor.assumeIsolated { links[peripheral.identifier]?.onData?(data) }
    }
}
