// SPDX-License-Identifier: GPL-3.0-or-later
#import <Metal/Metal.h>
#include "WindMetal.h"
#include "MapTiming.h"
#include <QDebug>
#include <memory>

static const char *windShader = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct Axis { int lo, hi, exact; float weight; };
struct Band { float low, high; uint a, b; };
struct Params { uint width, height, nx, bands, dark; };

float sampleWindComponent(device const float *grid, Axis x, Axis y, uint nx) {
    if (x.exact >= 0 && y.exact >= 0) return grid[uint(y.exact)*nx + uint(x.exact)];
    uint a = uint(y.lo)*nx, b = uint(y.hi)*nx;
    float l = (1.f-x.weight)*grid[a+x.lo] + x.weight*grid[a+x.hi];
    float r = (1.f-x.weight)*grid[b+x.lo] + x.weight*grid[b+x.hi];
    return (1.f-y.weight)*l + y.weight*r;
}

uint channel(uint a, uint b, uint shift, float t) {
    return uint((1.f-t)*float((a>>shift)&255u) + t*float((b>>shift)&255u) + 0.5f);
}

uint theme(uint c, uint peak, uint dark) {
    if (dark) return (c*72u+50u)/100u;
    if (!peak) return 0;
    uint target = peak + min(peak/2u, ((255u-peak)*40u+50u)/100u);
    uint base = target/11u;
    uint lifted = base + ((target-base)*c+peak/2u)/peak;
    return (55u*lifted+45u*255u+50u)/100u;
}

kernel void windImage(constant Params &p [[buffer(0)]],
                      device const Axis *xs [[buffer(1)]],
                      device const Axis *ys [[buffer(2)]],
                      device const float *east [[buffer(3)]],
                      device const float *north [[buffer(4)]],
                      device const Band *bands [[buffer(5)]],
                      device uint *out [[buffer(6)]],
                      uint2 id [[thread_position_in_grid]]) {
    if (id.x >= p.width/2 || id.y >= p.height/2) return;
    Axis x=xs[id.x], y=ys[id.y];
    uint pixel=0;
    if ((x.exact >= 0 && y.exact >= 0) ||
        (x.lo >= 0 && y.lo >= 0 && x.hi >= 0 && y.hi >= 0)) {
        float u=sampleWindComponent(east,x,y,p.nx), v=sampleWindComponent(north,x,y,p.nx);
        float speed=sqrt(u*u+v*v);
        uint i=0;
        while (i+1 < p.bands && speed > bands[i].high) ++i;
        Band band=bands[i];
        float t=clamp((speed-band.low)/(band.high-band.low),0.f,1.f);
        uint r=channel(band.a,band.b,16,t), g=channel(band.a,band.b,8,t), b=channel(band.a,band.b,0,t);
        uint peak=max(r,max(g,b));
        pixel=0xff000000u | (theme(r,peak,p.dark)<<16) | (theme(g,peak,p.dark)<<8) | theme(b,peak,p.dark);
    }
    uint offset=2u*(id.y*p.width+id.x);
    out[offset]=pixel;
    out[offset+1]=pixel;
    out[offset+p.width]=pixel;
    out[offset+p.width+1]=pixel;
}
)MSL";

namespace {
struct WindContext {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> queue = nil;
    id<MTLComputePipelineState> pipeline = nil;
    WindContext() {
        if (!device) return;
        NSError *error = nil;
        id<MTLLibrary> lib = [device newLibraryWithSource:[NSString stringWithUTF8String:windShader]
                                                options:nil error:&error];
        id<MTLFunction> fn = [lib newFunctionWithName:@"windImage"];
        if (fn) pipeline = [device newComputePipelineStateWithFunction:fn error:&error];
        if (!pipeline) {
            qWarning() << "Metal wind" << error.localizedDescription.UTF8String;
            return;
        }
        queue = [device newCommandQueue];
    }
};
}

QImage dispatchWind(const WindParams &p, const WindAxis *xs, const WindAxis *ys,
                    const float *east, const float *north, qsizetype count, const WindBand *bands)
{
    @autoreleasepool {
        auto *timing = MapTiming::active;
        if (timing) timing->mark(MapTiming::Colours);
        static WindContext ctx;
        if (!ctx.queue) return {};
        const NSUInteger bytes = NSUInteger(p.width)*p.height*4;
        if (bytes > ctx.device.maxBufferLength) return {};
        id<MTLBuffer> output = [ctx.device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> command = [ctx.queue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
        if (!encoder || !output) return {};
        [encoder setComputePipelineState:ctx.pipeline];
        [encoder setBytes:&p length:sizeof(p) atIndex:0];
        const void *inputs[] = {xs,ys,east,north,bands};
        const NSUInteger lengths[] = {p.width/2*sizeof(WindAxis),p.height/2*sizeof(WindAxis),
            NSUInteger(count)*sizeof(float),NSUInteger(count)*sizeof(float),p.bands*sizeof(WindBand)};
        for (int i=0; i<5; ++i) {
            id<MTLBuffer> buf = [ctx.device newBufferWithBytes:inputs[i] length:lengths[i]
                                                    options:MTLResourceStorageModeShared];
            if (!buf) { [encoder endEncoding]; return {}; }
            [encoder setBuffer:buf offset:0 atIndex:i+1];
        }
        [encoder setBuffer:output offset:0 atIndex:6];
        const NSUInteger w = ctx.pipeline.threadExecutionWidth;
        const NSUInteger h = qMin<NSUInteger>(8,ctx.pipeline.maxTotalThreadsPerThreadgroup/w);
        [encoder dispatchThreadgroups:MTLSizeMake((p.width/2+w-1)/w,(p.height/2+h-1)/h,1)
                threadsPerThreadgroup:MTLSizeMake(w,h,1)];
        [encoder endEncoding];
        if (timing) timing->mark(MapTiming::MetalBuffers);
        [command commit];
        [command waitUntilCompleted];
        if (timing) timing->mark(MapTiming::MetalWait);
        if (command.status != MTLCommandBufferStatusCompleted) return {};
        // The last QImage sharing these read-only pixels releases the ARC owner.
        struct Storage { __strong id<MTLBuffer> buffer; };
        auto owner = std::make_unique<Storage>();
        owner->buffer = output;
        QImage result(static_cast<const uchar *>(output.contents), p.width, p.height,
                      qsizetype(p.width)*4, QImage::Format_ARGB32,
                      [](void *ptr) { delete static_cast<Storage *>(ptr); }, owner.get());
        if (!result.isNull()) owner.release();
        if (timing) timing->mark(MapTiming::MetalWrap);
        return result;
    }
}
