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
struct Params { uint width, height, land, sea, radius, stage, fullWidth, fullHeight, offset; };
uint landCoverage(uint c, uint land, uint sea) {
    return c == land ? 255u : c == sea ? 0u : 128u;
}
uint shadowNeighbour(uint i, uint last) {
    return (i & 1u) ? min(i/2u+1u,last) : max(i/2u,1u)-1u;
}
kernel void coastline(device const uint *earth [[buffer(0)]],
                      device const uchar *src [[buffer(1)]],
                      device uchar *dst [[buffer(2)]],
                      device uint *result [[buffer(3)]],
                      constant Params &p [[buffer(4)]],
                      uint2 pos [[thread_position_in_grid]]) {
    if (p.stage == 5) {
        if (pos.x >= p.fullWidth || pos.y >= p.fullHeight) return;
        uint pixel = pos.y * p.fullWidth + pos.x;
        if (earth[pixel] != p.sea) { result[pixel] = 0u; return; }
        uint v = max(pos.y, p.offset) - p.offset;
        uint a = (v/2u)*p.width, b = shadowNeighbour(v,p.height-1u)*p.width;
        uint i = pos.x/2u, j = shadowNeighbour(pos.x,p.width-1u);
        uint value = (9u*src[a+i]+3u*src[a+j]+3u*src[b+i]+src[b+j]+8u)/16u;
        result[pixel] = min(56u,value*3u/8u) << 24;
        return;
    }
    if (pos.x >= p.width || pos.y >= p.height) return;
    uint index = pos.y * p.width + pos.x;
    if (p.stage == 0) {
        uint a = 2u*pos.y*p.fullWidth, b = min(2u*pos.y+1u,p.fullHeight-1u)*p.fullWidth;
        uint i = 2u*pos.x, j = min(i+1u,p.fullWidth-1u);
        dst[index] = uchar((landCoverage(earth[a+i],p.land,p.sea)+landCoverage(earth[a+j],p.land,p.sea)
                          + landCoverage(earth[b+i],p.land,p.sea)+landCoverage(earth[b+j],p.land,p.sea)+2u)/4u);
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

    bool prepare(NSUInteger count, NSUInteger samples) {
        if (input.length == count * 4 && a.length == samples && b.length == samples) return true;
        input = nil;
        a = nil;
        b = nil;
        input = [device newBufferWithLength:count * 4 options:MTLResourceStorageModeShared];
        a = [device newBufferWithLength:samples options:MTLResourceStorageModePrivate];
        b = [device newBufferWithLength:samples options:MTLResourceStorageModePrivate];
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
        const quint32 width = (earth.width()+1)/2, height = (earth.height()+1)/2;
        if (!context.prepare(count, NSUInteger(width)*height)) return {};
        id<MTLBuffer> input = context.input, a = context.a, b = context.b;
        std::memcpy(input.contents, earth.constBits(), count * 4);
        id<MTLBuffer> output = [context.device newBufferWithLength:count*4 options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> command = [context.queue commandBuffer];
        if (!input || !output || !a || !b || !command) return {};
        struct { quint32 width, height, land, sea, radius, stage, fullWidth, fullHeight, offset; } params = {
            width, height, land, sea, quint32(qMax(1,radius/2)), 0,
            quint32(earth.width()), quint32(earth.height()), quint32(radius/4)};
        const NSUInteger w = context.pipeline.threadExecutionWidth;
        const NSUInteger h = qMin<NSUInteger>(8, context.pipeline.maxTotalThreadsPerThreadgroup / w);

        for (; params.stage < 6; ++params.stage) {
            id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
            if (!encoder) return {};
            [encoder setComputePipelineState:context.pipeline];
            [encoder setBuffer:input offset:0 atIndex:0];
            [encoder setBuffer:(params.stage % 2 ? a : b) offset:0 atIndex:1];
            [encoder setBuffer:(params.stage % 2 ? b : a) offset:0 atIndex:2];
            [encoder setBuffer:output offset:0 atIndex:3];
            [encoder setBytes:&params length:sizeof(params) atIndex:4];
            const auto cols = params.stage == 5 ? params.fullWidth : params.width;
            const auto rows = params.stage == 5 ? params.fullHeight : params.height;
            const auto groups = MTLSizeMake((cols+w-1)/w, (rows+h-1)/h, 1);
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
