// MP4-Datei (H.264 + AAC) unter macOS über AVFoundation, ohne ffmpeg. Windows: Mp4Writer.cpp (Media Foundation).

#include "Mp4Writer.h"
#include <deque>
#import <AVFoundation/AVFoundation.h>
#import <VideoToolbox/VideoToolbox.h>

struct Mp4Writer::Impl
{
    AVAssetWriter* writer = nil;
    AVAssetWriterInput* video = nil;
    AVAssetWriterInput* audio = nil;
    AVAssetWriterInputPixelBufferAdaptor* adaptor = nil;
    CMAudioFormatDescriptionRef audioFormat = nullptr;
    juce::File file;
    bool audioOpen = true;

    // Ton wartet hier, bis der Encoder ihn nimmt: so blockiert nie einer den anderen
    std::deque<std::pair<std::vector<int16_t>, int64_t>> pending;

    ~Impl()   { if (audioFormat != nullptr) CFRelease (audioFormat); }

    juce::String problem (const char* what) const
    {
        const auto* text = writer.error != nil ? [[writer.error localizedDescription] UTF8String] : nullptr;
        return text != nullptr ? juce::String (what) + ": " + juce::String::fromUTF8 (text) : juce::String (what);
    }

    bool pushAudio (const Options& o)
    {
        while (! pending.empty() && audio.readyForMoreMediaData)
        {
            auto& [pcm, start] = pending.front();
            const size_t bytes = pcm.size() * sizeof (int16_t);
            CMBlockBufferRef block = nullptr;
            CMSampleBufferRef sample = nullptr;
            bool ok = CMBlockBufferCreateWithMemoryBlock (kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes,
                                                          kCMBlockBufferAssureMemoryNowFlag, &block) == noErr
                   && CMBlockBufferReplaceDataBytes (pcm.data(), block, 0, bytes) == noErr
                   && CMAudioSampleBufferCreateReadyWithPacketDescriptions (kCFAllocatorDefault, block, audioFormat,
                          (CMItemCount) (pcm.size() / (size_t) o.channels), CMTimeMake (start, o.sampleRate), nullptr, &sample) == noErr;
            if (ok)
                ok = [audio appendSampleBuffer: sample];
            if (sample != nullptr) CFRelease (sample);
            if (block != nullptr) CFRelease (block);
            if (! ok)
                return false;
            pending.pop_front();
        }
        return true;
    }
};

Mp4Writer::Mp4Writer() = default;
Mp4Writer::~Mp4Writer()   { abort(); }

