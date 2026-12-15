#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#include "imgui.h"
#include "imgui_impl_metal.h"
#include "imgui_impl_osx.h"
#include "src/menu/CArcticMenu.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/runtime/AppActions.hpp"
#include "src/catalogue/Catalogue_Images.h"
#include "src/catalogue/CharacterMaterialMaps.hpp"
#include "src/skins/SkinRuntime.hpp"
#include "src/visuals/esp/SoulEffect.hpp"
#include <algorithm>
#include <vector>

// The standalone preview has no game inventory or held weapon to inspect.
namespace skin_runtime {
CurrentItem Current() { return {}; }
std::uint16_t DefinitionIndex(const std::string&) { return 0; }
}

namespace arctic::souls {
namespace {
constexpr const char* presets[] = {"Ghost wisps (ragdoll)", "Ghost wisps", "Fade dissolve"};
}
Settings settings;
int PresetCount() { return IM_ARRAYSIZE(presets); }
const char* PresetName(int index) { return index >= 0 && index < PresetCount() ? presets[index] : ""; }
void SetParticlePreset(int index) {
    if (index >= 0 && index < PresetCount())
        settings.particlePreset = index;
}
const char* Status() { return "Mac preview settings"; }
}

namespace {
id<MTLDevice> device;
NSMutableArray<id<MTLTexture>>* textures;
bool smokeTest = false;
NSString* screenshotPath;

// Match the Windows loader's alpha trimming and white silhouette mask.
catalogue_images::Texture LoadImage(const catalogue_images::TextureRequest& request, void*) {
    NSString* path = [NSString stringWithUTF8String:request.source];
    if ([path hasPrefix:@"https://"]) return {}; // Use bundled catalogue artwork offline.
    NSData* data = [NSData dataWithContentsOfFile:path];
    NSBitmapImageRep* image = data ? [NSBitmapImageRep imageRepWithData:data] : nil;
    CGImageRef source = image.CGImage;
    if (!source) return {};
    size_t width = CGImageGetWidth(source), height = CGImageGetHeight(source);
    if (!width || !height || width > 4096 || height > 4096) return {};
    std::vector<unsigned char> rgba(width * height * 4);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(rgba.data(), width, height, 8, width * 4,
        space, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (!context) return {};
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), source);
    CGContextRelease(context);
    if (request.trimTransparent) {
        size_t left = width, top = height, right = 0, bottom = 0;
        for (size_t y = 0; y < height; ++y)
            for (size_t x = 0; x < width; ++x)
                if (rgba[(y * width + x) * 4 + 3] > 12) {
                    left = std::min(left, x); top = std::min(top, y);
                    right = std::max(right, x); bottom = std::max(bottom, y);
                }
        if (left <= right && top <= bottom) {
            size_t w = right - left + 1, h = bottom - top + 1;
            std::vector<unsigned char> cropped(w * h * 4);
            for (size_t y = 0; y < h; ++y)
                std::copy_n(rgba.data() + ((y + top) * width + left) * 4, w * 4,
                    cropped.data() + y * w * 4);
            rgba.swap(cropped); width = w; height = h;
        }
    }
    // Metal's ImGui blend state expects straight alpha, as does the DX11 loader.
    for (size_t i = 0; i < width * height; ++i) {
        unsigned char* pixel = rgba.data() + i * 4;
        for (int c = 0; c < 3; ++c)
            pixel[c] = request.alphaMask ? 255 : (pixel[3]
                ? static_cast<unsigned char>(std::min(255, int(pixel[c]) * 255 / pixel[3])) : 0);
    }
    catalogue_images::BuildCharacterMap(rgba, width, height, request.characterMap);
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:width height:height mipmapped:NO];
    descriptor.usage = MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModeShared;
    id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor];
    if (!texture) return {};
    [texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0
        withBytes:rgba.data() bytesPerRow:width * 4];
    [textures addObject:texture];
    return { (ImTextureID)(uintptr_t)(__bridge void*)texture, float(width), float(height) };
}

