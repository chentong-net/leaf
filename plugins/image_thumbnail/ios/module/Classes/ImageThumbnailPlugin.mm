#import "ImageThumbnailPlugin.h"

#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <algorithm>
#include <cmath>

static const int32_t REQUEST_ERROR_INVALID_ARGS = -1;
static const int32_t REQUEST_ERROR_DECODE_FAILED = -2;
static const int32_t REQUEST_ERROR_ENCODE_FAILED = -3;

@interface ImageThumbnailPlugin ()
@property(nonatomic, strong) dispatch_queue_t workQueue;
@end

@implementation ImageThumbnailPlugin

- (instancetype)init {
    self = [super init];
    if (self) {
        _workQueue = dispatch_queue_create(
                "net.chentong.leaf.image_thumbnail",
                DISPATCH_QUEUE_SERIAL);
    }
    return self;
}

- (NSString *)pluginName {
    return @"ImageThumbnailPlugin";
}

- (BOOL)canHandle:(NSString *)method {
    return [method isEqualToString:@"image_thumbnail.create"]
        || [method isEqualToString:@"image_thumbnail.release"];
}

- (void)onMethodCall:(id<LeafMethodCall>)call result:(id<LeafResult>)result {
    if ([call.method isEqualToString:@"image_thumbnail.release"]) {
        [self handleRelease:call result:result];
        return;
    }
    if (![call.method isEqualToString:@"image_thumbnail.create"]) {
        [result error:call.requestId code:-404 error:@"method_not_implemented" canceled:NO];
        return;
    }

    NSDictionary *args = [self parseArgs:call.args];
    if (args == nil) {
        [result error:call.requestId code:REQUEST_ERROR_INVALID_ARGS error:@"invalid_args" canceled:NO];
        return;
    }
    NSString *sourcePath = [args[@"sourcePath"] isKindOfClass:[NSString class]]
            ? args[@"sourcePath"]
            : @"";
    if (sourcePath.length == 0) {
        [result error:call.requestId code:REQUEST_ERROR_INVALID_ARGS error:@"invalid_args" canceled:NO];
        return;
    }

    dispatch_async(self.workQueue, ^{
        NSDictionary *payload = [self createThumbnail:sourcePath args:args];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (payload == nil) {
                [result error:call.requestId code:REQUEST_ERROR_DECODE_FAILED error:@"thumbnail_failed" canceled:NO];
                return;
            }
            NSString *json = [self jsonString:payload];
            if (json.length == 0) {
                [result error:call.requestId code:REQUEST_ERROR_ENCODE_FAILED error:@"serialize_result_failed" canceled:NO];
                return;
            }
            [result success:call.requestId data:json];
        });
    });
}

