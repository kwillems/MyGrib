// SPDX-License-Identifier: GPL-3.0-or-later
#import <Metal/Metal.h>
#include "MetalShadow.h"
#include <QDebug>
#include <cstring>
#include <mutex>

// Match coastalShadow's integer rounding, edge replication and water mask.
// Compile once at runtime so building needs no separate Metal toolchain.
static const char *shader = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct Params { uint width, height, land, sea, radius, stage; };
kernel void coastline(device const uint *earth [[buffer(0)]],
                      device const uchar *src [[buffer(1)]],
                      device uchar *dst [[buffer(2)]],
                      device uint *result [[buffer(3)]],
                      constant Params &p [[buffer(4)]],
                      uint2 pos [[thread_position_in_grid]]) {
    if (pos.x >= p.width || pos.y >= p.height) return;
    uint index = pos.y * p.width + pos.x;
    if (p.stage == 0) {
        dst[index] = earth[index] == p.land ? 255 : earth[index] == p.sea ? 0 : 128;
    } else if (p.stage == 5) {
        uint y = max(pos.y, p.radius / 4u) - p.radius / 4u;
        uint alpha = min(56u, uint(src[y * p.width + pos.x]) * 3u / 8u);
        result[index] = earth[index] == p.sea ? alpha << 24 : 0u;
    } else {
        bool horizontal = (p.stage & 1u) != 0;
        int coord = int(horizontal ? pos.x : pos.y);
        int last = int(horizontal ? p.width : p.height) - 1;
        uint stride = horizontal ? 1u : p.width;
        uint start = index - uint(coord) * stride;
        uint sum = p.radius;
        for (int d = -int(p.radius); d <= int(p.radius); ++d)
            sum += src[start + uint(clamp(coord + d, 0, last)) * stride];
        dst[index] = uchar(sum / (2u * p.radius + 1u));
    }
}
)MSL";

namespace {
struct MetalContext {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> queue = nil;
    id<MTLComputePipelineState> pipeline = nil;
    std::mutex scratchLock;
    id<MTLBuffer> input = nil, a = nil, b = nil;

    bool prepare(NSUInteger count) {
        if (input.length == count * 4 && a && b) return true;
        input = nil;
        a = nil;
        b = nil;
        input = [device newBufferWithLength:count * 4 options:MTLResourceStorageModeShared];
        a = [device newBufferWithLength:count options:MTLResourceStorageModePrivate];
        b = [device newBufferWithLength:count options:MTLResourceStorageModePrivate];
        return input && a && b;
    }

    MetalContext() {
        if (!device) return;
        NSError *error = nil;
        id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:shader]
                                                     options:nil error:&error];
        id<MTLFunction> function = [library newFunctionWithName:@"coastline"];
        if (function)
            pipeline = [device newComputePipelineStateWithFunction:function error:&error];
        if (!pipeline) {
            qWarning() << "Metal coastline" << error.localizedDescription.UTF8String;
            return;
        }
        queue = [device newCommandQueue];
    }
};
}

bool hasMetalDevice() {
    return MTLCreateSystemDefaultDevice() != nil;
}

QImage metalShadow(const QImage &earth, QRgb land, QRgb sea, int radius) {
    @autoreleasepool {
        static MetalContext context;
        if (!context.queue || earth.isNull() || earth.format() != QImage::Format_RGB32 ||
            earth.bytesPerLine() != earth.width() * 4LL || radius < 1 || radius > 64 || land == sea)
            return {};
        const NSUInteger count = NSUInteger(earth.width()) * earth.height();
        if (count > context.device.maxBufferLength / 4) return {};
        // A draw owns the scratch buffers until its command completes.
        std::lock_guard<std::mutex> lock(context.scratchLock);
        if (!context.prepare(count)) return {};
        id<MTLBuffer> input = context.input, a = context.a, b = context.b;
        std::memcpy(input.contents, earth.constBits(), count * 4);
        id<MTLBuffer> output = [context.device newBufferWithLength:count*4 options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> command = [context.queue commandBuffer];
        if (!input || !output || !a || !b || !command) return {};
        struct { quint32 width, height, land, sea, radius, stage; } params = {
            quint32(earth.width()), quint32(earth.height()), land, sea, quint32(radius), 0};
        const NSUInteger w = context.pipeline.threadExecutionWidth;
        const NSUInteger h = qMin<NSUInteger>(8, context.pipeline.maxTotalThreadsPerThreadgroup / w);
        const auto groups = MTLSizeMake((params.width+w-1)/w, (params.height+h-1)/h, 1);
        for (; params.stage < 6; ++params.stage) {
            id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
            if (!encoder) return {};
            [encoder setComputePipelineState:context.pipeline];
            [encoder setBuffer:input offset:0 atIndex:0];
            [encoder setBuffer:(params.stage % 2 ? a : b) offset:0 atIndex:1];
            [encoder setBuffer:(params.stage % 2 ? b : a) offset:0 atIndex:2];
            [encoder setBuffer:output offset:0 atIndex:3];
            [encoder setBytes:&params length:sizeof(params) atIndex:4];
            [encoder dispatchThreadgroups:groups threadsPerThreadgroup:MTLSizeMake(w,h,1)];
            [encoder endEncoding];
        }
        [command commit];
        [command waitUntilCompleted];
        if (command.status != MTLCommandBufferStatusCompleted) return {};
        // Each image owns its Metal output until Qt releases the last copy.
        // Use writable storage so setting the device pixel ratio need not detach.
        void *owner = (__bridge_retained void *)output;
        QImage result(static_cast<uchar *>(output.contents), earth.width(), earth.height(),
                      earth.bytesPerLine(), QImage::Format_ARGB32_Premultiplied,
                      [](void *ptr) { (void)(__bridge_transfer id)ptr; }, owner);
        if (result.isNull()) (void)(__bridge_transfer id)owner;
        return result;
    }
}
