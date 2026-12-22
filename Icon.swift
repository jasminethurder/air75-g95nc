import AppKit
let dir=CommandLine.arguments[1]
func drawIcon(_ size: Int)->Data {
    let f = CGFloat(size) / 1024
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size,
        bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
        colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current=NSGraphicsContext(bitmapImageRep:rep)
    NSGraphicsContext.current!.cgContext.scaleBy(x:f,y:f)
    let plate=NSBezierPath(roundedRect:NSRect(x:100,y:100,width:824,height:824),xRadius:184,yRadius:184)
    let ocean=NSColor(srgbRed:0.03,green:0.19,blue:0.65,alpha:1)
    let sky=NSColor(srgbRed:0.11,green:0.74,blue:0.95,alpha:1)
    NSGradient(starting:ocean,ending:sky)!.draw(in:plate,angle:75)
    NSColor.white.set()
    let frame=NSBezierPath(roundedRect:NSRect(x:207,y:356,width:610,height:378),xRadius:51,yRadius:51)
    frame.lineWidth=46
    frame.stroke()
    NSBezierPath(roundedRect:NSRect(x:367,y:230,width:290,height:46),xRadius:23,yRadius:23).fill()
    NSBezierPath(rect:NSRect(x:488,y:257,width:48,height:80)).fill()
    let arrow=NSBezierPath()
    arrow.move(to:NSPoint(x:361,y:545))
    arrow.line(to:NSPoint(x:661,y:545))
    arrow.move(to:NSPoint(x:571,y:635))
    arrow.line(to:NSPoint(x:661,y:545))
    arrow.line(to:NSPoint(x:571,y:455))
    arrow.lineWidth=52
    arrow.lineJoinStyle = .round
    arrow.lineCapStyle = .round
    arrow.stroke()
    NSGraphicsContext.restoreGraphicsState()
    return rep.representation(using:.png,properties:[:])!
}
for size in [16,32,128,256,512] {
    for scale in [1,2] {
        let name=String(format:"icon_%dx%d%@.png",size,size,scale==2 ? "@2x" : "")
        try drawIcon(size*scale).write(to: URL(fileURLWithPath:dir+"/Switch.iconset/"+name))
    }
}
let sizes = [16,20,24,32,40,48,64,128,256]
let icons=sizes.map(drawIcon)
var ico=Data()
func append(_ v:Int, _ bytes:Int) {
    for i in 0..<bytes { ico.append(UInt8((v>>(i*8)) & 255)) }
}
append(0,2); append(1,2); append(sizes.count,2)
var offset=6+sizes.count*16
for (i,size) in sizes.enumerated() {
    append(size,1);append(size,1);append(0,2);append(1,2);append(32,2)
    append(icons[i].count,4);append(offset,4)
    offset+=icons[i].count
}
for data in icons { ico.append(data) }
try ico.write(to:URL(fileURLWithPath:dir+"/Switch.ico"))
