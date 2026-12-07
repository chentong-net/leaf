#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "ClipboardPlugin.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace {

std::string toUtf8(NSString* value) {
    if (value.length == 0) return {};
    const char* text = value.UTF8String;
    return text ? std::string(text) : std::string();
}

bool validSelectionID(const std::string& selectionID) {
    if (selectionID.size() < 4 || selectionID.size() > 80 ||
        selectionID.compare(0, 3, "cp_") != 0) {
        return false;
    }
    return std::all_of(
            selectionID.begin() + 3,
            selectionID.end(),
            [](unsigned char character) {
                return std::isalnum(character) || character == '-';
            });
}

UTType* imageTypeForURL(NSURL* url) {
    if (!url.isFileURL) return nil;

    id value = nil;
    if ([url getResourceValue:&value
                       forKey:NSURLContentTypeKey
                        error:nil] &&
        [value isKindOfClass:[UTType class]]) {
        UTType* type = (UTType*)value;
        return [type conformsToType:UTTypeImage] ? type : nil;
    }

    UTType* type = [UTType typeWithFilenameExtension:url.pathExtension];
    return type != nil && [type conformsToType:UTTypeImage] ? type : nil;
}

NSURL* fileURLFromPasteboardItem(NSPasteboardItem* item) {
    NSString* value = [item stringForType:NSPasteboardTypeFileURL];
    if (value.length == 0) return nil;
    NSURL* url = [NSURL URLWithString:value];
    return imageTypeForURL(url) != nil ? url : nil;
}

bool pasteboardHasImage(NSPasteboard* pasteboard) {
    for (NSPasteboardItem* item in pasteboard.pasteboardItems) {
        if ([item.types containsObject:NSPasteboardTypePNG] ||
            [item.types containsObject:NSPasteboardTypeTIFF] ||
            fileURLFromPasteboardItem(item) != nil) {
            return true;
        }
    }
    return false;
}

NSArray<NSDictionary*>* snapshotImages(NSPasteboard* pasteboard) {
    NSMutableArray<NSDictionary*>* snapshots = [NSMutableArray array];
    for (NSPasteboardItem* item in pasteboard.pasteboardItems) {
        NSURL* url = fileURLFromPasteboardItem(item);
        if (url != nil) {
            NSString* name = url.lastPathComponent;
            if (name.length == 0) name = @"clipboard.png";
            [snapshots addObject:@{
                @"source": url,
                @"name": name,
            }];
            continue;
        }

        NSData* data = [item dataForType:NSPasteboardTypePNG];
        if (data == nil) {
            data = [item dataForType:NSPasteboardTypeTIFF];
        }
        if (data != nil) {
            [snapshots addObject:@{
                @"source": data,
                @"name": @"clipboard.png",
            }];
        }
    }
    return snapshots;
}

bool writePng(
        CGImageSourceRef source,
        NSString* destinationPath,
        int* width,
        int* height) {
    if (source == nil || width == nullptr || height == nullptr) return false;

    NSDictionary* properties = CFBridgingRelease(
            CGImageSourceCopyPropertiesAtIndex(source, 0, nil));
    NSNumber* sourceWidth =
            properties[(NSString*)kCGImagePropertyPixelWidth];
    NSNumber* sourceHeight =
            properties[(NSString*)kCGImagePropertyPixelHeight];
    const NSUInteger maxPixelSize = std::max<NSUInteger>(
            sourceWidth.unsignedIntegerValue,
            sourceHeight.unsignedIntegerValue);
    if (maxPixelSize == 0) return false;

    NSDictionary* thumbnailOptions = @{
        (NSString*)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
        (NSString*)kCGImageSourceCreateThumbnailWithTransform: @YES,
        (NSString*)kCGImageSourceThumbnailMaxPixelSize: @(maxPixelSize),
    };
    CGImageRef image = CGImageSourceCreateThumbnailAtIndex(
            source,
            0,
            (__bridge CFDictionaryRef)thumbnailOptions);
    if (image == nil) return false;

    NSURL* destination = [NSURL fileURLWithPath:destinationPath];
    CGImageDestinationRef imageDestination = CGImageDestinationCreateWithURL(
            (__bridge CFURLRef)destination,
            (__bridge CFStringRef)UTTypePNG.identifier,
            1,
            nil);
    if (imageDestination == nil) {
        CGImageRelease(image);
        return false;
    }

    CGImageDestinationAddImage(imageDestination, image, nil);
    const bool written = CGImageDestinationFinalize(imageDestination);
    if (written) {
        *width = static_cast<int>(CGImageGetWidth(image));
        *height = static_cast<int>(CGImageGetHeight(image));
    }
    CFRelease(imageDestination);
    CGImageRelease(image);
    return written;
}

