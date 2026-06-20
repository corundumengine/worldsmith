#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

extern "C" {

void *metal_setup_layer(GLFWwindow *win) {
  NSWindow *nswin = glfwGetCocoaWindow(win);

  CAMetalLayer *layer = [CAMetalLayer layer];
  layer.device = MTLCreateSystemDefaultDevice();
  layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
  layer.contentsScale = nswin.backingScaleFactor;

  nswin.contentView.layer = layer;
  nswin.contentView.wantsLayer = YES;

  CFRetain((__bridge CFTypeRef)layer);
  return (__bridge void *)layer;
}

const void *metal_device(void *layer_ptr) {
  CAMetalLayer *layer = (__bridge CAMetalLayer *)layer_ptr;
  return (__bridge const void *)layer.device;
}

const void *metal_next_drawable(void *layer_ptr) {
  CAMetalLayer *layer = (__bridge CAMetalLayer *)layer_ptr;
  id<CAMetalDrawable> drawable = [layer nextDrawable];
  return (__bridge const void *)drawable;
}

} // extern "C"