bool SaveScreenshot(id<MTLTexture> texture) {
    const size_t width = texture.width, height = texture.height;
    NSBitmapImageRep* bitmap = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:nullptr pixelsWide:width pixelsHigh:height
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
        colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:width * 4 bitsPerPixel:32];
    id<MTLBuffer> pixels = [device newBufferWithLength:width * height * 4 options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> copy = [[device newCommandQueue] commandBuffer];
    id<MTLBlitCommandEncoder> blit = [copy blitCommandEncoder];
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake(width, height, 1) toBuffer:pixels destinationOffset:0
        destinationBytesPerRow:width * 4 destinationBytesPerImage:width * height * 4];
    [blit endEncoding]; [copy commit]; [copy waitUntilCompleted];
    if (copy.status != MTLCommandBufferStatusCompleted) return false;
    memcpy(bitmap.bitmapData, pixels.contents, width * height * 4);
    for (size_t i = 0; i < width * height; ++i)
        std::swap(bitmap.bitmapData[i * 4], bitmap.bitmapData[i * 4 + 2]);
    NSData* png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:screenshotPath atomically:YES];
}
}

@interface ArcticPreview : NSObject <NSApplicationDelegate, MTKViewDelegate, NSWindowDelegate>
@property(strong) NSWindow* window;
@property(strong) MTKView* view;
@property(strong) id<MTLCommandQueue> queue;
@end

