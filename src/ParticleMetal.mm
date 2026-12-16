// SPDX-License-Identifier: GPL-3.0-or-later
#import <Metal/Metal.h>
#include "WindSymbols.h"
#include <QDebug>
#include <QtMath>

namespace {
// Each instance is one of the three round-ended strokes of a wind trail.
// All distances are logical pixels until the viewport transform.
constexpr auto shader = R"MSL(
#include <metal_stdlib>
using namespace metal;
struct SampleData { float x,y,u,v,phase; };
struct ViewData { float width,height,time,density; };
struct TrailVertex {
    float4 position [[position]];
    float2 local;
    float extent;
    float opacity;
    float density;
};
vertex TrailVertex trailVertex(uint corner [[vertex_id]], uint instance [[instance_id]],
                              device const SampleData *samples [[buffer(0)]],
                              constant ViewData &view [[buffer(1)]]) {
    SampleData s = samples[instance/3];
    float k = float(instance%3);
    float phase = fract(view.time+s.phase);
    float2 travel = float2(s.u,s.v);
    float2 axis = normalize(travel);
    float2 normal = float2(-axis.y,axis.x);
    float2 head = float2(s.x,s.y)+travel*(phase-0.5-k*0.085);
    float extent = length(travel)*0.085;
    float pad = 0.8+1.0/view.density;
    float2 local = float2((corner & 1u) ? extent+pad : -pad,
                          (corner & 2u) ? pad : -pad);
    float2 pt = head-axis*local.x+normal*local.y;
    TrailVertex outVertex;
    outVertex.position = float4(2.0*pt.x/view.width-1.0,1.0-2.0*pt.y/view.height,0.0,1.0);
    outVertex.local = local;
    outVertex.extent = extent;
    outVertex.opacity = (205.0-65.0*k)/255.0 * min(1.0,5.0*min(phase,1.0-phase));
    outVertex.density = view.density;
    return outVertex;
}
fragment float4 trailFragment(TrailVertex inVertex [[stage_in]]) {
    float2 q = inVertex.local;
    q.x -= clamp(q.x,0.0,inVertex.extent);
    float coverage = saturate(0.5+(0.8-length(q))*inVertex.density);
    return float4(coverage*inVertex.opacity);
}
)MSL";

struct TrailRenderer {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> queue = nil;
    id<MTLRenderPipelineState> pipeline = nil;
    id<MTLTexture> texture = nil;
    id<MTLBuffer> inputs = nil;
    QImage image;
    bool failed = false;

    TrailRenderer() {
        if (!device || !device.hasUnifiedMemory) return;
        NSError *error = nil;
        auto library = [device newLibraryWithSource:[NSString stringWithUTF8String:shader]
                                            options:nil error:&error];
        if (!library) {
            qWarning() << "Metal wind particles:" << error.localizedDescription.UTF8String;
            return;
        }
        auto desc = [MTLRenderPipelineDescriptor new];
        desc.vertexFunction = [library newFunctionWithName:@"trailVertex"];
        desc.fragmentFunction = [library newFunctionWithName:@"trailFragment"];
        auto color = desc.colorAttachments[0];
        color.pixelFormat = MTLPixelFormatBGRA8Unorm;
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = color.sourceAlphaBlendFactor = MTLBlendFactorOne;
        color.destinationRGBBlendFactor = color.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        pipeline = [device newRenderPipelineStateWithDescriptor:desc error:&error];
        if (!pipeline) {
            qWarning() << "Metal wind particles:" << error.localizedDescription.UTF8String;
            return;
        }
        queue = [device newCommandQueue];
    }

    bool draw(QPainter &p, QSize view, float time, const QVector<WindSymbols::Particle> &particles) {
        if (!queue || failed || view.isEmpty()) return false;
        const qreal ratio = p.device()->devicePixelRatioF();
        const QSize pixels(qCeil(view.width()*ratio),qCeil(view.height()*ratio));
        if (qint64(pixels.width())*pixels.height()>16000000) return false;
        if (!texture || image.size()!=pixels) {
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                              width:pixels.width() height:pixels.height() mipmapped:NO];
            desc.storageMode = MTLStorageModeShared;
            desc.usage = MTLTextureUsageRenderTarget;
            texture = [device newTextureWithDescriptor:desc];
            image = QImage(pixels,QImage::Format_ARGB32_Premultiplied);
            if (!texture || image.isNull()) return false;
        }
        struct SampleData { float x,y,u,v,phase; };
        const NSUInteger bytes = particles.size()*sizeof(SampleData);
        if (!inputs || inputs.length<bytes)
            inputs = [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        if (!inputs) return false;
        auto *dst = static_cast<SampleData *>(inputs.contents);
        for (const auto &s : particles)
            *dst++ = {float(s.centre.x()),float(s.centre.y()),float(s.travel.x()),float(s.travel.y()),float(s.phase)};
        const float params[] = {float(pixels.width()/ratio),float(pixels.height()/ratio),time,float(ratio)};
        auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
        auto color = pass.colorAttachments[0];
        color.texture = texture;
        color.loadAction = MTLLoadActionClear;
        color.clearColor = MTLClearColorMake(0,0,0,0);
        color.storeAction = MTLStoreActionStore;
        auto command = [queue commandBuffer];
        auto encoder = [command renderCommandEncoderWithDescriptor:pass];
        if (!encoder) return false;
        [encoder setRenderPipelineState:pipeline];
        [encoder setVertexBuffer:inputs offset:0 atIndex:0];
        [encoder setVertexBytes:params length:sizeof(params) atIndex:1];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4
                  instanceCount:particles.size()*3];
        [encoder endEncoding];
        [command commit];
        [command waitUntilCompleted];
        if (command.status != MTLCommandBufferStatusCompleted) {
            failed = true;
            qWarning() << "Metal wind particles:" << command.error.localizedDescription.UTF8String;
            return false;
        }
        // Include the complete handoff to the Qt raster painter in the benchmark.
        [texture getBytes:image.bits() bytesPerRow:image.bytesPerLine()
                 fromRegion:MTLRegionMake2D(0,0,pixels.width(),pixels.height()) mipmapLevel:0];
        image.setDevicePixelRatio(ratio);
        p.drawImage(0,0,image);
        return true;
    }
};
}

bool WindSymbols::drawMetal(QPainter &p, QSize view, double time) const
{
    @autoreleasepool {
        static thread_local TrailRenderer renderer;
        return renderer.draw(p,view,float(time),particles);
    }
}
