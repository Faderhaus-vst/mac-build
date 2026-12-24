// Setzt das Standardgerät: swift default-device.swift input|output "<Name>"  (nur für Tests auf den Bau-Rechnern)
import CoreAudio
import Foundation
let want = CommandLine.arguments[2]
func address(_ s: AudioObjectPropertySelector) -> AudioObjectPropertyAddress { AudioObjectPropertyAddress(mSelector: s, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain) }
let system = AudioObjectID(kAudioObjectSystemObject)
var a = address(kAudioHardwarePropertyDevices), size: UInt32 = 0
AudioObjectGetPropertyDataSize(system, &a, 0, nil, &size)
var ids = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
AudioObjectGetPropertyData(system, &a, 0, nil, &size, &ids)
var done = false
for var id in ids {
    var n = address(kAudioObjectPropertyName), name: Unmanaged<CFString>?, s = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
    AudioObjectGetPropertyData(id, &n, 0, nil, &s, &name)
    let text = name.map { $0.takeRetainedValue() as String } ?? "?"
    print("Gerät:", text)
    if text == want {
        var d = address(CommandLine.arguments[1] == "input" ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice)
        done = AudioObjectSetPropertyData(system, &d, 0, nil, UInt32(MemoryLayout<AudioDeviceID>.size), &id) == noErr
    }
}
exit(done ? 0 : 1)