@implementation ArcticPreview {
    bool menuVisible;
    bool initialized;
    int frames;
}
- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    device = MTLCreateSystemDefaultDevice();
    if (!device) { NSLog(@"This preview requires Metal."); [NSApp terminate:nil]; return; }
    self.queue = [device newCommandQueue];
    textures = [NSMutableArray array];
    NSString* root = NSBundle.mainBundle.bundlePath;
    // The launcher builds the app in <project>/build/mac/.
    for (int i = 0; i < 3; ++i) root = root.stringByDeletingLastPathComponent;
    [[NSFileManager defaultManager] changeCurrentDirectoryPath:root];
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    auto font = [&](NSString* name, float size) {
        NSString* path = [[root stringByAppendingPathComponent:@"Fonts"] stringByAppendingPathComponent:name];
        return [[NSFileManager defaultManager] fileExistsAtPath:path]
            ? io.Fonts->AddFontFromFileTTF(path.UTF8String, size) : nullptr;
    };
    ImFont* regular = font(@"Inter-Regular.ttf", 18.f);
    ImFont* bold = font(@"Inter-Bold.ttf", 20.f);
    esp_style::mediumFont = font(@"Inter-Medium.ttf", 20.f);
    esp_style::semiBoldFont = font(@"Inter-SemiBold.ttf", 20.f);
    ConfigureArcticMenuFonts(regular ? regular : io.Fonts->AddFontDefault(), bold);
    static const ImWchar ranges[] = { 0x41, 0x5A, 0x61, 0x7A, 0 };
    NSString* icons = [root stringByAppendingPathComponent:@"Fonts/csgo_icon_font.ttf"];
    if ([[NSFileManager defaultManager] fileExistsAtPath:icons])
        csgo_icons::font = io.Fonts->AddFontFromFileTTF(icons.UTF8String, 20.f, nullptr, ranges);
    catalogue_images::SetAssetRoot(root.UTF8String);
    catalogue_images::SetTextureLoader(LoadImage, nullptr);
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1240, 720)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
            NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"Arctic UI Preview";
    self.window.minSize = NSMakeSize(640, 480);
    self.window.releasedWhenClosed = NO;
    self.window.delegate = self;
    self.view = [[MTKView alloc] initWithFrame:self.window.contentView.bounds device:device];
    self.view.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
    self.view.clearColor = MTLClearColorMake(.025, .04, .07, 1);
    self.view.framebufferOnly = !smokeTest;
    self.view.preferredFramesPerSecond = 60;
    self.window.contentView = self.view;
    ImGui_ImplMetal_Init(device);
    ImGui_ImplOSX_Init(self.view);
    initialized = true;
    menuVisible = true;
    self.view.delegate = self;
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}
- (void)showMenu:(id)sender { menuVisible = true; [self.window makeKeyAndOrderFront:nil]; }
- (void)drawInMTKView:(MTKView*)view {
    if (!initialized) return;
    @autoreleasepool {
        MTLRenderPassDescriptor* pass = view.currentRenderPassDescriptor;
        id<CAMetalDrawable> drawable = view.currentDrawable;
        if (!pass || !drawable) return;
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(view.bounds.size.width, view.bounds.size.height);
        io.DisplayFramebufferScale = ImVec2(view.drawableSize.width / view.bounds.size.width,
            view.drawableSize.height / view.bounds.size.height);
        ImGui_ImplMetal_NewFrame(pass);
        ImGui_ImplOSX_NewFrame(view);
        ImGui::NewFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_Insert, false)) menuVisible = !menuVisible;
        GetArcticMenu()->OnRenderMenu(&menuVisible);
        ImGui::Render();
        id<MTLCommandBuffer> buffer = [self.queue commandBuffer];
        id<MTLRenderCommandEncoder> encoder = [buffer renderCommandEncoderWithDescriptor:pass];
        ImGui_ImplMetal_RenderDrawData(ImGui::GetDrawData(), buffer, encoder);
        [encoder endEncoding];
        [buffer presentDrawable:drawable];
        [buffer commit];
        if (smokeTest && ++frames == 12) {
            [buffer waitUntilCompleted];
            const bool ok = buffer.status == MTLCommandBufferStatusCompleted &&
                ImGui::GetDrawData()->TotalVtxCount > 0 && SaveScreenshot(drawable.texture);
            fprintf(stderr, "Mac preview smoke test: %s (%lu textures, %d vertices)\n",
                ok ? "PASS" : "FAIL", (unsigned long)textures.count, ImGui::GetDrawData()->TotalVtxCount);
            if (!ok) exit(1);
            [NSApp terminate:nil];
        }
        if (ExitRequested()) [NSApp terminate:nil];
    }
}
- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender { return YES; }
- (void)applicationWillTerminate:(NSNotification*)notification {
    if (!initialized) return;
    initialized = false;
    self.view.paused = YES;
    self.view.delegate = nil;
    // Drain submitted GPU work before releasing shared texture/font resources.
    id<MTLCommandBuffer> drain = [self.queue commandBuffer];
    [drain commit]; [drain waitUntilCompleted];
    catalogue_images::Shutdown();
    ImGui_ImplMetal_Shutdown();
    ImGui_ImplOSX_Shutdown();
    csgo_icons::Reset();
    ImGui::DestroyContext();
    [textures removeAllObjects];
}
@end

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        if (argc == 3 && std::string(argv[1]) == "--smoke-test") {
            smokeTest = true;
            screenshotPath = [NSString stringWithUTF8String:argv[2]];
        }
        [NSApplication sharedApplication];
        // Replace older instances of this exact preview, so a stale window
        // cannot be mistaken for the freshly rebuilt menu. Keep captures isolated.
        if (!smokeTest) {
            NSRunningApplication* current = NSRunningApplication.currentApplication;
            for (NSRunningApplication* running in [NSRunningApplication
                    runningApplicationsWithBundleIdentifier:NSBundle.mainBundle.bundleIdentifier]) {
                if (running.processIdentifier != current.processIdentifier &&
                    [running.executableURL.path isEqualToString:current.executableURL.path])
                    [running terminate];
            }
        }
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        ArcticPreview* app = [ArcticPreview new];
        NSMenu* bar = [NSMenu new];
        NSMenuItem* item = [NSMenuItem new];
        [bar addItem:item];
        NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Arctic UI Preview"];
        NSMenuItem* show = [menu addItemWithTitle:@"Show Menu" action:@selector(showMenu:) keyEquivalent:@"m"];
        show.target = app;
        [menu addItem:[NSMenuItem separatorItem]];
        [menu addItemWithTitle:@"Quit Arctic UI Preview" action:@selector(terminate:) keyEquivalent:@"q"];
        item.submenu = menu;
        NSApp.mainMenu = bar;
        NSApp.delegate = app;
        [NSApp run];
    }
    return 0;
}
