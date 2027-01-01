// menu.swift OUT.rgba PREVIEW.png [BACK.png]: the scene pause in Kingdom Hearts II's manner, drawn by hand at the top screen's own pixels: one 256 x 128 sheet of parts
import AppKit
let a = CommandLine.arguments
func col(_ h: Int, _ al: CGFloat = 1) -> NSColor { NSColor(deviceRed: CGFloat(h >> 16) / 255, green: CGFloat(h >> 8 & 255) / 255, blue: CGFloat(h & 255) / 255, alpha: al) }
func sheet(_ w: Int, _ h: Int, _ f: () -> Void) -> NSBitmapImageRep {
    let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: w * 4, bitsPerPixel: 32)!
    NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r)
    let t = NSAffineTransform(); t.translateX(by: 0, yBy: CGFloat(h)); t.scaleX(by: 1, yBy: -1); t.concat() // y down
    f(); NSGraphicsContext.current!.flushGraphics(); NSGraphicsContext.restoreGraphicsState(); return r
}
func shift(_ x: CGFloat, _ y: CGFloat, _ skew: CGFloat = 0, _ f: () -> Void) {
    NSGraphicsContext.saveGraphicsState(); let t = NSAffineTransform(); t.transformStruct = NSAffineTransformStruct(m11: 1, m12: 0, m21: -skew, m22: 1, tX: x, tY: y); t.concat(); f(); NSGraphicsContext.restoreGraphicsState()
}
func fadeLine(_ x0: CGFloat, _ x1: CGFloat, _ y: CGFloat, _ th: CGFloat, _ c: NSColor, _ stops: [(CGFloat, CGFloat)]) {
    let g = NSGradient(colors: stops.map { c.withAlphaComponent($0.1 * c.alphaComponent) }, atLocations: stops.map { $0.0 }, colorSpace: .deviceRGB)!
    g.draw(in: NSRect(x: x0, y: y - th / 2, width: x1 - x0, height: th), angle: 0)
}
typealias Pt = (CGFloat, CGFloat)
func strokes(_ ls: [[Pt]], _ r: CGFloat, closed: Bool = false) -> [NSBezierPath] { // lines with round corners; y up from the baseline
    ls.map { l in
        let p = NSBezierPath(); let q = l.map { NSPoint(x: $0.0, y: -$0.1) }
        if l.count > 3 && l.first! == l.last! { // closed
            let m = NSPoint(x: (q[0].x + q[1].x) / 2, y: (q[0].y + q[1].y) / 2); p.move(to: m)
            for i in 1..<q.count { p.appendArc(from: q[i], to: i + 1 < q.count ? q[i + 1] : q[1], radius: r) }
            p.close()
        } else { p.move(to: q[0]); for i in 1..<q.count { if i + 1 < q.count { p.appendArc(from: q[i], to: q[i + 1], radius: r) } else { p.line(to: q[i]) } } }
        return p
    }
}
let H: CGFloat = 8.4, X: CGFloat = 6.2
let glyph: [Character: (CGFloat, [[Pt]])] = [
 "C": (5.2, [[(5.2, H - 1.8), (5.2, H), (0, H), (0, 0), (5.2, 0), (5.2, 1.8)]]),
 "S": (5.2, [[(5.2, H - 1.4), (5.2, H), (0, H), (0, 4.4), (5.2, 4.4), (5.2, 0), (0, 0), (0, 1.4)]]),
 "o": (4.6, [[(0, 0), (0, X), (4.6, X), (4.6, 0), (0, 0)]]), "n": (4.6, [[(0, 0), (0, X), (4.6, X), (4.6, 0)]]),
 "t": (3.4, [[(1.2, H - 0.2), (1.2, 0), (3.6, 0)], [(-0.4, X), (3.6, X)]]), "i": (0, [[(0, 0), (0, X)], [(0, H - 0.5), (0, H + 0.2)]]),
 "u": (4.6, [[(0, X), (0, 0), (4.6, 0), (4.6, X)]]), "e": (4.6, [[(4.6, 0), (0, 0), (0, X), (4.6, X), (4.6, 3), (0, 3)]]),
 "k": (4.2, [[(0, 0), (0, H + 0.2)], [(4.2, X), (0.6, 3.1), (4.4, 0)]]), "p": (4.6, [[(0, -2.4), (0, X), (4.6, X), (4.6, 0), (0, 0)]]),
 "c": (4.4, [[(4.4, X), (0, X), (0, 0), (4.4, 0)]])]