bool writeSnapshot(
        NSDictionary* snapshot,
        NSString* destinationPath,
        clipboard_plugin::ClipboardImageInfo* info) {
    id source = snapshot[@"source"];
    CGImageSourceRef imageSource = nil;
    BOOL accessing = NO;
    if ([source isKindOfClass:[NSURL class]]) {
        NSURL* url = (NSURL*)source;
        accessing = [url startAccessingSecurityScopedResource];
        imageSource = CGImageSourceCreateWithURL(
                (__bridge CFURLRef)url,
                nil);
    } else if ([source isKindOfClass:[NSData class]]) {
        imageSource = CGImageSourceCreateWithData(
                (__bridge CFDataRef)(NSData*)source,
                nil);
    }
    if (imageSource == nil) {
        if (accessing) [(NSURL*)source stopAccessingSecurityScopedResource];
        return false;
    }

    int width = 0;
    int height = 0;
    const bool written =
            writePng(imageSource, destinationPath, &width, &height);
    CFRelease(imageSource);
    if (accessing) [(NSURL*)source stopAccessingSecurityScopedResource];
    if (!written) return false;

    NSDictionary* attributes = [NSFileManager.defaultManager
            attributesOfItemAtPath:destinationPath
                             error:nil];
    info->path = toUtf8(destinationPath);
    info->name = toUtf8(snapshot[@"name"]);
    if (info->name.empty()) info->name = "clipboard.png";
    info->mimeType = "image/png";
    info->size = [(NSNumber*)attributes[NSFileSize] longLongValue];
    info->width = width;
    info->height = height;
    return true;
}

} // namespace

namespace clipboard_plugin {

bool ClipboardPlugin::hasImage() {
    return pasteboardHasImage(NSPasteboard.generalPasteboard);
}

void ClipboardPlugin::readImages(Callback callback) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain(
            [callback = std::move(callback)]() mutable {
                NSArray<NSDictionary*>* snapshots =
                        snapshotImages(NSPasteboard.generalPasteboard);
                if (snapshots.count == 0) {
                    ClipboardImageReadResult result;
                    result.ok = true;
                    callback(result);
                    return;
                }

                NSString* selectionID = [@"cp_" stringByAppendingString:
                        NSUUID.UUID.UUIDString.lowercaseString];
                NSString* directory = [[NSTemporaryDirectory()
                        stringByAppendingPathComponent:@"leaf/clipboard"]
                        stringByAppendingPathComponent:selectionID];
                if (![NSFileManager.defaultManager
                            createDirectoryAtPath:directory
                            withIntermediateDirectories:YES
                            attributes:nil
                            error:nil]) {
                    ClipboardImageReadResult result;
                    result.hasImage = true;
                    result.errorCode = "temporary_file_failed";
                    result.error = "无法创建剪贴板图片临时目录";
                    callback(result);
                    return;
                }

                dispatch_async(
                        dispatch_get_global_queue(
                                QOS_CLASS_USER_INITIATED,
                                0),
                        ^{
                    NSMutableArray<NSDictionary*>* images =
                            [NSMutableArray arrayWithCapacity:snapshots.count];
                    for (NSUInteger index = 0;
                         index < snapshots.count;
                         ++index) {
                        NSString* filename = [NSString stringWithFormat:
                                @"image_%lu.png",
                                (unsigned long)index];
                        NSString* path = [directory
                                stringByAppendingPathComponent:filename];
                        ClipboardImageInfo info;
                        if (writeSnapshot(snapshots[index], path, &info)) {
                            [images addObject:@{
                                @"path": [NSString stringWithUTF8String:
                                        info.path.c_str()],
                                @"name": [NSString stringWithUTF8String:
                                        info.name.c_str()],
                                @"mimeType": [NSString stringWithUTF8String:
                                        info.mimeType.c_str()],
                                @"size": @(info.size),
                                @"width": @(info.width),
                                @"height": @(info.height),
                            }];
                        }
                    }

                    dispatch_async(dispatch_get_main_queue(), ^{
                        if (images.count == 0) {
                            [NSFileManager.defaultManager
                                    removeItemAtPath:directory
                                               error:nil];
                            ClipboardImageReadResult result;
                            result.hasImage = true;
                            result.errorCode = "read_failed";
                            result.error = "无法读取剪贴板中的图片";
                            callback(result);
                            return;
                        }

                        ClipboardImageReadResult result;
                        result.ok = true;
                        result.hasImage = true;
                        result.selectionID = toUtf8(selectionID);
                        for (NSDictionary* image in images) {
                            ClipboardImageInfo info;
                            info.path = toUtf8(image[@"path"]);
                            info.name = toUtf8(image[@"name"]);
                            info.mimeType = toUtf8(image[@"mimeType"]);
                            info.size = [image[@"size"] longLongValue];
                            info.width = [image[@"width"] intValue];
                            info.height = [image[@"height"] intValue];
                            if (!info.path.empty()) {
                                result.images.push_back(std::move(info));
                            }
                        }
                        callback(result);
                    });
                });
            });
}

void ClipboardPlugin::release(const std::string& selectionID) {
    if (!validSelectionID(selectionID)) return;
    LFPluginCenter::dispatchToMain([selectionID]() {
        NSString* identifier =
                [NSString stringWithUTF8String:selectionID.c_str()];
        NSString* directory = [[NSTemporaryDirectory()
                stringByAppendingPathComponent:@"leaf/clipboard"]
                stringByAppendingPathComponent:identifier];
        [NSFileManager.defaultManager removeItemAtPath:directory error:nil];
    });
}

} // namespace clipboard_plugin
