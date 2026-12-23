// Video lesen unter macOS über AVFoundation. Windows: VideoReader.cpp (Media Foundation).

#include "VideoReader.h"
#include <cmath>
#include <cstring>
#import <AVFoundation/AVFoundation.h>

namespace fhvis
{
    struct VideoReader::Impl
    {
        AVURLAsset* asset = nil;
        AVAssetTrack* track = nil;
        AVAssetReader* reader = nil;
        AVAssetReaderTrackOutput* output = nil;
        double fps = 30.0;
        ~Impl()   { [reader cancelReading]; }
    };

    VideoReader::VideoReader() = default;
    VideoReader::~VideoReader()   { close(); }
    void VideoReader::close()     { impl.reset(); currentPts = nextPts = -1.0; }

    bool VideoReader::open (const juce::File& f, juce::String& error)
    {
        close();
        @autoreleasepool
        {
            auto next = std::make_unique<Impl>();
            next->asset = [AVURLAsset URLAssetWithURL: [NSURL fileURLWithPath: [NSString stringWithUTF8String: f.getFullPathName().toRawUTF8()]]
                                              options: @{ AVURLAssetPreferPreciseDurationAndTimingKey: @YES }];
           #pragma clang diagnostic push
           #pragma clang diagnostic ignored "-Wdeprecated-declarations"
            next->track = [next->asset tracksWithMediaType: AVMediaTypeVideo].firstObject;
            const auto length = next->asset.duration;
           #pragma clang diagnostic pop
            if (next->track == nil)
            {
                error = "Could not open video";
                return false;
            }
            next->fps = next->track.nominalFrameRate > 0.0f ? juce::jlimit (1.0, 240.0, (double) next->track.nominalFrameRate) : 30.0;
            frameW = (int) next->track.naturalSize.width;
            frameH = (int) next->track.naturalSize.height;
            durationSec = CMTIME_IS_NUMERIC (length) && CMTimeGetSeconds (length) > 0.0 ? CMTimeGetSeconds (length) : 1.0;
            impl = std::move (next);
        }
        file = f;
        return true;
    }

    bool VideoReader::seek (double seconds)
    {
        currentPts = nextPts = -1.0;
        @autoreleasepool
        {
            [impl->reader cancelReading];
            impl->reader = [AVAssetReader assetReaderWithAsset: impl->asset error: nil];
            impl->output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack: impl->track
                outputSettings: @{ (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) }];
            impl->output.alwaysCopiesSampleData = NO;
            if (impl->reader == nil || ! [impl->reader canAddOutput: impl->output])
                return false;
            [impl->reader addOutput: impl->output];
            const double start = std::floor (seconds * impl->fps + 1.0e-6) / impl->fps;
            impl->reader.timeRange = CMTimeRangeMake (CMTimeMakeWithSeconds (start, 600000), kCMTimePositiveInfinity);
            return [impl->reader startReading];
        }
    }

    bool VideoReader::readNext (std::vector<uint8_t>& bgra)
    {
        @autoreleasepool
        {
            if (impl->reader == nil || impl->reader.status != AVAssetReaderStatusReading)
                return false;
            for (;;)
            {
                CMSampleBufferRef sample = [impl->output copyNextSampleBuffer];
                if (sample == nullptr)
                    return false;
                auto image = CMSampleBufferGetImageBuffer (sample);
                if (image == nullptr)   // reine Marken ohne Bild
                {
                    CFRelease (sample);
                    continue;
                }
                CVPixelBufferLockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                const auto* source = static_cast<const uint8_t*> (CVPixelBufferGetBaseAddress (image));
                const auto stride = CVPixelBufferGetBytesPerRow (image);
                frameW = (int) CVPixelBufferGetWidth (image);
                frameH = (int) CVPixelBufferGetHeight (image);
                bgra.resize ((size_t) frameW * (size_t) frameH * 4);
                for (int y = 0; y < frameH; ++y)
                    std::memcpy (bgra.data() + (size_t) y * (size_t) frameW * 4, source + (size_t) y * stride, (size_t) frameW * 4);
                CVPixelBufferUnlockBaseAddress (image, kCVPixelBufferLock_ReadOnly);
                currentPts = CMTimeGetSeconds (CMSampleBufferGetPresentationTimeStamp (sample));
                CFRelease (sample);
                return true;
            }
        }
    }

    bool VideoReader::frameAt (double seconds, std::vector<uint8_t>& bgra, int& w, int& h)
    {
        if (impl == nullptr)
            return false;
        const double t = std::fmod (std::max (0.0, seconds), durationSec);
        const double frame = 1.0 / impl->fps;
        const auto done = [&] (bool result) { w = frameW; h = frameH; return result; };

        bool got = false;
        if (currentPts < 0.0 || t + 0.001 < currentPts || t > currentPts + 2.0)
        {
            seek (t);
            if (! readNext (bgra))
            {
                seek (0.0);   // hinter dem letzten Bild
                return done (readNext (bgra));
            }
            got = true;
        }
        for (int guard = 0; currentPts + frame <= t + 1.0e-6 && guard < 600; ++guard)
        {
            if (! readNext (bgra))
                return done (got);   // letztes Bild stehen lassen, bis die Schleife vorn beginnt
            got = true;
        }
        return done (got);
    }
}
