#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "LFImageThumbnail.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

NSDictionary* parseJSONObject(NSString* json) {
    if (json.length == 0) return @{};
    NSData* data = [json dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    return [value isKindOfClass:[NSDictionary class]] ? value : nil;
}

NSString* jsonString(NSDictionary* object) {
    NSData* data = [NSJSONSerialization dataWithJSONObject:object options:0 error:nil];
    return data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
}

CGSize fitSize(
        CGSize source,
        int maxWidth,
        int maxHeight,
        bool allowUpscale) {
    if (source.width <= 0 || source.height <= 0) return CGSizeZero;
    CGFloat scale = std::min(
            maxWidth / source.width,
            maxHeight / source.height);
    if (!allowUpscale) scale = std::min<CGFloat>(scale, 1.0);
    scale = std::max<CGFloat>(scale, 0.0001);
    return CGSizeMake(
            std::max<CGFloat>(1.0, std::round(source.width * scale)),
            std::max<CGFloat>(1.0, std::round(source.height * scale)));
}

CGImageRef createThumbnailCGImage(
        NSURL* sourceURL,
        CGSize target,
        bool applyOrientation,
        bool jpeg) {
    CGImageSourceRef source = CGImageSourceCreateWithURL(
            (__bridge CFURLRef)sourceURL,
            nullptr);
    if (source == nullptr) return nullptr;

    NSDictionary* thumbnailOptions = @{
        (NSString*)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
        (NSString*)kCGImageSourceCreateThumbnailWithTransform:
                @(applyOrientation),
        (NSString*)kCGImageSourceShouldCacheImmediately: @YES,
        (NSString*)kCGImageSourceThumbnailMaxPixelSize:
                @((NSInteger)std::max(target.width, target.height)),
    };
    CGImageRef thumbnail = CGImageSourceCreateThumbnailAtIndex(
            source,
            0,
            (__bridge CFDictionaryRef)thumbnailOptions);
    CFRelease(source);
    if (thumbnail == nullptr) return nullptr;

    const size_t width = (size_t)target.width;
    const size_t height = (size_t)target.height;
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(
            nullptr,
            width,
            height,
            8,
            width * 4,
            colorSpace,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(colorSpace);
    if (context == nullptr) {
        CGImageRelease(thumbnail);
        return nullptr;
    }

    if (jpeg) {
        CGContextSetRGBFillColor(context, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(context, CGRectMake(0, 0, width, height));
    }
    CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
    CGContextDrawImage(
            context,
            CGRectMake(0, 0, width, height),
            thumbnail);
    CGImageRef output = CGBitmapContextCreateImage(context);
    CGContextRelease(context);
    CGImageRelease(thumbnail);
    return output;
}

} // namespace

void LFImageThumbnail::generate(
        const std::string& sourcePath,
        const LFImageThumbnailOptions& options,
        LFImageThumbnailCallback callback) {
    if (!callback) return;
    auto complete = [callback = std::move(callback)](
            LFImageThumbnailResult result) mutable {
        LFPluginCenter::dispatchToMain(
                [callback = std::move(callback), result = std::move(result)]() mutable {
                    callback(result);
                }
        );
    };

    if (sourcePath.empty()) {
        LFImageThumbnailResult result;
        result.errorCode = "invalid_args";
        result.error = "图片来源不能为空";
        complete(std::move(result));
        return;
    }

    LFPluginCenter::dispatchToMain(
            [sourcePath,
             options,
             complete = std::move(complete)]() mutable {
                NSURL* sourceURL = [NSURL fileURLWithPath:
                        [NSString stringWithUTF8String:sourcePath.c_str()]];
                NSImage* image = [[NSImage alloc] initWithContentsOfURL:sourceURL];
                if (image == nil || image.representations.count == 0) {
                    LFImageThumbnailResult result;
                    result.errorCode = "decode_failed";
                    result.error = "无法读取图片";
                    complete(std::move(result));
                    return;
                }
                NSBitmapImageRep* representation =
                        (NSBitmapImageRep*)image.representations.firstObject;
                CGSize sourceSize = NSMakeSize(
                        std::max<NSInteger>(1, representation.pixelsWide),
                        std::max<NSInteger>(1, representation.pixelsHigh));
                CGSize target = fitSize(
                        sourceSize,
                        options.maxWidth,
                        options.maxHeight,
                        options.allowUpscale);
                if (target.width <= 0 || target.height <= 0) {
                    LFImageThumbnailResult result;
                    result.errorCode = "invalid_size";
                    result.error = "缩略图尺寸无效";
                    complete(std::move(result));
                    return;
                }

                const bool jpeg = options.format == LFImageThumbnailFormat::Jpeg;
                CGImageRef thumbnail = createThumbnailCGImage(
                        sourceURL,
                        target,
                        options.applyOrientation,
                        jpeg);
                if (thumbnail == nullptr) {
                    LFImageThumbnailResult result;
                    result.errorCode = "thumbnail_failed";
                    result.error = "缩略图生成失败";
                    complete(std::move(result));
                    return;
                }

                NSString* root = [NSTemporaryDirectory()
                        stringByAppendingPathComponent:@"leaf/image_thumbnail"];
                [NSFileManager.defaultManager createDirectoryAtPath:root
                        withIntermediateDirectories:YES
                                         attributes:nil
                                              error:nil];
                NSString* extension = jpeg ? @"jpg" : @"png";
                NSString* filename = [NSString stringWithFormat:
                        @"it_%@.%@",
                        NSUUID.UUID.UUIDString.lowercaseString,
                        extension];
                NSURL* destination = [NSURL fileURLWithPath:
                        [root stringByAppendingPathComponent:filename]];
                UTType* type = jpeg ? UTTypeJPEG : UTTypePNG;
                CGImageDestinationRef output = CGImageDestinationCreateWithURL(
                        (__bridge CFURLRef)destination,
                        (__bridge CFStringRef)type.identifier,
                        1,
                        nullptr);
                if (output == nullptr) {
                    CGImageRelease(thumbnail);
                    LFImageThumbnailResult result;
                    result.errorCode = "encode_failed";
                    result.error = "无法创建缩略图文件";
                    complete(std::move(result));
                    return;
                }

                NSDictionary* properties = jpeg
                        ? @{(NSString*)kCGImageDestinationLossyCompressionQuality:
                                @(std::clamp(options.quality, 1, 100) / 100.0)}
                        : @{};
                CGImageDestinationAddImage(
                        output,
                        thumbnail,
                        (__bridge CFDictionaryRef)properties);
                const bool encoded = CGImageDestinationFinalize(output);
                CFRelease(output);
                CGImageRelease(thumbnail);
                if (!encoded) {
                    [NSFileManager.defaultManager removeItemAtURL:destination error:nil];
                    LFImageThumbnailResult result;
                    result.errorCode = "encode_failed";
                    result.error = "缩略图编码失败";
                    complete(std::move(result));
                    return;
                }

                LFImageThumbnailResult result;
                result.ok = true;
                result.path = destination.path.UTF8String;
                result.width = (int)target.width;
                result.height = (int)target.height;
                complete(std::move(result));
            });
}

void LFImageThumbnail::release(const std::string& thumbnailPath) {
    if (thumbnailPath.empty()) return;
    LFPluginCenter::dispatchToMain([thumbnailPath]() {
        NSString* path = [NSString stringWithUTF8String:thumbnailPath.c_str()];
        [NSFileManager.defaultManager removeItemAtPath:path error:nil];
    });
}
