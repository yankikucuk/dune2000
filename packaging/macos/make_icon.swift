// Renders the application icon from the game's own title picture.
//
// The original DUNE2000.EXE carries a 64 x 64 icon of a Fremen eye; the
// same eye appears in the title screen `Data/UI_GFX/Title.tga` at a higher
// resolution. This program crops that eye (a square of `cropSize` pixels at
// `cropX`, `cropY`), scales it into the macOS icon grid (an 824 x 824
// rounded square centred on a 1024 x 1024 canvas, corner radius 185) and
// writes a PNG. `make_icon.sh` turns that PNG into `Dune2000.icns`.
//
// Usage: swift make_icon.swift <Title.tga> <output.png>
import AppKit
import CoreGraphics
import Foundation
import ImageIO

/// Crop of the left eye in the 640 x 400 title picture.
let cropX = 40, cropY = 0, cropSize = 150
/// The macOS icon grid: canvas, artwork square and its corner radius.
let canvasSize = 1024, artSize = 824, cornerRadius: CGFloat = 185

let arguments = CommandLine.arguments
guard arguments.count == 3 else {
    FileHandle.standardError.write("usage: make_icon <Title.tga> <output.png>\n".data(using: .utf8)!)
    exit(2)
}
guard let source = CGImageSourceCreateWithURL(URL(fileURLWithPath: arguments[1]) as CFURL, nil),
      let title = CGImageSourceCreateImageAtIndex(source, 0, nil),
      let eye = title.cropping(to: CGRect(x: cropX, y: cropY, width: cropSize, height: cropSize)) else {
    FileHandle.standardError.write("cannot read \(arguments[1])\n".data(using: .utf8)!)
    exit(1)
}
let context = CGContext(data: nil, width: canvasSize, height: canvasSize, bitsPerComponent: 8, bytesPerRow: 0,
                        space: CGColorSpace(name: CGColorSpace.sRGB)!,
                        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
let inset = CGFloat(canvasSize - artSize) / 2
let art = CGRect(x: inset, y: inset, width: CGFloat(artSize), height: CGFloat(artSize))
context.addPath(CGPath(roundedRect: art, cornerWidth: cornerRadius, cornerHeight: cornerRadius, transform: nil))
context.clip()
context.interpolationQuality = .high
context.draw(eye, in: art)
guard let icon = context.makeImage(),
      let destination = CGImageDestinationCreateWithURL(URL(fileURLWithPath: arguments[2]) as CFURL,
                                                        "public.png" as CFString, 1, nil) else { exit(1) }
CGImageDestinationAddImage(destination, icon, nil)
exit(CGImageDestinationFinalize(destination) ? 0 : 1)
