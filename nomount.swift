// Vetoes mounting of tiny (<2 MB) volumes while running, so macOS adds no service files. Exits with its parent.
import Foundation
import DiskArbitration
setvbuf(stdout, nil, _IONBF, 0)
let s = DASessionCreate(kCFAllocatorDefault)!
let cb: DADiskMountApprovalCallback = { disk, _ in
    let d = (DADiskCopyDescription(disk) as? [String: Any]) ?? [:]
    let size = (d[kDADiskDescriptionMediaSizeKey as String] as? NSNumber)?.int64Value ?? Int64.max
    if size < 2_000_000 {
        print("mount blocked: \(d[kDADiskDescriptionMediaBSDNameKey as String] ?? "?")")
        return Unmanaged.passRetained(DADissenterCreate(kCFAllocatorDefault, DAReturn(kDAReturnNotPermitted), nil))
    }
    return nil
}
DARegisterDiskMountApprovalCallback(s, nil, cb, nil)
DASessionScheduleWithRunLoop(s, CFRunLoopGetMain(), CFRunLoopMode.defaultMode.rawValue)
print("ready")
Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { _ in if getppid() == 1 { exit(0) } }
RunLoop.main.run()