- (NSDictionary *)createThumbnail:(NSString *)sourcePath args:(NSDictionary *)args {
    NSURL *sourceURL = [NSURL fileURLWithPath:sourcePath];
    CGImageSourceRef source = CGImageSourceCreateWithURL(
            (__bridge CFURLRef)sourceURL,
            nil);
    if (source == nil) return nil;

    NSDictionary *properties = CFBridgingRelease(
            CGImageSourceCopyPropertiesAtIndex(source, 0, nil));
    CGFloat sourceWidth = [properties[(NSString *)kCGImagePropertyPixelWidth] doubleValue];
    CGFloat sourceHeight = [properties[(NSString *)kCGImagePropertyPixelHeight] doubleValue];
    if (sourceWidth <= 0 || sourceHeight <= 0) {
        CFRelease(source);
        return nil;
    }

    int maxWidth = MAX(1, [args[@"maxWidth"] intValue]);
    int maxHeight = MAX(1, [args[@"maxHeight"] intValue]);
    BOOL allowUpscale = [args[@"allowUpscale"] boolValue];
    BOOL applyOrientation = [args[@"applyOrientation"] boolValue];
    CGFloat scale = MIN(maxWidth / sourceWidth, maxHeight / sourceHeight);
    if (!allowUpscale) scale = MIN(scale, 1.0);
    scale = MAX(scale, 0.0001);
    size_t width = MAX(1, (size_t)llround(sourceWidth * scale));
    size_t height = MAX(1, (size_t)llround(sourceHeight * scale));

    NSDictionary *thumbnailOptions = @{
        (NSString *)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
        (NSString *)kCGImageSourceCreateThumbnailWithTransform: @(applyOrientation),
        (NSString *)kCGImageSourceShouldCacheImmediately: @YES,
        (NSString *)kCGImageSourceThumbnailMaxPixelSize: @(MAX(width, height)),
    };
    CGImageRef thumbnail = CGImageSourceCreateThumbnailAtIndex(
            source,
            0,
            (__bridge CFDictionaryRef)thumbnailOptions);
    CFRelease(source);
    if (thumbnail == nil) return nil;

    BOOL jpeg = [[args[@"format"] lowercaseString] isEqualToString:@"jpeg"];
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(
            nil,
            width,
            height,
            8,
            width * 4,
            colorSpace,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(colorSpace);
    if (context == nil) {
        CGImageRelease(thumbnail);
        return nil;
    }
    if (jpeg) {
        CGContextSetRGBFillColor(context, 1, 1, 1, 1);
        CGContextFillRect(context, CGRectMake(0, 0, width, height));
    }
    CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), thumbnail);
    CGImageRef outputImage = CGBitmapContextCreateImage(context);
    CGContextRelease(context);
    CGImageRelease(thumbnail);
    if (outputImage == nil) return nil;

    NSArray<NSString *> *paths =
            NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
    NSString *root = [(paths.firstObject ?: NSTemporaryDirectory())
            stringByAppendingPathComponent:@"leaf/image_thumbnail"];
    [[NSFileManager defaultManager] createDirectoryAtPath:root
                             withIntermediateDirectories:YES
                                              attributes:nil
                                                   error:nil];
    NSString *extension = jpeg ? @"jpg" : @"png";
    NSString *filename = [NSString stringWithFormat:
            @"it_%@.%@",
            NSUUID.UUID.UUIDString.lowercaseString,
            extension];
    NSURL *destination = [NSURL fileURLWithPath:
            [root stringByAppendingPathComponent:filename]];
    UTType *type = jpeg ? UTTypeJPEG : UTTypePNG;
    CGImageDestinationRef destinationRef = CGImageDestinationCreateWithURL(
            (__bridge CFURLRef)destination,
            (__bridge CFStringRef)type.identifier,
            1,
            nil);
    if (destinationRef == nil) {
        CGImageRelease(outputImage);
        return nil;
    }

    int quality = MAX(1, MIN(100, [args[@"quality"] intValue]));
    NSDictionary *propertiesOut = jpeg
            ? @{(NSString *)kCGImageDestinationLossyCompressionQuality: @(quality / 100.0)}
            : @{};
    CGImageDestinationAddImage(
            destinationRef,
            outputImage,
            (__bridge CFDictionaryRef)propertiesOut);
    BOOL ok = CGImageDestinationFinalize(destinationRef);
    CFRelease(destinationRef);
    CGImageRelease(outputImage);
    if (!ok) {
        [[NSFileManager defaultManager] removeItemAtURL:destination error:nil];
        return nil;
    }
    return @{
        @"path": destination.path,
        @"width": @(width),
        @"height": @(height),
    };
}

- (void)handleRelease:(id<LeafMethodCall>)call result:(id<LeafResult>)result {
    NSDictionary *args = [self parseArgs:call.args];
    NSString *path = [args[@"path"] isKindOfClass:[NSString class]] ? args[@"path"] : @"";
    if (path.length == 0) {
        [result error:call.requestId code:REQUEST_ERROR_INVALID_ARGS error:@"invalid_args" canceled:NO];
        return;
    }
    [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    [result success:call.requestId data:@"{}"];
}

- (NSDictionary *)parseArgs:(NSString *)args {
    if (args.length == 0) return @{};
    NSData *data = [args dataUsingEncoding:NSUTF8StringEncoding];
    if (data == nil) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    return [value isKindOfClass:[NSDictionary class]] ? value : nil;
}

- (NSString *)jsonString:(NSDictionary *)object {
    NSData *data = [NSJSONSerialization dataWithJSONObject:object options:0 error:nil];
    return data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
}

@end