bool Mp4Writer::open (const juce::File& file, const Options& o)
{
    abort();
    options = o;
    options.width &= ~1;
    options.height &= ~1;
    options.channels = juce::jlimit (1, 2, options.channels);
    if (options.sampleRate != 44100 && options.sampleRate != 48000)
    {
        lastError = "AAC needs 44100 or 48000 Hz";
        return false;
    }
    if (options.videoBitrate <= 0)
    {
        const bool big = options.height > 720;
        options.videoBitrate = big ? (options.fps > 30 ? 16000000 : 12000000) : (options.fps > 30 ? 9000000 : 6500000);
    }

    file.deleteFile();
    file.getParentDirectory().createDirectory();
    @autoreleasepool
    {
        auto next = std::make_unique<Impl>();
        next->file = file;
        NSError* error = nil;
        NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
        next->writer = [[AVAssetWriter alloc] initWithURL: url fileType: AVFileTypeMPEG4 error: &error];
        if (next->writer == nil)
        {
            lastError = "Cannot write to this folder";
            return false;
        }
        next->writer.shouldOptimizeForNetworkUse = YES;

        NSDictionary* videoSettings = @{
            AVVideoCodecKey: AVVideoCodecTypeH264,
            AVVideoWidthKey: @(options.width), AVVideoHeightKey: @(options.height),
            AVVideoColorPropertiesKey: @{ AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
                                          AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
                                          AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2 },
            AVVideoCompressionPropertiesKey: @{ AVVideoAverageBitRateKey: @(options.videoBitrate),
                                                AVVideoExpectedSourceFrameRateKey: @(options.fps),
                                                AVVideoMaxKeyFrameIntervalKey: @(options.fps * 2),
                                                AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel } };
        next->video = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: videoSettings];
        next->video.expectsMediaDataInRealTime = NO;
        next->adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput: next->video
            sourcePixelBufferAttributes: @{ (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                            (NSString*) kCVPixelBufferWidthKey: @(options.width), (NSString*) kCVPixelBufferHeightKey: @(options.height) }];

        NSDictionary* audioSettings = @{ AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @(options.sampleRate),
                                         AVNumberOfChannelsKey: @(options.channels), AVEncoderBitRateKey: @(options.audioBytesPerSecond * 8) };
        next->audio = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeAudio outputSettings: audioSettings];
        next->audio.expectsMediaDataInRealTime = NO;

        AudioStreamBasicDescription pcm {};
        pcm.mSampleRate = options.sampleRate;
        pcm.mFormatID = kAudioFormatLinearPCM;
        pcm.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
        pcm.mChannelsPerFrame = (UInt32) options.channels;
        pcm.mBitsPerChannel = 16;
        pcm.mFramesPerPacket = 1;
        pcm.mBytesPerFrame = pcm.mBytesPerPacket = (UInt32) options.channels * 2;
        CMAudioFormatDescriptionCreate (kCFAllocatorDefault, &pcm, 0, nullptr, 0, nullptr, nullptr, &next->audioFormat);

        if (! [next->writer canAddInput: next->video] || ! [next->writer canAddInput: next->audio])
        {
            lastError = "This Mac cannot write H.264 with AAC";
            return false;
        }
        [next->writer addInput: next->video];
        [next->writer addInput: next->audio];
        if (! [next->writer startWriting])
        {
            lastError = next->problem ("Could not start the video file");
            return false;
        }
        [next->writer startSessionAtSourceTime: kCMTimeZero];
        impl = std::move (next);
    }
    frames = audioSamples = 0;
    lastError.clear();
    return true;
}

