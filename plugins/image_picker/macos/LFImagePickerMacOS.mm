#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "LFImagePicker.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <utility>

namespace {

std::string toUtf8(NSString* value) {
    if (value.length == 0) return {};
    const char* text = value.UTF8String;
    return text ? std::string(text) : std::string();
}

NSString* imageMimeType(NSURL* url) {
    NSString* identifier = nil;
    if (@available(macOS 11.0, *)) {
        id value = nil;
        if ([url getResourceValue:&value forKey:NSURLContentTypeKey error:nil] &&
            [value isKindOfClass:[UTType class]]) {
            UTType* type = (UTType*)value;
            if ([type conformsToType:UTTypeImage]) {
                return type.preferredMIMEType ?: @"";
            }
            identifier = type.identifier;
        }
    }

    UTType* type = identifier != nil
            ? [UTType typeWithIdentifier:identifier]
            : [UTType typeWithFilenameExtension:url.pathExtension];
    return type != nil && [type conformsToType:UTTypeImage]
            ? type.preferredMIMEType ?: @""
            : @"";
}

NSString* sanitizeName(NSString* name) {
    NSCharacterSet* invalid =
            [NSCharacterSet characterSetWithCharactersInString:@"\\/:*?\"<>|"];
    NSMutableString* output = [NSMutableString stringWithCapacity:name.length];
    for (NSUInteger index = 0; index < name.length; ++index) {
        unichar character = [name characterAtIndex:index];
        [output appendString:
                [invalid characterIsMember:character]
                        ? @"_"
                        : [NSString stringWithFormat:@"%C", character]];
    }
    return output.length > 0 ? output : @"image";
}

NSDictionary* imagePayload(NSURL* url, NSString* displayName) {
    NSString* path = url.path;
    NSDictionary* attributes =
            [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil];
    NSNumber* size = attributes[NSFileSize] ?: @0;

    int width = 0;
    int height = 0;
    CGImageSourceRef source = CGImageSourceCreateWithURL(
            (__bridge CFURLRef)url,
            nil);
    if (source != nil) {
        NSDictionary* properties = CFBridgingRelease(
                CGImageSourceCopyPropertiesAtIndex(source, 0, nil));
        width = [properties[(NSString*)kCGImagePropertyPixelWidth] intValue];
        height = [properties[(NSString*)kCGImagePropertyPixelHeight] intValue];
        CFRelease(source);
    }

    return @{
        @"path": path ?: @"",
        @"name": displayName ?: @"",
        @"mimeType": imageMimeType(url),
        @"size": size,
        @"width": @(width),
        @"height": @(height),
    };
}

} // namespace

@interface LFImagePickerMacDelegate : NSObject
@property(nonatomic, strong, nullable) NSOpenPanel* panel;
@property(nonatomic, copy, nullable) void (^completion)(LFImagePickResult);
@end

@implementation LFImagePickerMacDelegate {
    NSInteger _maxSelection;
}

- (BOOL)isPicking {
    return self.completion != nil;
}

- (void)startWithMaxSelection:(NSInteger)maxSelection
                   completion:(void (^)(LFImagePickResult))completion {
    _maxSelection = std::max<NSInteger>(1, maxSelection);
    self.completion = completion;

    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = @"选择图片";
    panel.prompt = @"选择";
    panel.message = _maxSelection > 1
            ? [NSString stringWithFormat:@"最多选择 %ld 张图片", (long)_maxSelection]
            : @"选择一张图片";
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = _maxSelection > 1;
    panel.resolvesAliases = YES;
    panel.allowedContentTypes = @[UTTypeImage];
    self.panel = panel;

    void (^finished)(NSModalResponse) = ^(NSModalResponse response) {
        NSOpenPanel* completedPanel = self.panel;
        self.panel = nil;
        if (response != NSModalResponseOK || completedPanel.URLs.count == 0) {
            LFImagePickResult result;
            result.canceled = true;
            result.errorCode = "canceled";
            result.error = "canceled";
            [self finishWithResult:std::move(result)];
            return;
        }
        if (completedPanel.URLs.count > (NSUInteger)_maxSelection) {
            [self finishWithError:@"too_many_selected" message:@"选择的图片数量超过上限"];
            return;
        }
        [self importURLs:completedPanel.URLs];
    };

    NSWindow* parent = NSApp.keyWindow ?: NSApp.mainWindow;
    if (parent != nil) {
        [panel beginSheetModalForWindow:parent completionHandler:finished];
    } else {
        [panel beginWithCompletionHandler:finished];
    }
}