func word(_ s: String) -> (CGFloat, () -> Void) {
    var x: CGFloat = 0, parts: [(CGFloat, [NSBezierPath])] = []
    for c in s { if c == " " { x += 4.4; continue }; let g = glyph[c]!; parts.append((x, strokes(g.1, 1.3))); x += g.0 + 2.55 }
    return (x - 2.55, {
        for (pass, w, c) in [(0, CGFloat(3.4), col(0x000000, 0.55)), (1, CGFloat(1.45), col(0xFFFFFF))] { _ = pass
            for (x, ps) in parts { shift(x, 0) { for p in ps { p.lineWidth = w; p.lineCapStyle = .butt; p.lineJoinStyle = .round; if w > 2 { p.lineCapStyle = .round }; c.setStroke(); p.stroke() } } } }
    })
}
func pill(_ on: Bool) { // 200 x 18, the button 124 x 15 in its middle
    let r = NSBezierPath(roundedRect: NSRect(x: 38.5, y: 1.5, width: 123, height: 15), xRadius: 5.6, yRadius: 5.6)
    let c = on ? col(0xE84028) : col(0x2020C8)
    fadeLine(2, 38, 9, 1.4, c, [(0, 0), (1, 0.95)]); fadeLine(162, 198, 9, 1.4, c, [(0, 0.95), (1, 0)])
    if on { let g = NSBezierPath(roundedRect: NSRect(x: 37, y: 0, width: 126, height: 18), xRadius: 7, yRadius: 7); col(0xFF3010, 0.22).setFill(); g.fill() }
    NSGradient(colors: on ? [col(0x5A0C06, 0.92), col(0x140202, 0.92), col(0x3A0805, 0.92)] : [col(0x05051E, 0.86), col(0x000004, 0.86), col(0x04041A, 0.86)])!.draw(in: r, angle: 90)
    r.lineWidth = on ? 1.7 : 1.4; c.setStroke(); r.stroke()
}
func hand() { // 26 x 17: the white glove, its finger to the right
    func oval(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat) -> NSBezierPath { NSBezierPath(roundedRect: NSRect(x: x, y: y, width: w, height: h), xRadius: min(w, h) / 2, yRadius: min(w, h) / 2) }
    let cuff = oval(0.8, 3.2, 5.2, 9.6), palm = oval(4, 2.6, 11.2, 11), finger = oval(10.5, 4.2, 14.2, 4.6), thumb = NSBezierPath()
    thumb.append(oval(7.2, 1, 8.2, 4))
    let curled = [oval(9.6, 8, 7.4, 3.6), oval(8.8, 10.6, 6.8, 3.5), oval(7.8, 12.8, 5.6, 3.1)]
    let all = [cuff, palm, thumb] + curled.reversed() + [finger]
    for p in all { p.lineWidth = 1.5; col(0x202028, 0.95).setStroke(); p.stroke() }
    for p in all { NSGradient(colors: [col(0xFFFFFF), col(0xE4E6EE), col(0xA9AEC0)])!.draw(in: p, angle: 90); p.lineWidth = 0.45; col(0x70748A, 0.9).setStroke(); p.stroke() }
}
func header() { // 200 x 26
    NSGradient(colors: [col(0, 0), col(0, 0.62), col(0, 0.62), col(0, 0)], atLocations: [0, 0.3, 0.7, 1], colorSpace: .deviceRGB)!.draw(in: NSRect(x: 0, y: 3, width: 200, height: 19), angle: 0)
    for y: CGFloat in [3, 22] { fadeLine(4, 196, y, 1.5, col(0x5A48E6), [(0, 0), (0.28, 0.95), (0.72, 0.95), (1, 0)]); fadeLine(40, 160, y, 0.7, col(0xB4A8FF), [(0, 0), (0.5, 0.9), (1, 0)]) }
    let h: CGFloat = 8.2, w: CGFloat = 10.6
    let P: [[[Pt]]] = [[[(0, -1.2), (0, h), (w, h), (w, 3.4), (2.6, 3.4)]], [[(0, -1.2), (0, h), (w, h), (w, -1.2)], [(2.4, 3.2), (w, 3.2)]], [[(0, h + 1.2), (0, 0), (w, 0), (w, h + 1.2)]],
                       [[(w + 0.8, h), (0, h), (0, 4.1), (w, 4.1), (w, 0), (-0.8, 0)]], [[(w + 0.6, h), (0, h), (0, 0), (w + 0.6, 0)], [(2.4, 4.1), (w - 0.6, 4.1)]]]
    let step = w + 5.4, x0 = 100 - (step * 5 - 5.4) / 2 - 1.2
    for (th, c) in [(CGFloat(4.4), 0x1A0E02), (CGFloat(2.7), 0xF6B02E)] {
        for (i, g) in P.enumerated() { shift(x0 + CGFloat(i) * step, 16.6, 0.34) { for p in strokes(g, 1.0) { p.lineWidth = th; p.lineJoinStyle = .miter; col(c, th > 4 ? 0.8 : 1).setStroke(); p.stroke() } } }
    }
    for (i, g) in P.enumerated() { shift(x0 + CGFloat(i) * step, 16.1, 0.34) { for p in strokes(g, 1.0) { p.lineWidth = 0.9; col(0xFFE894, 0.75).setStroke(); p.stroke() } } }
}
let (cw, cont) = word("Continue"), (sw, skip) = word("Skip Scene")
let s = sheet(256, 128) {
    shift(0, 0) { header() }; shift(0, 28) { pill(false) }; shift(0, 48) { pill(true) }
    shift((100 - cw) / 2, 81.5) { cont() }; shift(100 + (100 - sw) / 2, 81.5) { skip() }
    shift(204, 1) { hand() }
}
try! Data(bytes: s.bitmapData!, count: 256 * 128 * 4).write(to: URL(fileURLWithPath: a[1]))
// a look at it: over a scene, darkened, three times as large
let img = NSImage(size: NSSize(width: 256, height: 128)); img.addRepresentation(s)
func part(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ dx: CGFloat, _ dy: CGFloat, _ al: CGFloat = 1) {
    NSGraphicsContext.current!.imageInterpolation = .none
    img.draw(in: NSRect(x: dx, y: dy, width: w, height: h), from: NSRect(x: x, y: 128 - y - h, width: w, height: h), operation: .sourceOver, fraction: al, respectFlipped: true, hints: nil)
}
let v = sheet(1200, 720) {
    let t = NSAffineTransform(); t.scale(by: 3); t.concat()
    if a.count > 3, let b = NSImage(contentsOfFile: a[3]) {
        NSGraphicsContext.saveGraphicsState(); let u = NSAffineTransform(); u.translateX(by: 0, yBy: 240); u.scaleX(by: 1, yBy: -1); u.concat(); b.draw(in: NSRect(x: 0, y: 0, width: 400, height: 240)); NSGraphicsContext.restoreGraphicsState()
        col(0, 0.5).setFill(); NSRect(x: 0, y: 0, width: 400, height: 240).fill(using: .sourceOver) }
    NSGraphicsContext.saveGraphicsState(); let u = NSAffineTransform(); u.translateX(by: 0, yBy: 240); u.scaleX(by: 1, yBy: -1); u.concat()
    func put(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ dx: CGFloat, _ dy: CGFloat) { part(x, y, w, h, dx, 240 - dy - h) }
    put(0, 0, 200, 26, 100, 79); put(0, 48, 200, 18, 100, 112); put(0, 28, 200, 18, 100, 131); put(0, 70, 100, 16, 150, 111 + 2); put(100, 70, 100, 16, 150, 130 + 2); put(204, 0, 28, 18, 118, 111)
    NSGraphicsContext.restoreGraphicsState()
}
try! v.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[2]))