bool Mp4Writer::writeFrame (const uint8_t* bgra, int stride)
{
    if (impl == nullptr)
        return false;
    @autoreleasepool
    {
        const auto start = juce::Time::getMillisecondCounter();
        while (! impl->video.readyForMoreMediaData)
        {
            if (impl->writer.status != AVAssetWriterStatusWriting || ! impl->pushAudio (options))
            {
                lastError = impl->problem ("Writing the video failed");
                return false;
            }
            const auto waited = juce::Time::getMillisecondCounter() - start;
            if (waited > 1000 && audioSamples == 0 && impl->audioOpen)
            {
                // Video ohne Ton: nicht länger auf eine Tonspur warten
                [impl->audio markAsFinished];
                impl->audioOpen = false;
            }
            if (waited > 30000)
            {
                lastError = "The video encoder does not respond";
                return false;
            }
            juce::Thread::sleep (1);
        }

        CVPixelBufferRef buffer = nullptr;
        if (impl->adaptor.pixelBufferPool == nil
             || CVPixelBufferPoolCreatePixelBuffer (kCFAllocatorDefault, impl->adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess)
        {
            lastError = impl->problem ("Out of memory for the video");
            return false;
        }
        CVPixelBufferLockBaseAddress (buffer, 0);
        auto* target = static_cast<uint8_t*> (CVPixelBufferGetBaseAddress (buffer));
        const auto targetStride = CVPixelBufferGetBytesPerRow (buffer);
        for (int y = 0; y < options.height; ++y)
            std::memcpy (target + (size_t) y * targetStride, bgra + (ptrdiff_t) y * stride, (size_t) options.width * 4);
        CVPixelBufferUnlockBaseAddress (buffer, 0);
        const bool ok = [impl->adaptor appendPixelBuffer: buffer withPresentationTime: CMTimeMake (frames, options.fps)];
        CVPixelBufferRelease (buffer);
        if (! ok)
        {
            lastError = impl->problem ("Writing the video failed");
            return false;
        }
    }
    ++frames;
    return true;
}

bool Mp4Writer::writeAudio (const float* const* chans, int numChannels, int numSamples)
{
    if (impl == nullptr || numSamples <= 0)
        return impl != nullptr;
    if (! impl->audioOpen)
    {
        lastError = "The audio came too late";
        return false;
    }
    const int ch = options.channels;
    std::vector<int16_t> pcm ((size_t) (numSamples * ch));
    for (int i = 0; i < numSamples; ++i)
        for (int c = 0; c < ch; ++c)
            pcm[(size_t) (i * ch + c)] = (int16_t) juce::jlimit (-32768, 32767, (int) std::lrint (chans[juce::jmin (c, numChannels - 1)][i] * 32767.0f));
    impl->pending.emplace_back (std::move (pcm), audioSamples);
    audioSamples += numSamples;
    @autoreleasepool
    {
        if (! impl->pushAudio (options))
        {
            lastError = impl->problem ("Writing the audio failed");
            return false;
        }
    }
    return true;
}

bool Mp4Writer::finish()
{
    if (impl == nullptr)
        return false;
    bool ok = true;
    @autoreleasepool
    {
        [impl->video markAsFinished];
        const auto start = juce::Time::getMillisecondCounter();
        while (ok && ! impl->pending.empty())
        {
            ok = impl->writer.status == AVAssetWriterStatusWriting && impl->pushAudio (options) && juce::Time::getMillisecondCounter() - start < 60000;
            if (ok && ! impl->pending.empty())
                juce::Thread::sleep (1);
        }
        if (impl->audioOpen)
            [impl->audio markAsFinished];
        if (ok)
        {
            dispatch_semaphore_t done = dispatch_semaphore_create (0);
            [impl->writer finishWritingWithCompletionHandler: ^{ dispatch_semaphore_signal (done); }];
            dispatch_semaphore_wait (done, DISPATCH_TIME_FOREVER);
            ok = impl->writer.status == AVAssetWriterStatusCompleted;
        }
        if (! ok)
        {
            lastError = impl->problem ("Could not finish the file");
            const auto file = impl->file;
            abort();
            file.deleteFile();
        }
    }
    impl = nullptr;
    return ok;
}

void Mp4Writer::abort()
{
    if (impl != nullptr && impl->writer.status == AVAssetWriterStatusWriting)
        [impl->writer cancelWriting];
    impl = nullptr;
}

Mp4Writer::Probe Mp4Writer::probe (const juce::File& file)
{
    Probe p;
    @autoreleasepool
    {
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL: [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]] options: nil];
       #pragma clang diagnostic push
       #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        AVAssetTrack* video = [asset tracksWithMediaType: AVMediaTypeVideo].firstObject;
        AVAssetTrack* audio = [asset tracksWithMediaType: AVMediaTypeAudio].firstObject;
        const auto codec = [] (AVAssetTrack* t) -> FourCharCode
        {
            return t != nil && t.formatDescriptions.count > 0
                     ? CMFormatDescriptionGetMediaSubType ((__bridge CMFormatDescriptionRef) t.formatDescriptions.firstObject) : 0;
        };
        p.hasVideo = video != nil;
        p.hasAudio = audio != nil;
        p.width = (int) video.naturalSize.width;
        p.height = (int) video.naturalSize.height;
        p.fps = video.nominalFrameRate;
        p.seconds = CMTIME_IS_NUMERIC (asset.duration) ? CMTimeGetSeconds (asset.duration) : 0.0;
       #pragma clang diagnostic pop
        p.videoCodec = codec (video) == kCMVideoCodecType_H264 ? "H.264" : "other";
        p.audioCodec = codec (audio) == kAudioFormatMPEG4AAC ? "AAC" : "other";
    }
    p.ok = p.hasVideo && p.seconds > 0.0;
    if (! p.ok) p.error = "AVFoundation could not read the file";
    return p;
}