- (void)importURLs:(NSArray<NSURL*>*)urls {
    NSString* selectionID =
            [@"ip_" stringByAppendingString:NSUUID.UUID.UUIDString.lowercaseString];
    NSString* directory = [[NSTemporaryDirectory()
            stringByAppendingPathComponent:@"leaf/image_picker"]
            stringByAppendingPathComponent:selectionID];
    if (![NSFileManager.defaultManager createDirectoryAtPath:directory
            withIntermediateDirectories:YES
                             attributes:nil
                                  error:nil]) {
        [self finishWithError:@"temporary_file_failed" message:@"无法创建图片临时目录"];
        return;
    }

    NSArray<NSURL*>* selected = [urls copy];
    dispatch_async(
            dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0),
            ^{
        NSMutableArray<NSDictionary*>* images =
                [NSMutableArray arrayWithCapacity:selected.count];
        for (NSUInteger index = 0; index < selected.count; ++index) {
            NSURL* source = selected[index];
            BOOL accessing = [source startAccessingSecurityScopedResource];
            @try {
                NSString* name = sanitizeName(source.lastPathComponent);
                NSString* destinationName = [NSString stringWithFormat:
                        @"%lu_%@",
                        (unsigned long)index,
                        name];
                NSURL* destination = [NSURL fileURLWithPath:
                        [directory stringByAppendingPathComponent:destinationName]];
                NSError* copyError = nil;
                if ([[NSFileManager defaultManager] copyItemAtURL:source
                                                            toURL:destination
                                                            error:&copyError]) {
                    [images addObject:imagePayload(
                            destination,
                            source.lastPathComponent ?: @"")];
                }
            } @finally {
                if (accessing) [source stopAccessingSecurityScopedResource];
            }
        }

        dispatch_async(dispatch_get_main_queue(), ^{
            if (images.count == 0) {
                [NSFileManager.defaultManager removeItemAtPath:directory error:nil];
                [self finishWithError:@"import_failed" message:@"无法导入所选图片"];
                return;
            }

            LFImagePickResult result;
            result.ok = true;
            result.selectionID = toUtf8(selectionID);
            for (NSDictionary* image in images) {
                LFImageInfo info;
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
            [self finishWithResult:std::move(result)];
        });
    });
}

- (void)finishWithError:(NSString*)code message:(NSString*)message {
    LFImagePickResult result;
    result.errorCode = toUtf8(code);
    result.error = toUtf8(message);
    [self finishWithResult:std::move(result)];
}

- (void)finishWithResult:(LFImagePickResult)result {
    void (^completion)(LFImagePickResult) = self.completion;
    self.completion = nil;
    if (completion != nil) completion(std::move(result));
}

@end

namespace {

LFImagePickerMacDelegate* pickerDelegate() {
    static LFImagePickerMacDelegate* delegate = [[LFImagePickerMacDelegate alloc] init];
    return delegate;
}

} // namespace

void LFImagePicker::pickImages(
        const LFImagePickerOptions& options,
        LFImagePickCallback callback) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain([options, callback = std::move(callback)]() mutable {
        LFImagePickerMacDelegate* delegate = pickerDelegate();
        if ([delegate isPicking]) {
            LFImagePickResult result;
            result.errorCode = "pick_in_progress";
            result.error = "已有图片选择器正在运行";
            callback(result);
            return;
        }
        [delegate startWithMaxSelection:options.maxSelection
                            completion:[callback = std::move(callback)]
                                             (LFImagePickResult result) mutable {
            LFPluginCenter::dispatchToMain(
                    [callback = std::move(callback), result = std::move(result)]() mutable {
                        callback(result);
                    }
            );
        }];
    });
}

void LFImagePicker::release(const std::string& selectionID) {
    if (selectionID.empty()) return;
    LFPluginCenter::dispatchToMain([selectionID]() {
        NSString* identifier = [NSString stringWithUTF8String:selectionID.c_str()];
        NSString* directory = [[NSTemporaryDirectory()
                stringByAppendingPathComponent:@"leaf/image_picker"]
                stringByAppendingPathComponent:identifier];
        [NSFileManager.defaultManager removeItemAtPath:directory error:nil];
    });
}
